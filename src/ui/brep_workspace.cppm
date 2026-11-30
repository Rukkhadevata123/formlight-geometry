module;

#include <SDL3/SDL_video.h>

export module formlight_geometry.ui.brep_workspace;

import std;
import formlight_geometry.render.preview.brep_preview;
import formlight_geometry.ui.box_editor;
import formlight_geometry.ui.plate_step_panel;
import formlight_geometry.ui.renderer_status_panel;

export class BRepWorkspace
{
  public:
    BRepWorkspace(SDL_Window &window, BRepPreview &preview)
        : window_(window), preview_(preview), box_(preview.box_dimensions())
    {
    }
    void open_step_picker();
    [[nodiscard]] bool choosing_step_file() const
    {
        return pending_.valid();
    }
    [[nodiscard]] bool import_selected_step();
    [[nodiscard]] std::string_view step_error() const
    {
        return error_;
    }
    void clear_selection();
    [[nodiscard]] std::optional<PreviewShape> draw_controls(PreviewMode mode);

  private:
    SDL_Window &window_;
    BRepPreview &preview_;
    BoxEditor box_;
    PlateStepPanel plate_;
    std::future<std::filesystem::path> pending_;
    std::string error_;
};
