module;

#include <BRepPrimAPI_MakeCylinder.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Solid.hxx>
#include <cstddef>
#include <gp_Pnt.hxx>
#include <vulkan/vulkan_core.h>

export module formlight_geometry.render.preview.brep_preview;

import std;
import vulkan;
import formlight_geometry.application.single_step_history;
import formlight_geometry.application.solid_view;
import formlight_geometry.geometry.brep.box_model;
import formlight_geometry.geometry.brep.brep_face_properties;
import formlight_geometry.geometry.brep.brep_mesh;
import formlight_geometry.geometry.brep.plate_with_hole;
import formlight_geometry.render.compute.nurbs_grid_input;
import formlight_geometry.render.viewport.clip_transform;
import formlight_geometry.render.viewport.orbit_camera;
import formlight_geometry.render.vulkan_resources;

export struct PreviewDepthTarget
{
    // clang-format off
    vk::raii::DeviceMemory memory;
    vk::raii::Image        image;
    vk::raii::ImageView    view;

    [[nodiscard]] auto render_barrier() const -> vk::ImageMemoryBarrier2;
    [[nodiscard]] auto attachment() const     -> vk::RenderingAttachmentInfo;
    // clang-format on
};

export enum class PreviewShape
{
    box,
    cylinder,
    plate_with_hole_cut,
    plate_with_hole_extrusion,
    imported,
};

export enum class PreviewVertexLayout { mesh, nurbs_grid };

export class BRepPreview
{
  public:
    BRepPreview(const vk::raii::PhysicalDevice &physical_device, const vk::raii::Device &device);

    [[nodiscard]] vk::Format depth_format() const;
    [[nodiscard]] PreviewDepthTarget create_depth_target(vk::Extent2D extent) const;
    [[nodiscard]] BoxDimensions box_dimensions() const;
    [[nodiscard]] const TopoDS_Solid &source_solid(PreviewShape shape) const;
    [[nodiscard]] double view_scale(PreviewShape shape) const;
    [[nodiscard]] bool has_imported_solid() const
    {
        return imported_.has_value();
    }
    // Called after the previous frame's fence has signaled.
    void show_imported_solid(SolidView view);
    // Edit results use the current view frame. The caller must finish outstanding draws first.
    void replace_imported_solid(const TopoDS_Solid &result);
    [[nodiscard]] std::expected<void, std::string> rebuild_box(const BoxDimensions &dimensions);
    [[nodiscard]] bool can_undo(PreviewShape shape) const;
    [[nodiscard]] bool can_redo(PreviewShape shape) const;
    void undo(PreviewShape shape);
    void redo(PreviewShape shape);
    void pick_face(PreviewShape shape, const ClipTransform &transform, double ndc_x, double ndc_y);
    void clear_selection() { selected_face_.reset(); }
    [[nodiscard]] const std::optional<SelectedBRepFace> &selected_face() const
    {
        return selected_face_;
    }

    void create_pipeline(vk::Format color_format);
    void record(const vk::raii::CommandBuffer &commands, vk::Extent2D extent, PreviewShape shape,
                const ClipTransform &transform) const;
    void draw_triangles(const vk::raii::CommandBuffer &commands, vk::Extent2D extent, const ClipTransform &transform,
                        vk::Buffer vertices, std::uint32_t vertex_count) const;
    void draw_indexed_triangles(const vk::raii::CommandBuffer &commands, vk::Extent2D extent, const ClipTransform &transform,
                                vk::Buffer mesh, vk::DeviceSize index_offset, std::uint32_t index_count,
                                PreviewVertexLayout vertex_layout = PreviewVertexLayout::mesh) const;

  private:
    void bind_mesh_pipeline(const vk::raii::CommandBuffer &commands, vk::Extent2D extent, const ClipTransform &transform,
                            vk::Buffer vertices, vk::Pipeline pipeline) const;

    struct MeshBuffer
    {
        vk::raii::DeviceMemory memory;
        vk::raii::Buffer buffer;
        vk::DeviceSize index_offset;
        SolidView view;
    };

    struct SolidSnapshot
    {
        MeshBuffer mesh;
        std::optional<BoxDimensions> box_dimensions;
    };
    using History = SingleStepHistory<std::unique_ptr<SolidSnapshot>>;

    // Only the parametric box and the currently imported solid are editable.
    auto edit_history(this auto &self, PreviewShape shape) -> decltype(&self.box_)
    {
        switch (shape)
        {
        case PreviewShape::box:
            return &self.box_;
        case PreviewShape::imported:
            return self.imported_ ? &*self.imported_ : nullptr;
        default:
            return nullptr;
        }
    }
    [[nodiscard]] std::unique_ptr<SolidSnapshot> prepare_snapshot(SolidView view,
                                                                  std::optional<BoxDimensions> dimensions) const;
    void commit_edit(History &history, const TopoDS_Solid &result, std::optional<BoxDimensions> dimensions);

    // clang-format off
    [[nodiscard]] auto upload_mesh(SolidView view) const                -> MeshBuffer;
    [[nodiscard]] auto mesh_for(PreviewShape shape) const              -> const MeshBuffer &;
    // clang-format on

    const vk::raii::Device &device_;
    vk::PhysicalDeviceMemoryProperties memory_properties_;
    vk::Format depth_format_;
    History box_;
    MeshBuffer cylinder_;
    MeshBuffer plate_with_hole_cut_;
    MeshBuffer plate_with_hole_extrusion_;
    std::optional<History> imported_;
    std::optional<SelectedBRepFace> selected_face_;
    vk::raii::PipelineLayout layout_{nullptr};
    vk::raii::Pipeline pipeline_{nullptr};
    vk::raii::Pipeline nurbs_pipeline_{nullptr};
};

namespace
{
using formlight_geometry::render::find_memory_type;
using formlight_geometry::render::load_shader;
constexpr vk::ImageSubresourceRange depth_range{vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1};
constexpr auto depth_layout = vk::ImageLayout::eDepthStencilAttachmentOptimal;
constexpr BoxDimensions plate_dimensions{.length = 100.0, .width = 80.0, .height = 20.0};
constexpr double plate_hole_radius = 20.0;
constexpr auto mesh_stages = vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment;

static_assert(sizeof(ClipTransform) == 64 && offsetof(ClipTransform, w) == 48);
static_assert(offsetof(MeshVertex, normal) == 12 && sizeof(MeshVertex) == 24);

SolidView make_box_view(const BoxDimensions &dimensions)
{
    const auto model = make_box(dimensions);
    return {model.shape, {.origin = {dimensions.length / 2, dimensions.width / 2, dimensions.height / 2}}};
}

SolidView make_cylinder_view()
{
    constexpr double radius = 40.0;
    constexpr double height = 60.0;
    BRepPrimAPI_MakeCylinder cylinder{radius, height};
    constexpr gp_Pnt center{0.0, 0.0, 0.5 * height};
    return {cylinder.Solid(), {.origin = center}};
}

SolidView make_plate_view(const TopoDS_Solid &plate)
{
    constexpr gp_Pnt center{0.5 * plate_dimensions.length, 0.5 * plate_dimensions.width, 0.5 * plate_dimensions.height};
    return {plate, {.origin = center}};
}

vk::Format choose_depth_format(const vk::raii::PhysicalDevice &physical_device)
{
    for (const auto format : {vk::Format::eD32Sfloat, vk::Format::eD16Unorm})
    {
        if (const auto features = physical_device.getFormatProperties2(format).formatProperties.optimalTilingFeatures;
            features & vk::FormatFeatureFlagBits::eDepthStencilAttachment)
        {
            return format;
        }
    }
    throw std::runtime_error("No supported depth attachment format for the B-Rep preview");
}

} // namespace

vk::ImageMemoryBarrier2 PreviewDepthTarget::render_barrier() const
{
    constexpr auto stages =
        vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests;
    constexpr auto depth_read = vk::AccessFlagBits2::eDepthStencilAttachmentRead;
    constexpr auto depth_write = vk::AccessFlagBits2::eDepthStencilAttachmentWrite;

    vk::ImageMemoryBarrier2 barrier;
    barrier.srcStageMask = stages;
    barrier.srcAccessMask = depth_write;
    barrier.dstStageMask = stages;
    barrier.dstAccessMask = depth_read | depth_write;
    barrier.oldLayout = vk::ImageLayout::eUndefined;
    barrier.newLayout = depth_layout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = *image;
    barrier.subresourceRange = depth_range;
    return barrier;
}

vk::RenderingAttachmentInfo PreviewDepthTarget::attachment() const
{
    vk::RenderingAttachmentInfo info;
    info.imageView = *view;
    info.imageLayout = depth_layout;
    info.loadOp = vk::AttachmentLoadOp::eClear;
    info.storeOp = vk::AttachmentStoreOp::eDontCare;
    info.clearValue = vk::ClearDepthStencilValue{1.0F, 0};
    return info;
}

BRepPreview::BRepPreview(const vk::raii::PhysicalDevice &physical_device, const vk::raii::Device &device)
    : device_(device), memory_properties_(physical_device.getMemoryProperties2().memoryProperties),
      depth_format_(choose_depth_format(physical_device)),
      box_(prepare_snapshot(make_box_view(BoxDimensions{}), BoxDimensions{})),
      cylinder_(upload_mesh(make_cylinder_view())),
      plate_with_hole_cut_(upload_mesh(make_plate_view(cut_plate_with_hole(plate_dimensions, plate_hole_radius)))),
      plate_with_hole_extrusion_(
          upload_mesh(make_plate_view(extrude_plate_with_hole(plate_dimensions, plate_hole_radius))))
{
    constexpr vk::PushConstantRange mesh_parameters{mesh_stages, 0, sizeof(ClipTransform) + sizeof(std::uint32_t)};
    vk::PipelineLayoutCreateInfo info;
    info.setPushConstantRanges(mesh_parameters);
    layout_ = vk::raii::PipelineLayout{device_, info};
}

auto BRepPreview::prepare_snapshot(SolidView view, std::optional<BoxDimensions> dimensions) const
    -> std::unique_ptr<SolidSnapshot>
{
    return std::make_unique<SolidSnapshot>(SolidSnapshot{upload_mesh(std::move(view)), dimensions});
}

void BRepPreview::commit_edit(History &history, const TopoDS_Solid &result, std::optional<BoxDimensions> dimensions)
{
    auto view = history.current()->mesh.view.with_edit(result);
    auto replacement = prepare_snapshot(std::move(view), dimensions);
    history.commit(std::move(replacement));
    clear_selection();
}

BoxDimensions BRepPreview::box_dimensions() const
{
    return box_.current()->box_dimensions.value();
}

const TopoDS_Solid &BRepPreview::source_solid(const PreviewShape shape) const
{
    return TopoDS::Solid(mesh_for(shape).view.mesh.source_shape);
}

double BRepPreview::view_scale(const PreviewShape shape) const
{
    return mesh_for(shape).view.frame.view_scale;
}

void BRepPreview::show_imported_solid(SolidView view)
{
    imported_.emplace(prepare_snapshot(std::move(view), std::nullopt));
    clear_selection();
}

void BRepPreview::replace_imported_solid(const TopoDS_Solid &result)
{
    if (!imported_)
    {
        throw std::logic_error("Open a STEP solid before applying an edit");
    }
    commit_edit(*imported_, result, std::nullopt);
}

std::expected<void, std::string> BRepPreview::rebuild_box(const BoxDimensions &dimensions)
{
    if (dimensions == box_dimensions())
    {
        return {};
    }

    try
    {
        const auto model = make_box(dimensions);
        commit_edit(box_, model.shape, dimensions);
        return {};
    }
    catch (const vk::DeviceLostError &)
    {
        throw;
    }
    catch (const std::exception &error)
    {
        const std::string_view message{error.what()};
        return std::unexpected(message.empty() ? std::string{"Unknown error"} : std::string{message});
    }
}

bool BRepPreview::can_undo(const PreviewShape shape) const
{
    const auto *history = edit_history(shape);
    return history && history->can_undo();
}

bool BRepPreview::can_redo(const PreviewShape shape) const
{
    const auto *history = edit_history(shape);
    return history && history->can_redo();
}

void BRepPreview::undo(const PreviewShape shape)
{
    if (auto *history = edit_history(shape); history && history->can_undo())
    {
        history->undo();
        clear_selection();
    }
}

void BRepPreview::redo(const PreviewShape shape)
{
    if (auto *history = edit_history(shape); history && history->can_redo())
    {
        history->redo();
        clear_selection();
    }
}

void BRepPreview::pick_face(const PreviewShape shape, const ClipTransform &transform, const double ndc_x, const double ndc_y)
{
    selected_face_ = mesh_for(shape).view.pick(transform, ndc_x, ndc_y);
}

auto BRepPreview::mesh_for(const PreviewShape shape) const -> const MeshBuffer &
{
    switch (shape)
    {
    case PreviewShape::box:
        return box_.current()->mesh;
    case PreviewShape::cylinder:
        return cylinder_;
    case PreviewShape::plate_with_hole_cut:
        return plate_with_hole_cut_;
    case PreviewShape::plate_with_hole_extrusion:
        return plate_with_hole_extrusion_;
    case PreviewShape::imported:
        return imported_.value().current()->mesh;
    }
    throw std::logic_error("Unknown B-Rep preview shape");
}

auto BRepPreview::upload_mesh(SolidView view) const -> MeshBuffer
{
    const auto &mesh = view.mesh;
    const auto vertices = std::as_bytes(std::span{mesh.vertices});
    const auto indices = std::as_bytes(std::span{mesh.indices});

    vk::BufferCreateInfo info;
    info.size = vertices.size() + indices.size();
    info.usage = vk::BufferUsageFlagBits::eVertexBuffer | vk::BufferUsageFlagBits::eIndexBuffer;
    // Destroy the buffer before its bound memory if an upload fails.
    vk::raii::DeviceMemory memory{nullptr};
    vk::raii::Buffer buffer{device_, info};
    const auto requirements = device_.getBufferMemoryRequirements2({*buffer}).memoryRequirements;
    const auto memory_type =
        find_memory_type(memory_properties_, requirements.memoryTypeBits, vk::MemoryPropertyFlagBits::eHostVisible);
    vk::MemoryDedicatedAllocateInfo dedicated;
    dedicated.buffer = *buffer;
    memory = vk::raii::DeviceMemory{device_, {requirements.size, memory_type, &dedicated}};
    device_.bindBufferMemory2(vk::BindBufferMemoryInfo{*buffer, *memory, 0});
    {
        const auto unmap = [&memory](void *) { memory.unmapMemory(); };
        const std::unique_ptr<void, decltype(unmap)> mapped{memory.mapMemory(0, VK_WHOLE_SIZE), unmap};
        auto *destination = static_cast<std::byte *>(mapped.get());
        std::memcpy(destination, vertices.data(), vertices.size());
        std::memcpy(destination + vertices.size(), indices.data(), indices.size());
        if (!(memory_properties_.memoryTypes[memory_type].propertyFlags & vk::MemoryPropertyFlagBits::eHostCoherent))
        {
            device_.flushMappedMemoryRanges(vk::MappedMemoryRange{*memory, 0, VK_WHOLE_SIZE});
        }
    }
    return {.memory = std::move(memory),
            .buffer = std::move(buffer),
            .index_offset = vertices.size(),
            .view = std::move(view)};
}

vk::Format BRepPreview::depth_format() const
{
    return depth_format_;
}

PreviewDepthTarget BRepPreview::create_depth_target(const vk::Extent2D extent) const
{
    vk::ImageCreateInfo info;
    info.imageType = vk::ImageType::e2D;
    info.format = depth_format_;
    info.extent = vk::Extent3D{extent.width, extent.height, 1};
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = vk::SampleCountFlagBits::e1;
    info.tiling = vk::ImageTiling::eOptimal;
    info.usage = vk::ImageUsageFlagBits::eDepthStencilAttachment;

    PreviewDepthTarget target{
        .memory = vk::raii::DeviceMemory{nullptr},
        .image = vk::raii::Image{device_, info},
        .view = vk::raii::ImageView{nullptr},
    };
    const auto requirements = device_.getImageMemoryRequirements2({*target.image}).memoryRequirements;
    const auto memory_type =
        find_memory_type(memory_properties_, requirements.memoryTypeBits, vk::MemoryPropertyFlagBits::eDeviceLocal);
    vk::MemoryDedicatedAllocateInfo dedicated;
    dedicated.image = *target.image;
    target.memory = vk::raii::DeviceMemory{device_, {requirements.size, memory_type, &dedicated}};
    device_.bindImageMemory2(vk::BindImageMemoryInfo{*target.image, *target.memory, 0});
    target.view =
        vk::raii::ImageView{device_, {{}, *target.image, vk::ImageViewType::e2D, depth_format_, {}, depth_range}};
    return target;
}

void BRepPreview::create_pipeline(const vk::Format color_format)
{
    const auto vertex_shader = load_shader(device_, "brep_preview.vert.spv");
    const auto fragment_shader = load_shader(device_, "brep_preview.frag.spv");
    const std::array stages{
        vk::PipelineShaderStageCreateInfo{{}, vk::ShaderStageFlagBits::eVertex, *vertex_shader, "vertexMain"},
        vk::PipelineShaderStageCreateInfo{{}, vk::ShaderStageFlagBits::eFragment, *fragment_shader, "fragmentMain"},
    };

    vk::VertexInputBindingDescription binding{0, sizeof(MeshVertex), vk::VertexInputRate::eVertex};
    std::array attributes{
        vk::VertexInputAttributeDescription{0, 0, vk::Format::eR32G32B32Sfloat, offsetof(MeshVertex, position)},
        vk::VertexInputAttributeDescription{1, 0, vk::Format::eR32G32B32Sfloat, offsetof(MeshVertex, normal)},
    };
    vk::PipelineVertexInputStateCreateInfo vertex_input;
    vertex_input.setVertexBindingDescriptions(binding).setVertexAttributeDescriptions(attributes);
    constexpr vk::PipelineInputAssemblyStateCreateInfo assembly{{}, vk::PrimitiveTopology::eTriangleList};

    vk::PipelineViewportStateCreateInfo viewport;
    viewport.viewportCount = 1;
    viewport.scissorCount = 1;
    constexpr std::array dynamic_states{vk::DynamicState::eViewport, vk::DynamicState::eScissor};
    vk::PipelineDynamicStateCreateInfo dynamic;
    dynamic.setDynamicStates(dynamic_states);

    vk::PipelineRasterizationStateCreateInfo raster;
    raster.polygonMode = vk::PolygonMode::eFill;
    raster.cullMode = vk::CullModeFlagBits::eBack;
    raster.frontFace = vk::FrontFace::eCounterClockwise;
    raster.lineWidth = 1.0F;
    constexpr vk::PipelineMultisampleStateCreateInfo samples{{}, vk::SampleCountFlagBits::e1};

    vk::PipelineDepthStencilStateCreateInfo depth;
    depth.depthTestEnable = VK_TRUE;
    depth.depthWriteEnable = VK_TRUE;
    depth.depthCompareOp = vk::CompareOp::eLess;

    vk::PipelineColorBlendAttachmentState color;
    color.colorWriteMask = vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
                           vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;
    vk::PipelineColorBlendStateCreateInfo blend;
    blend.setAttachments(color);

    vk::PipelineRenderingCreateInfo rendering;
    rendering.setColorAttachmentFormats(color_format);
    rendering.depthAttachmentFormat = depth_format_;

    vk::GraphicsPipelineCreateInfo info;
    info.pNext = &rendering;
    info.setStages(stages);
    info.pVertexInputState = &vertex_input;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &samples;
    info.pDepthStencilState = &depth;
    info.pColorBlendState = &blend;
    info.pDynamicState = &dynamic;
    info.layout = *layout_;
    pipeline_ = vk::raii::Pipeline{device_, nullptr, info};
    using formlight_geometry::render::NurbsGridVertex;
    binding.stride = sizeof(NurbsGridVertex);
    attributes[1].offset = offsetof(NurbsGridVertex, normal);
    attributes[1].format = vk::Format::eR32G32B32A32Sfloat;
    raster.cullMode = vk::CullModeFlagBits::eNone;
    nurbs_pipeline_ = vk::raii::Pipeline{device_, nullptr, info};
}

void BRepPreview::bind_mesh_pipeline(const vk::raii::CommandBuffer &commands, const vk::Extent2D extent,
                                     const ClipTransform &transform, const vk::Buffer vertices,
                                     const vk::Pipeline pipeline) const
{
    const auto width = static_cast<float>(extent.width);
    const auto height = static_cast<float>(extent.height);

    commands.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline);
    commands.setViewport(0, vk::Viewport{0.0F, 0.0F, width, height, 0.0F, 1.0F});
    commands.setScissor(0, vk::Rect2D{{0, 0}, extent});
    commands.pushConstants<ClipTransform>(*layout_, mesh_stages, 0, transform);
    commands.pushConstants<std::uint32_t>(*layout_, mesh_stages, sizeof(ClipTransform), 0U);
    commands.bindVertexBuffers(0, vertices, vk::DeviceSize{0});
}

void BRepPreview::draw_triangles(const vk::raii::CommandBuffer &commands, const vk::Extent2D extent,
                                 const ClipTransform &transform, const vk::Buffer vertices,
                                 const std::uint32_t vertex_count) const
{
    bind_mesh_pipeline(commands, extent, transform, vertices, *pipeline_);
    commands.draw(vertex_count, 1, 0, 0);
}

void BRepPreview::record(const vk::raii::CommandBuffer &commands, const vk::Extent2D extent, const PreviewShape shape,
                         const ClipTransform &transform) const
{
    const auto &mesh = mesh_for(shape);
    bind_mesh_pipeline(commands, extent, transform, *mesh.buffer, *pipeline_);
    commands.bindIndexBuffer(*mesh.buffer, mesh.index_offset, vk::IndexType::eUint32);
    const auto count = static_cast<std::uint32_t>(mesh.view.mesh.indices.size());
    if (!selected_face_)
    {
        commands.drawIndexed(count, 1, 0, 0, 0);
        return;
    }
    const auto &face = mesh.view.mesh.faces.at(selected_face_->properties.face_index);
    // Each triangle is drawn once, with the normal depth test for all three ranges.
    if (face.first_index > 0)
    {
        commands.drawIndexed(face.first_index, 1, 0, 0, 0);
    }
    if (const auto after = face.first_index + face.index_count; after < count)
    {
        commands.drawIndexed(count - after, 1, after, 0, 0);
    }
    commands.pushConstants<std::uint32_t>(*layout_, mesh_stages, sizeof(ClipTransform), 1U);
    commands.drawIndexed(face.index_count, 1, face.first_index, 0, 0);
}

void BRepPreview::draw_indexed_triangles(const vk::raii::CommandBuffer &commands, const vk::Extent2D extent,
                                         const ClipTransform &transform, const vk::Buffer mesh,
                                         const vk::DeviceSize index_offset, const std::uint32_t index_count,
                                         const PreviewVertexLayout vertex_layout) const
{
    const auto pipeline = vertex_layout == PreviewVertexLayout::nurbs_grid ? *nurbs_pipeline_ : *pipeline_;
    bind_mesh_pipeline(commands, extent, transform, mesh, pipeline);
    commands.bindIndexBuffer(mesh, index_offset, vk::IndexType::eUint32);
    commands.drawIndexed(index_count, 1, 0, 0, 0);
}
