/* date = December 19th 2026 */

/* editor_mode.h. Included from editor.cpp. */

static const editor_mode_desc_t k_editor_modes[] =
{
	{ EditorMode_Select, "Select###mode_select",   EditorUpdateSelect, EditorDrawSelect },
	{ EditorMode_Brush,  "Brush (B)###mode_brush", EditorUpdateBrush,  EditorDrawBrush  },
};
static_assert((ArrayCount(k_editor_modes)) == EditorMode_Num, "One entry per editor mode, in enum order");

global_f editor_mode_desc_t*
EditorActiveMode(editor_t *editor)
{
	u32 mode = !NameIsNone(editor->type_path) ? EditorMode_Select : editor->mode;
	return (editor_mode_desc_t*)&k_editor_modes[mode];
}

global_f ray_t
EditorMouseRay(editor_frame_t *frame)
{
	s32 mouse_x = 0;
	s32 mouse_y = 0;
	InputMousePosition(&mouse_x, &mouse_y);
	return CameraScreenRay(frame->camera, mouse_x, mouse_y, frame->window_width, frame->window_height);
}

global_f void
EditorClickSelect(editor_t *editor, editor_frame_t *frame)
{
	editor->pending_click_frame = frame->frame_number;
}

global_f void
EditorBuildModeUI(editor_t *editor, editor_frame_t *frame, ui_state_t *ui)
{
	UIRowBegin(ui, "");
	for(u32 mode = 0;
		mode < EditorMode_Num;
		++mode)
	{
		ui_signal_t signal = UIButton(ui, k_editor_modes[mode].button);
		if(mode == editor->mode)
		{
			signal.box->text_color = ui->theme.accent;
		}
		if(signal.b_clicked)
		{
			frame->mode_clicked_plus_one = mode + 1;
		}
		UISpacer(ui, 4.0f);
	}
	UIRowEnd(ui);
}
