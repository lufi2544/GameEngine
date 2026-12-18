/* date = December 17th 2026 */

/** Nearest whole number (no CRT): halves go up. */
internal_f f32
UIRound(f32 value)
{
	f32 shifted = value + 0.5f;
	s32 whole = (s32)shifted;
	if((f32)whole > shifted)
	{
		whole -= 1;
	}
	return (f32)whole;
}

/** Height a one line text box gets with the current font and padding (TextContent on y). */
internal_f f32
UITextBoxHeight(ui_state_t *ui)
{
	font_t *font = UI_STACK_TOP(ui, font);
	f32 line = font ? FontLineHeight(font) : 0.0f;
	return line + UI_STACK_TOP(ui, text_padding);
}

global_f u32
UIFormatF32(char *dest, u32 capacity, f32 value, u32 decimals)
{
	f32 magnitude = (value < 0.0f) ? -value : value;
	if((value != value) || (magnitude >= 1000000.0f))
	{
		return TextWriteF32(dest, capacity, value); // nan, inf, huge: as they are
	}
	if(decimals > 6)
	{
		decimals = 6;
	}

	u32 power = 1;
	for(u32 idx = 0;
		idx < decimals;
		++idx)
	{
		power *= 10;
	}
	// f64: magnitude * power goes up to 10^12 with 6 decimals.
	u64 scaled = (u64)((f64)magnitude * (f64)power + 0.5);
	u32 whole = (u32)(scaled / power);
	u32 fraction = (u32)(scaled % power);

	char buffer[32];
	u32 length = 0;
	if((value < 0.0f) && (scaled != 0))
	{
		buffer[length++] = '-'; // "-0" only exists when something rounds to it: shown as "0"
	}
	length += TextWriteU32(&buffer[length], sizeof(buffer) - length, whole);

	if(fraction != 0)
	{
		u32 digits = decimals;
		while((fraction % 10) == 0)
		{
			fraction /= 10;
			--digits;
		}
		buffer[length++] = '.';
		// Leading zeros of the fraction ("0.05": fraction 5, 2 digits).
		char fraction_text[16];
		u32 fraction_length = TextWriteU32(fraction_text, sizeof(fraction_text), fraction);
		for(u32 idx = fraction_length;
			idx < digits;
			++idx)
		{
			buffer[length++] = '0';
		}
		bytes_copy(&buffer[length], fraction_text, fraction_length);
		length += fraction_length;
	}

	if(length > capacity)
	{
		return 0;
	}
	bytes_copy(dest, buffer, length);
	return length;
}

global_f ui_signal_t
UILabel(ui_state_t *ui, char *string)
{
	ui_box_t *box = UIBuildBox(ui, UIBoxFlag_DrawText, string);
	box->text_color = ui->theme.text;
	return UISignalFromBox(ui, box);
}

global_f ui_signal_t
UIButton(ui_state_t *ui, char *string)
{
	u32 flags = UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_DrawText |
	            UIBoxFlag_DrawHotEffects | UIBoxFlag_TextCenterX;
	ui_box_t *box = UIBuildBox(ui, flags, string);
	box->background_color = ui->theme.button_background;
	box->border_color = ui->theme.border;
	box->text_color = ui->theme.text;
	return UISignalFromBox(ui, box);
}

internal_f ui_box_t*
UILayoutBoxBegin(ui_state_t *ui, char *string, u32 axis)
{
	ui_box_t *box = UIBuildBox(ui, 0, string);
	box->pref_size[UIAxis_X] = UIChildrenSum(1.0f);
	box->pref_size[UIAxis_Y] = UIChildrenSum(1.0f);
	box->child_layout_axis = axis;
	UIPushParent(ui, box);
	return box;
}

global_f ui_box_t*
UIRowBegin(ui_state_t *ui, char *string)
{
	return UILayoutBoxBegin(ui, string, UIAxis_X);
}

global_f void
UIRowEnd(ui_state_t *ui)
{
	UIPopParent(ui);
}

global_f ui_box_t*
UIColumnBegin(ui_state_t *ui, char *string)
{
	return UILayoutBoxBegin(ui, string, UIAxis_Y);
}

global_f void
UIColumnEnd(ui_state_t *ui)
{
	UIPopParent(ui);
}

global_f void
UISpacer(ui_state_t *ui, f32 pixels)
{
	u32 axis = UI_STACK_TOP(ui, parent)->child_layout_axis;
	ui_box_t *box = UIBuildBox(ui, 0, "");
	box->pref_size[axis] = UIPixels(pixels, 1.0f);
	box->pref_size[1 - axis] = UIPixels(0.0f, 1.0f);
}

global_f void
UISeparator(ui_state_t *ui)
{
	// A box with room around the line, and the line floating in its middle.
	u32 along = UI_STACK_TOP(ui, parent)->child_layout_axis; // the separator takes room along this axis
	u32 across = 1 - along;
	f32 room = 7.0f;

	ui_box_t *box = UIBuildBox(ui, 0, "");
	box->pref_size[along] = UIPixels(room, 1.0f);
	box->pref_size[across] = UIParentPct(1.0f, 0.0f);
	UIPushParent(ui, box);
	ui_box_t *line = UIBuildBox(ui, UIBoxFlag_DrawBackground | UIBoxFlag_FloatingX | UIBoxFlag_FloatingY, "");
	line->pref_size[along] = UIPixels(1.0f, 1.0f);
	line->pref_size[across] = UIParentPct(1.0f, 0.0f);
	line->fixed_position[along] = (f32)(u32)(room * 0.5f);
	line->background_color = ui->theme.border;
	UIPopParent(ui);
}

global_f ui_box_t*
UIPanelBegin(ui_state_t *ui, char *title, ui_rect_t rect)
{
	u32 flags = UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_Clip | UIBoxFlag_FloatingX |
	            UIBoxFlag_FloatingY;
	ui_box_t *panel = UIBuildBox(ui, flags, title);
	panel->fixed_position[UIAxis_X] = rect.x0;
	panel->fixed_position[UIAxis_Y] = rect.y0;
	panel->pref_size[UIAxis_X] = UIPixels(rect.x1 - rect.x0, 1.0f);
	panel->pref_size[UIAxis_Y] = UIChildrenSum(1.0f);
	panel->child_layout_axis = UIAxis_Y;
	panel->background_color = ui->theme.panel_background;
	panel->border_color = ui->theme.border;
	UIPushParent(ui, panel);

	// Title bar: keyless (the panel's key already says which panel), the display part of the title.
	ui_box_t *bar = UIBuildBox(ui, UIBoxFlag_DrawBackground | UIBoxFlag_DrawText, "");
	UIBoxSetText(ui, bar, title, UIDisplayLength(title));
	bar->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
	bar->background_color = ui->theme.title_background;
	bar->text_color = ui->theme.text;

	// The contents scroll when the panel has a maximum height and they do not fit (keyed: the panel's key seeds it).
	ui_box_t *contents = UIBuildBox(ui, UIBoxFlag_ScrollY | UIBoxFlag_Clip, "###ui_panel_contents");
	contents->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
	contents->pref_size[UIAxis_Y] = UIChildrenSum(1.0f);
	contents->child_layout_axis = UIAxis_Y;
	if(rect.y1 > rect.y0)
	{
		f32 room = (rect.y1 - rect.y0) - UITextBoxHeight(ui); // minus the title bar
		contents->max_height = (room > 1.0f) ? room : 1.0f;
	}
	UIPushParent(ui, contents);
	UISpacer(ui, UI_PANEL_MARGIN);
	return contents;
}

global_f void
UIPanelEnd(ui_state_t *ui)
{
	UISpacer(ui, UI_PANEL_MARGIN);
	UIPopParent(ui); // contents
	UIPopParent(ui); // panel
}

global_f ui_signal_t
UICheckbox(ui_state_t *ui, char *string, b32 *value)
{
	// One clickable row: the square and the text are pieces of it (they do not take the mouse).
	ui_box_t *row = UIBuildBox(ui, UIBoxFlag_Clickable, string);
	row->pref_size[UIAxis_X] = UIChildrenSum(1.0f);
	row->pref_size[UIAxis_Y] = UIChildrenSum(1.0f);
	row->child_layout_axis = UIAxis_X;
	ui_signal_t signal = UISignalFromBox(ui, row);
	if(signal.b_clicked)
	{
		*value = !*value;
	}

	f32 size = UITextBoxHeight(ui);
	f32 inset = 4.0f;
	UIPushParent(ui, row);
	{
		// The square: as tall as the text box, with a gap so it does not touch the text.
		ui_box_t *cell = UIBuildBox(ui, 0, "");
		cell->pref_size[UIAxis_X] = UIPixels(size, 1.0f);
		cell->pref_size[UIAxis_Y] = UIPixels(size, 1.0f);
		UIPushParent(ui, cell);
		ui_box_t *square = UIBuildBox(ui, UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_FloatingX |
		                                  UIBoxFlag_FloatingY, "");
		square->fixed_position[UIAxis_X] = inset * 0.5f;
		square->fixed_position[UIAxis_Y] = inset * 0.5f;
		square->pref_size[UIAxis_X] = UIPixels(size - inset, 1.0f);
		square->pref_size[UIAxis_Y] = UIPixels(size - inset, 1.0f);
		square->background_color = ui->theme.field_background;
		square->border_color = signal.b_hovering ? ui->theme.accent : ui->theme.border;
		if(*value)
		{
			UIPushParent(ui, square);
			ui_box_t *check = UIBuildBox(ui, UIBoxFlag_DrawBackground | UIBoxFlag_FloatingX | UIBoxFlag_FloatingY, "");
			check->fixed_position[UIAxis_X] = inset * 0.75f;
			check->fixed_position[UIAxis_Y] = inset * 0.75f;
			check->pref_size[UIAxis_X] = UIPixels(size - inset * 2.5f, 1.0f);
			check->pref_size[UIAxis_Y] = UIPixels(size - inset * 2.5f, 1.0f);
			check->background_color = ui->theme.accent;
			UIPopParent(ui);
		}
		UIPopParent(ui);

		ui_box_t *label = UIBuildBox(ui, UIBoxFlag_DrawText, "");
		UIBoxSetText(ui, label, string, UIDisplayLength(string));
		label->text_color = ui->theme.text;
	}
	UIPopParent(ui);
	return signal;
}

enum enum_ui_edit_result
{
	UIEdit_Typing,   // still being typed into
	UIEdit_Commit,   // accepted: the text is in ui->edit_text
	UIEdit_Cancel,   // Esc: nothing changes
};

internal_f b32
UIEditAccepts(u8 c, b32 b_numeric)
{
	if(!b_numeric)
	{
		return (c >= 32) && (c <= 126);
	}
	return ((c >= '0') && (c <= '9')) || (c == '.') || (c == '-') || (c == '+') || (c == 'e') || (c == 'E');
}

/** The focused text widget's frame: this frame's typing first (typing "5" and Enter in one frame keeps the 5), then
 * Esc, Enter, or a press anywhere but on the box itself. Only for the box that has the focus. */
internal_f u32
UIEditUpdate(ui_state_t *ui, ui_signal_t *signal, b32 b_numeric)
{
	ui_input_t *input = &ui->input;
	for(u32 idx = 0;
		idx < input->text_count;
		++idx)
	{
		u8 c = input->text[idx];
		if(c == UI_TEXT_BACKSPACE)
		{
			if(ui->b_edit_select_all)
			{
				ui->edit_length = 0;
			}
			else if(ui->edit_length > 0)
			{
				--ui->edit_length;
			}
			ui->b_edit_select_all = false;
		}
		else if(UIEditAccepts(c, b_numeric))
		{
			if(ui->b_edit_select_all)
			{
				ui->edit_length = 0;
				ui->b_edit_select_all = false;
			}
			if(ui->edit_length < UI_EDIT_MAX)
			{
				ui->edit_text[ui->edit_length++] = (char)c;
			}
		}
	}

	if(input->b_escape_pressed)
	{
		UIClearFocus(ui);
		return UIEdit_Cancel;
	}
	if(input->b_enter_pressed || (input->b_left_pressed && !signal->b_pressed))
	{
		UIClearFocus(ui);
		return UIEdit_Commit;
	}
	return UIEdit_Typing;
}

/** What a focused box shows: the typed text and a caret. All selected: in the accent colour (the first key replaces
 * it). */
internal_f void
UIEditShow(ui_state_t *ui, ui_box_t *box)
{
	char text[UI_EDIT_MAX + 1];
	bytes_copy(text, ui->edit_text, ui->edit_length);
	text[ui->edit_length] = '|';
	UIBoxSetText(ui, box, text, ui->edit_length + 1);
	box->text_color = ui->b_edit_select_all ? ui->theme.accent : ui->theme.text;
	box->border_color = ui->theme.accent;
}

global_f char*
UIEditText(ui_state_t *ui, u32 *length)
{
	*length = ui->edit_length;
	return ui->edit_text;
}

internal_f ui_box_t*
UIFieldRowBegin(ui_state_t *ui, char *string, f32 width)
{
	UIRowBegin(ui, "");

	ui_box_t *label = UIBuildBox(ui, UIBoxFlag_DrawText, "");
	UIBoxSetText(ui, label, string, UIDisplayLength(string));
	label->text_color = ui->theme.text_weak;

	u32 flags = UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_DrawText |
	            UIBoxFlag_DrawHotEffects | UIBoxFlag_Clip;
	ui_box_t *field = UIBuildBox(ui, flags, string);
	field->pref_size[UIAxis_X] = UIPixels(width, 1.0f);
	field->background_color = ui->theme.field_background;
	field->border_color = ui->theme.border;
	field->text_color = ui->theme.text;
	return field;
}

global_f ui_signal_t
UIDragNumber(ui_state_t *ui, char *string, f32 *value, f32 per_pixel, f32 snap)
{
	ui_box_t *field = UIFieldRowBegin(ui, string, UI_DRAG_NUMBER_WIDTH);
	ui_signal_t signal = UISignalFromBox(ui, field);

	char text[32];
	u32 length = 0;
	if(field->key && (ui->focus_key == field->key))
	{
		// Being typed into: the mouse does not drag it.
		u32 result = UIEditUpdate(ui, &signal, true);
		if(result == UIEdit_Commit)
		{
			f32 typed = 0.0f;
			if(TextParseF32(ui->edit_text, ui->edit_length, &typed))
			{
				*value = typed;
				signal.b_committed = true;
			}
		}
	}
	else
	{
		if(signal.b_pressed)
		{
			ui->drag_start_value = *value;
		}
		if((signal.b_dragging || signal.b_released) && signal.b_drag_started)
		{
			f32 dragged = ui->drag_start_value + signal.drag_delta_x * per_pixel;
			if(ui->input.b_ctrl && (snap > 0.0f))
			{
				dragged = UIRound(dragged / snap) * snap;
			}
			*value = dragged;
		}
		if(signal.b_clicked && !signal.b_drag_started)
		{
			// A click, not a drag: type the value.
			length = UIFormatF32(text, sizeof(text), *value, UI_DRAG_NUMBER_DECIMALS);
			UISetFocus(ui, field, text, length);
		}
	}

	// The text after this frame's changes: a new value shows this same frame.
	if(field->key && (ui->focus_key == field->key))
	{
		UIEditShow(ui, field);
	}
	else
	{
		if(signal.b_dragging && signal.b_drag_started)
		{
			field->text_color = ui->theme.accent;
		}
		length = UIFormatF32(text, sizeof(text), *value, UI_DRAG_NUMBER_DECIMALS);
		UIBoxSetText(ui, field, text, length);
	}

	UIRowEnd(ui);
	return signal;
}

global_f ui_signal_t
UITextField(ui_state_t *ui, char *string, char *text, u32 length)
{
	ui_box_t *field = UIFieldRowBegin(ui, string, UI_TEXT_FIELD_WIDTH);
	ui_signal_t signal = UISignalFromBox(ui, field);

	if(field->key && (ui->focus_key == field->key))
	{
		if(UIEditUpdate(ui, &signal, false) == UIEdit_Commit)
		{
			signal.b_committed = true;
		}
	}
	else if(signal.b_clicked)
	{
		UISetFocus(ui, field, text, length);
	}

	if(field->key && (ui->focus_key == field->key))
	{
		UIEditShow(ui, field);
	}
	else if(signal.b_committed)
	{
		// The caller stores it after this call: show the accepted text already, not the old one for a frame.
		UIBoxSetText(ui, field, ui->edit_text, ui->edit_length);
	}
	else
	{
		UIBoxSetText(ui, field, text, length);
	}

	UIRowEnd(ui);
	return signal;
}

global_f b32
UIDropdownBegin(ui_state_t *ui, char *string, char *current, u32 length)
{
	ui_box_t *field = UIFieldRowBegin(ui, string, UI_TEXT_FIELD_WIDTH);
	ui_signal_t signal = UISignalFromBox(ui, field);
	// A click while open never gets here as a click: the press outside the list closed it and was eaten.
	if(signal.b_clicked && field->key)
	{
		UIPopupOpen(ui, field->key);
	}
	b32 b_open = UIPopupIsOpen(ui, field->key);
	if(b_open)
	{
		field->border_color = ui->theme.accent;
	}
	UIBoxSetText(ui, field, current, length);
	UIRowEnd(ui);

	return b_open && UIPopupBegin(ui, field->key, field->rect);
}

global_f b32
UIDropdownItem(ui_state_t *ui, char *text, b32 b_current)
{
	u32 flags = UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawText | UIBoxFlag_DrawHotEffects;
	ui_box_t *item = UIBuildBox(ui, flags, text);
	item->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
	item->background_color = ui->theme.panel_background;
	item->text_color = b_current ? ui->theme.accent : ui->theme.text;
	b32 b_clicked = UISignalFromBox(ui, item).b_clicked;
	if(b_clicked)
	{
		UIPopupClose(ui);
	}
	return b_clicked;
}

global_f void
UIDropdownEnd(ui_state_t *ui)
{
	UIPopupEnd(ui);
}
