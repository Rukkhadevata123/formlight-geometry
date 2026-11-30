export module formlight_geometry.ui.brep_workspace;

import std;
import formlight_geometry.render.preview.brep_preview;
import formlight_geometry.ui.box_editor;
import formlight_geometry.ui.plate_step_panel;
import formlight_geometry.ui.renderer_status_panel;

export class BRepWorkspace
{
  public:
    explicit BRepWorkspace(BRepPreview &preview) : preview_(preview), box_(preview.box_dimensions())
    {
    }
    [[nodiscard]] bool draw_open_step(bool requested);
    void clear_selection();
    [[nodiscard]] std::optional<PreviewShape> draw_controls(PreviewMode mode);

  private:
    BRepPreview &preview_;
    BoxEditor box_;
    PlateStepPanel plate_;
    std::string path_;
    std::string error_;
};
