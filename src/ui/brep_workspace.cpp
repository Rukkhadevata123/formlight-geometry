module;

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_error.h>

module formlight_geometry.ui.brep_workspace;

import std;
import vulkan;
import formlight_geometry.application.solid_view;
import formlight_geometry.render.preview.brep_preview;
import formlight_geometry.ui.renderer_status_panel;

namespace
{
// SDL owns the callback's lifetime. It may finish on another thread after the workspace is closed.
using StepSelection = std::promise<std::filesystem::path>;

void SDLCALL receive_step_file(void *userdata, const char *const *files, int) noexcept
{
    std::unique_ptr<StepSelection> selection{static_cast<StepSelection *>(userdata)};
    try
    {
        if (!files)
        {
            throw std::runtime_error(SDL_GetError());
        }
        const std::string_view utf8 = files[0] ? files[0] : "";
        selection->set_value(std::filesystem::path{std::u8string(utf8.begin(), utf8.end())});
    }
    catch (...)
    {
        selection->set_exception(std::current_exception());
    }
}
} // namespace

void BRepWorkspace::open_step_picker()
{
    if (choosing_step_file())
    {
        return;
    }
    static constexpr SDL_DialogFileFilter filter{"STEP files", "step;stp"};
    auto selection = std::make_unique<StepSelection>();
    pending_ = selection->get_future();
    error_.clear();
    SDL_ShowOpenFileDialog(receive_step_file, selection.release(), &window_, &filter, 1, nullptr, false);
}

bool BRepWorkspace::import_selected_step()
{
    if (!pending_.valid() || pending_.wait_for(std::chrono::seconds{0}) != std::future_status::ready)
    {
        return false;
    }
    try
    {
        const auto path = pending_.get();
        if (path.empty())
        {
            return false;
        }
        preview_.show_imported_solid(open_step_view(path));
        return true;
    }
    catch (const vk::DeviceLostError &)
    {
        throw;
    }
    catch (const std::exception &failure)
    {
        error_ = std::format("Could not open STEP: {}", failure.what());
        return false;
    }
}

void BRepWorkspace::clear_selection()
{
    preview_.clear_selection();
    plate_.status.clear();
}

std::optional<PreviewShape> BRepWorkspace::draw_controls(const PreviewMode mode)
{
    switch (mode)
    {
    case PreviewMode::box:
        box_.draw(preview_);
        return PreviewShape::box;
    case PreviewMode::cylinder:
        return PreviewShape::cylinder;
    case PreviewMode::plate_with_hole_cut:
    case PreviewMode::plate_with_hole_extrusion:
    {
        const auto shape = mode == PreviewMode::plate_with_hole_cut ? PreviewShape::plate_with_hole_cut
                                                                    : PreviewShape::plate_with_hole_extrusion;
        plate_.draw(preview_.source_solid(shape));
        return shape;
    }
    case PreviewMode::imported_solid:
        return PreviewShape::imported;
    default:
        return std::nullopt;
    }
}
