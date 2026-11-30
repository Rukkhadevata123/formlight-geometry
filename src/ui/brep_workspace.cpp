module;

#include <imgui.h>
#include <imgui_stdlib.h>

module formlight_geometry.ui.brep_workspace;

import std;
import vulkan;
import formlight_geometry.application.solid_view;
import formlight_geometry.render.preview.brep_preview;
import formlight_geometry.ui.renderer_status_panel;

bool BRepWorkspace::draw_open_step(const bool requested)
{
    constexpr auto title = "Open STEP";
    if (requested)
    {
        error_.clear();
        ImGui::OpenPopup(title);
    }
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        return false;
    }

    if (ImGui::IsWindowAppearing())
    {
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(28.0F * ImGui::GetFontSize());
    const bool enter = ImGui::InputText("File path", &path_, ImGuiInputTextFlags_EnterReturnsTrue);
    if (ImGui::IsItemEdited())
    {
        error_.clear();
    }
    ImGui::BeginDisabled(path_.empty());
    const bool open = ImGui::Button("Open");
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool cancel = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);

    bool opened = false;
    if (cancel)
    {
        ImGui::CloseCurrentPopup();
    }
    else if ((enter || open) && !path_.empty())
    {
        try
        {
            const std::filesystem::path file{std::u8string(path_.begin(), path_.end())};
            preview_.show_imported_solid(open_step_view(file));
            opened = true;
            ImGui::CloseCurrentPopup();
        }
        catch (const vk::DeviceLostError &)
        {
            throw;
        }
        catch (const std::exception &failure)
        {
            error_ = failure.what();
        }
    }
    if (!error_.empty())
    {
        ImGui::TextWrapped("%s", error_.c_str());
    }
    ImGui::EndPopup();
    return opened;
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
