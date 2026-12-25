/* date = December 17th 2026 */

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

global_f ui_box_t*
UIImage(ui_state_t *ui, char *string, u32 texture, ui_rect_t uv, ui_color_t color, f32 width, f32 height)
{
	UIPushPrefWidth(ui, UIPixels(width, 1.0f));
	UIPushPrefHeight(ui, UIPixels(height, 1.0f));
	ui_box_t *box = UIBuildBox(ui, UIBoxFlag_DrawImage, string);
	UIPopPrefHeight(ui);
	UIPopPrefWidth(ui);
	UIBoxSetImage(box, texture, uv, color);
	return box;
}

global_f ui_signal_t
UIImageButton(ui_state_t *ui, char *string, u32 texture, ui_rect_t uv, f32 width, f32 height, b32 b_disabled)
{
	u32 flags = UIBoxFlag_Clickable | UIBoxFlag_DrawImage;
	if(!b_disabled)
	{
		flags |= UIBoxFlag_DrawHotEffects;
	}
	UIPushPrefWidth(ui, UIPixels(width, 1.0f));
	UIPushPrefHeight(ui, UIPixels(height, 1.0f));
	ui_box_t *box = UIBuildBox(ui, flags, string);
	UIPopPrefHeight(ui);
	UIPopPrefWidth(ui);
	UIBoxSetImage(box, texture, uv, b_disabled ? UI_IMAGE_DISABLED_COLOR : UI_COLOR(255, 255, 255, 255));
	ui_signal_t signal = UISignalFromBox(ui, box);
	if(b_disabled)
	{
		// The mouse is its (nothing behind gets the click), but it does nothing.
		signal.b_pressed = false;
		signal.b_released = false;
		signal.b_clicked = false;
		signal.b_dragging = false;
		signal.b_drag_started = false;
	}
	return signal;
}

global_f ui_box_t*
UIProgressBar(ui_state_t *ui, char *string, f32 fraction, f32 width, f32 height, ui_color_t fill_color, ui_color_t back_color)
{
	f32 filled = (fraction < 0.0f) ? 0.0f : ((fraction > 1.0f) ? 1.0f : fraction);
	UIPushPrefWidth(ui, UIPixels(width, 1.0f));
	UIPushPrefHeight(ui, UIPixels(height, 1.0f));
	ui_box_t *bar = UIBuildBox(ui, UIBoxFlag_DrawBackground | UIBoxFlag_NoMouse, string);
	UIPopPrefHeight(ui);
	UIPopPrefWidth(ui);
	bar->background_color = back_color;
	bar->child_layout_axis = UIAxis_X;

	UIPushParent(ui, bar);
	UIPushPrefWidth(ui, UIPixels(F32Floor(width * filled + 0.5f), 1.0f)); // whole pixels: no blurred edge
	UIPushPrefHeight(ui, UIParentPct(1.0f, 1.0f));
	ui_box_t *fill = UIBuildBox(ui, UIBoxFlag_DrawBackground | UIBoxFlag_NoMouse, "");
	UIPopPrefHeight(ui);
	UIPopPrefWidth(ui);
	fill->background_color = fill_color;
	UIPopParent(ui);
	return bar;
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
	ui_box_t *box = UILayoutBoxBegin(ui, string, UIAxis_X);
	box->child_gap = ui->theme.row_gap;
	return box;
}

global_f void
UIRowEnd(ui_state_t *ui)
{
	UIPopParent(ui);
}

global_f ui_box_t*
UIColumnBegin(ui_state_t *ui, char *string)
{
	ui_box_t *box = UILayoutBoxBegin(ui, string, UIAxis_Y);
	box->child_gap = ui->theme.line_gap;
	return box;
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
	box->b_spacer = true;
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
	box->b_spacer = true;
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
	bar->pref_size[UIAxis_Y] = UIPixels(UITextBoxHeight(ui), 1.0f);
	bar->text_padding += ui->theme.panel_padding; // over the texts under it
	bar->background_color = ui->theme.title_background;
	bar->text_color = ui->theme.text;

	// The contents scroll when the panel has a maximum height and they do not fit (keyed: the panel's key seeds it).
	ui_box_t *contents = UIBuildBox(ui, UIBoxFlag_ScrollY | UIBoxFlag_Clip, "###ui_panel_contents");
	contents->pref_size[UIAxis_X] = UIParentPct(1.0f, 0.0f);
	contents->pref_size[UIAxis_Y] = UIChildrenSum(1.0f);
	contents->child_layout_axis = UIAxis_Y;
	contents->side_padding = ui->theme.panel_padding;
	contents->child_gap = ui->theme.line_gap;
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
	b32 b_column = (UI_STACK_TOP(ui, label_width) > 0.0f); // among fields: its text in their column of labels, the square where they begin
	row->child_gap = ui->theme.row_gap;
	UIPushParent(ui, row);
	{
		if(b_column)
		{
			UIFieldLabel(ui, string);
		}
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

		if(!b_column)
		{
			ui_box_t *label = UIBuildBox(ui, UIBoxFlag_DrawText, "");
			UIBoxSetText(ui, label, string, UIDisplayLength(string));
			label->text_color = ui->theme.text;
		}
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
				ui->edit_caret = 0;
			}
			else if(ui->edit_caret > 0)
			{
				// The one before the caret: the ones after it move back one.
				for(u32 at = ui->edit_caret;
					at < ui->edit_length;
					++at)
				{
					ui->edit_text[at - 1] = ui->edit_text[at];
				}
				--ui->edit_caret;
				--ui->edit_length;
			}
			ui->b_edit_select_all = false;
		}
		else if(UIEditAccepts(c, b_numeric))
		{
			if(ui->b_edit_select_all)
			{
				ui->edit_length = 0;
				ui->edit_caret = 0;
				ui->b_edit_select_all = false;
			}
			if(ui->edit_length < UI_EDIT_MAX)
			{
				// At the caret: the ones after it move on one.
				for(u32 at = ui->edit_length;
					at > ui->edit_caret;
					--at)
				{
					ui->edit_text[at] = ui->edit_text[at - 1];
				}
				ui->edit_text[ui->edit_caret++] = (char)c;
				++ui->edit_length;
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

/** The text being typed with its caret in it, into text (UI_EDIT_MAX + 1 characters, not 0 terminated). How many they are. */
internal_f u32
UIEditWithCaret(ui_state_t *ui, char *text)
{
	bytes_copy(text, ui->edit_text, ui->edit_caret);
	text[ui->edit_caret] = '|';
	bytes_copy(text + ui->edit_caret + 1, ui->edit_text + ui->edit_caret, ui->edit_length - ui->edit_caret);
	return ui->edit_length + 1;
}

/** What a focused box shows: the typed text and a caret. All selected: in the accent colour (the first key replaces
 * it). */
internal_f void
UIEditShow(ui_state_t *ui, ui_box_t *box)
{
	char text[UI_EDIT_MAX + 1];
	UIBoxSetText(ui, box, text, UIEditWithCaret(ui, text));
	box->text_color = ui->b_edit_select_all ? ui->theme.accent : ui->theme.text;
	box->border_color = ui->theme.accent;
}

global_f char*
UIEditText(ui_state_t *ui, u32 *length)
{
	*length = ui->edit_length;
	return ui->edit_text;
}

global_f ui_box_t*
UIFieldLabel(ui_state_t *ui, char *string)
{
	ui_box_t *label = UIBuildBox(ui, UIBoxFlag_DrawText, "");
	UIBoxSetText(ui, label, string, UIDisplayLength(string));
	label->text_color = ui->theme.text_weak;

	// In a column with the others, unless it does not fit there.
	f32 column = UI_STACK_TOP(ui, label_width);
	f32 text_width = label->font ? (FontTextWidth(label->font, label->text, label->text_length) + 2.0f * label->text_padding) : 0.0f;
	if(column > text_width)
	{
		label->pref_size[UIAxis_X] = UIPixels(column, 1.0f);
	}
	return label;
}

internal_f ui_box_t*
UIFieldRowBegin(ui_state_t *ui, char *string, f32 width)
{
	UIRowBegin(ui, "");
	if((UIDisplayLength(string) > 0) || (UI_STACK_TOP(ui, label_width) > 0.0f)) // without a name nor a column, the field is alone
	{
		UIFieldLabel(ui, string);
	}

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
UIDragNumber(ui_state_t *ui, char *string, f32 *value, f32 per_pixel, f32 snap, f32 width)
{
	ui_box_t *field = UIFieldRowBegin(ui, string, width);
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
				dragged = F32Round(dragged / snap) * snap;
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

/** The character of the text (cut in lines this wide) under the mouse, in a box of that text. */
internal_f u32
UITextAreaCharacterAtMouse(ui_state_t *ui, ui_box_t *field, font_t *font, char *text, u32 length, f32 width)
{
	f32 line_height = UITextBoxHeight(ui);
	f32 x = ui->input.mouse_x - field->rect.x0 - UI_STACK_TOP(ui, text_padding);
	f32 y = ui->input.mouse_y - field->rect.y0;

	// The first character of its line, or of the last one.
	u32 start = 0;
	u32 count = FontFitWords(font, text, length, width);
	while((y >= line_height) && (start + count < length))
	{
		start += count;
		count = FontFitWords(font, text + start, length - start, width);
		y -= line_height;
	}

	// The nearest edge between two of its letters. In a line that is not the last one, before the space it is cut at.
	u32 last = (start + count < length) ? (count - 1) : count;
	u32 at = 0;
	while((at < last) && ((FontTextWidth(font, text + start, at) + FontTextWidth(font, text + start, at + 1)) * 0.5f < x))
	{
		++at;
	}
	return start + at;
}

global_f ui_signal_t
UITextArea(ui_state_t *ui, char *string, char *text, u32 length, f32 width)
{
	font_t *font = UI_STACK_TOP(ui, font);
	f32 text_width = width - 2.0f * UI_STACK_TOP(ui, text_padding);

	// The label, and the box: as tall as its lines.
	UIColumnBegin(ui, "");
	ui_box_t *label = UIBuildBox(ui, UIBoxFlag_DrawText, "");
	UIBoxSetText(ui, label, string, UIDisplayLength(string));
	label->text_color = ui->theme.text_weak;
	ui_box_t *field = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_DrawHotEffects | UIBoxFlag_Clip, string);
	field->pref_size[UIAxis_X] = UIPixels(width, 1.0f);
	field->pref_size[UIAxis_Y] = UIChildrenSum(1.0f);
	field->child_layout_axis = UIAxis_Y;
	field->background_color = ui->theme.field_background;
	field->border_color = ui->theme.border;
	ui_signal_t signal = UISignalFromBox(ui, field);

	// Typed into, like UITextField; but a click puts the caret, in the text as it is seen (with the caret that is there).
	char shown[UI_EDIT_MAX + 1];
	b32 b_focus = field->key && (ui->focus_key == field->key);
	if(b_focus && signal.b_pressed)
	{
		u32 shown_length = UIEditWithCaret(ui, shown);
		u32 at = UITextAreaCharacterAtMouse(ui, field, font, shown, shown_length, text_width);
		ui->edit_caret = (at > ui->edit_caret) ? (at - 1) : at;
	}
	if(b_focus && (UIEditUpdate(ui, &signal, false) == UIEdit_Commit))
	{
		signal.b_committed = true;
	}
	else if(!b_focus && signal.b_clicked)
	{
		UISetFocus(ui, field, text, length);
		ui->b_edit_select_all = false;
		ui->edit_caret = UITextAreaCharacterAtMouse(ui, field, font, ui->edit_text, ui->edit_length, text_width);
	}

	// What is seen: what is typed, what was just accepted, or the text there is.
	b_focus = field->key && (ui->focus_key == field->key);
	if(b_focus)
	{
		length = UIEditWithCaret(ui, shown);
		text = shown;
		field->border_color = ui->theme.accent;
	}
	else if(signal.b_committed)
	{
		text = ui->edit_text;
		length = ui->edit_length;
	}

	// Its lines, one at least.
	UIPushParent(ui, field);
	do
	{
		u32 count = FontFitWords(font, text, length, text_width);
		ui_box_t *line = UIBuildBox(ui, UIBoxFlag_DrawText, "");
		UIBoxSetText(ui, line, text, count);
		line->text_color = ui->theme.text;
		text += count;
		length -= count;
	} while(length > 0);
	UIPopParent(ui);
	UIColumnEnd(ui);
	return signal;
}

global_f b32
UISearchField(ui_state_t *ui, char *string, char *text, u32 capacity, f32 width)
{
	UIRowBegin(ui, "");
	u32 flags = UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_DrawText | UIBoxFlag_Clip;
	ui_box_t *field = UIBuildBox(ui, flags, string);
	field->pref_size[UIAxis_X] = UIPixels(width, 1.0f);
	field->background_color = ui->theme.field_background;
	field->border_color = ui->theme.border;
	ui_signal_t signal = UISignalFromBox(ui, field);

	// Typed into: the text is what has been typed so far. Esc empties it.
	b32 b_changed = false;
	if(field->key && (ui->focus_key == field->key))
	{
		b32 b_empty = (UIEditUpdate(ui, &signal, false) == UIEdit_Cancel);
		char typed[UI_EDIT_MAX + 1];
		text_format(typed, (capacity < sizeof(typed)) ? capacity : (u32)sizeof(typed), "%.*s", b_empty ? 0 : (s32)ui->edit_length, ui->edit_text);
		b_changed = !cstr_compare(typed, text);
		text_format(text, capacity, "%s", typed);
	}
	else if(signal.b_clicked)
	{
		UISetFocus(ui, field, text, cstr_size(text));
	}

	// Its x, only with something to empty.
	if(text[0] && UIButton(ui, "x###clear").b_clicked)
	{
		text[0] = 0;
		b_changed = true;
	}

	if(field->key && (ui->focus_key == field->key))
	{
		UIEditShow(ui, field);
	}
	else if(text[0])
	{
		UIBoxSetText(ui, field, text, cstr_size(text));
		field->text_color = ui->theme.text;
	}
	else
	{
		field->text_color = ui->theme.text_weak;
	}
	UIRowEnd(ui);
	return b_changed;
}

global_f b32
UIDropdownBegin(ui_state_t *ui, char *string, char *current, u32 length, f32 width, f32 list_width)
{
	ui_box_t *field = UIFieldRowBegin(ui, string, width);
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

	// Its list, as wide as the field or more.
	ui_rect_t anchor = field->rect;
	anchor.x1 = (anchor.x0 + list_width > anchor.x1) ? (anchor.x0 + list_width) : anchor.x1;
	return b_open && UIPopupBegin(ui, field->key, anchor);
}

global_f char*
UIDropdownSearch(ui_state_t *ui)
{
	// All the width but for its x.
	f32 width = ui->popup_box->pref_size[UIAxis_X].value - 30.0f;
	UISearchField(ui, "Search###popup_search", ui->popup_search, sizeof(ui->popup_search), width);
	if(ui->b_popup_new && ui->popup_box->first)
	{
		UISetFocus(ui, ui->popup_box->first->first, (char*)"", 0);
	}
	ui->b_popup_new = false;
	return ui->popup_search;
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

internal_f f32
UIClamp01(f32 value)
{
	return (value < 0.0f) ? 0.0f : ((value > 1.0f) ? 1.0f : value);
}

global_f void
UIColorToHSV(f32 *rgb, f32 *hsv)
{
	f32 max = (rgb[0] > rgb[1]) ? rgb[0] : rgb[1];
	max = (rgb[2] > max) ? rgb[2] : max;
	f32 min = (rgb[0] < rgb[1]) ? rgb[0] : rgb[1];
	min = (rgb[2] < min) ? rgb[2] : min;
	f32 range = max - min;

	f32 sixths = 0.0f; // of the way around the colours, from red
	if(range > 0.0f)
	{
		if(max == rgb[0])
		{
			sixths = (rgb[1] - rgb[2]) / range;
			sixths += (sixths < 0.0f) ? 6.0f : 0.0f;
		}
		else if(max == rgb[1])
		{
			sixths = (rgb[2] - rgb[0]) / range + 2.0f;
		}
		else
		{
			sixths = (rgb[0] - rgb[1]) / range + 4.0f;
		}
	}
	hsv[0] = sixths / 6.0f;
	hsv[1] = (max > 0.0f) ? (range / max) : 0.0f;
	hsv[2] = max;
}

global_f void
UIColorFromHSV(f32 *hsv, f32 *rgb)
{
	// How much of each: all near its own hue, none on the other side, a ramp in between.
	f32 sixths = hsv[0] * 6.0f;
	f32 pure[3] = { F32Abs(sixths - 3.0f) - 1.0f, 2.0f - F32Abs(sixths - 2.0f), 2.0f - F32Abs(sixths - 4.0f) };
	for(u32 idx = 0;
		idx < 3;
		++idx)
	{
		f32 amount = UIClamp01(pure[idx]);
		rgb[idx] = hsv[2] * (1.0f - hsv[1] * (1.0f - amount));
	}
}

internal_f ui_color_t
UIColorOfHSV(f32 hue, f32 saturation, f32 value)
{
	f32 hsv[3] = { hue, saturation, value };
	f32 rgb[3];
	UIColorFromHSV(hsv, rgb);
	return UI_COLOR((u32)(rgb[0] * 255.0f + 0.5f), (u32)(rgb[1] * 255.0f + 0.5f), (u32)(rgb[2] * 255.0f + 0.5f), 255);
}

/** A frame around a point or a row, white with a dark edge: seen over any colour. */
internal_f void
UIDrawColorMark(ui_draw_list_t *draw, ui_rect_t rect)
{
	ui_color_t colors[2] = { UI_COLOR(0, 0, 0, 255), UI_COLOR(255, 255, 255, 255) };
	for(u32 idx = 0;
		idx < 2;
		++idx)
	{
		f32 in = (f32)idx;
		ui_rect_t r = { rect.x0 + in, rect.y0 + in, rect.x1 - in, rect.y1 - in };
		UIDrawFrame(draw, r, 1.0f, colors[idx]);
	}
}

/** Cells of one colour, not 4 coloured corners: the GPU mixes the corners in linear light, and the colour under the mouse
 * would not be the one it gives. */
internal_f void
UIDrawColorSquare(ui_draw_list_t *draw, ui_box_t *box)
{
	f32 hue = box->custom_values[0];
	ui_rect_t rect = box->rect;
	for(f32 y = 0.0f;
		y < UI_COLOR_SQUARE_HEIGHT;
		y += UI_COLOR_CELL)
	{
		for(f32 x = 0.0f;
			x < UI_COLOR_SQUARE_WIDTH;
			x += UI_COLOR_CELL)
		{
			f32 saturation = x / (UI_COLOR_SQUARE_WIDTH - UI_COLOR_CELL);
			f32 value = 1.0f - y / (UI_COLOR_SQUARE_HEIGHT - UI_COLOR_CELL);
			ui_rect_t cell = { rect.x0 + x, rect.y0 + y, rect.x0 + x + UI_COLOR_CELL, rect.y0 + y + UI_COLOR_CELL };
			UIDrawRect(draw, cell, UIColorOfHSV(hue, saturation, value));
		}
	}

	f32 x = F32Round(rect.x0 + box->custom_values[1] * UI_COLOR_SQUARE_WIDTH);
	f32 y = F32Round(rect.y0 + (1.0f - box->custom_values[2]) * UI_COLOR_SQUARE_HEIGHT);
	UIDrawColorMark(draw, ui_rect_t{ x - 4.0f, y - 4.0f, x + 5.0f, y + 5.0f });
}

internal_f void
UIDrawColorHues(ui_draw_list_t *draw, ui_box_t *box)
{
	ui_rect_t rect = box->rect;
	for(f32 y = 0.0f;
		y < UI_COLOR_SQUARE_HEIGHT;
		y += 2.0f)
	{
		ui_rect_t row = { rect.x0, rect.y0 + y, rect.x1, rect.y0 + y + 2.0f };
		UIDrawRect(draw, row, UIColorOfHSV(y / UI_COLOR_SQUARE_HEIGHT, 1.0f, 1.0f));
	}
	f32 y = F32Round(rect.y0 + box->custom_values[0] * UI_COLOR_SQUARE_HEIGHT);
	UIDrawColorMark(draw, ui_rect_t{ rect.x0 - 2.0f, y - 3.0f, rect.x1 + 2.0f, y + 3.0f });
}

/** The square and the bar. True if something in them was pressed or dragged. */
internal_f b32
UIColorPicker(ui_state_t *ui, f32 *hsv)
{
	b32 b_picked = false;
	UIRowBegin(ui, "###picker");
	UISpacer(ui, 8.0f);

	ui_box_t *square = UIBuildBox(ui, UIBoxFlag_Clickable, "###square");
	square->pref_size[UIAxis_X] = UIPixels(UI_COLOR_SQUARE_WIDTH, 1.0f);
	square->pref_size[UIAxis_Y] = UIPixels(UI_COLOR_SQUARE_HEIGHT, 1.0f);
	ui_signal_t signal = UISignalFromBox(ui, square);
	if(signal.b_pressed || signal.b_dragging)
	{
		hsv[1] = UIClamp01((ui->input.mouse_x - square->rect.x0) / UI_COLOR_SQUARE_WIDTH);
		hsv[2] = 1.0f - UIClamp01((ui->input.mouse_y - square->rect.y0) / UI_COLOR_SQUARE_HEIGHT);
		b_picked = true;
	}

	UISpacer(ui, 10.0f);
	ui_box_t *hues = UIBuildBox(ui, UIBoxFlag_Clickable, "###hues");
	hues->pref_size[UIAxis_X] = UIPixels(UI_COLOR_HUE_WIDTH, 1.0f);
	hues->pref_size[UIAxis_Y] = UIPixels(UI_COLOR_SQUARE_HEIGHT, 1.0f);
	signal = UISignalFromBox(ui, hues);
	if(signal.b_pressed || signal.b_dragging)
	{
		hsv[0] = UIClamp01((ui->input.mouse_y - hues->rect.y0) / UI_COLOR_SQUARE_HEIGHT);
		b_picked = true;
	}
	UISpacer(ui, 8.0f);
	UIRowEnd(ui);

	// After both: the square has the hue of this frame.
	square->custom_draw = UIDrawColorSquare;
	hues->custom_draw = UIDrawColorHues;
	bytes_copy(square->custom_values, hsv, sizeof(square->custom_values));
	bytes_copy(hues->custom_values, hsv, sizeof(hues->custom_values));
	return b_picked;
}

global_f b32
UIColorButton(ui_state_t *ui, char *string, f32 *rgb)
{
	ui_box_t *box = UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder, string);
	box->pref_size[UIAxis_X] = UIPixels(UI_COLOR_BUTTON_WIDTH, 1.0f);
	box->pref_size[UIAxis_Y] = UIPixels(UI_COLOR_BUTTON_HEIGHT, 1.0f);
	ui_signal_t signal = UISignalFromBox(ui, box);
	if(signal.b_clicked && box->key)
	{
		UIPopupOpen(ui, box->key);
		UIColorToHSV(rgb, ui->color_hsv);
		bytes_copy(ui->color_rgb, rgb, sizeof(ui->color_rgb));
	}

	b32 b_open = UIPopupIsOpen(ui, box->key);
	b32 b_changed = false;
	if(b_open && UIPopupBegin(ui, box->key, box->rect))
	{
		ui->popup_box->pref_size[UIAxis_X] = UIChildrenSum(1.0f);
		if(!bytes_compare(ui->color_rgb, rgb, sizeof(ui->color_rgb)))
		{
			UIColorToHSV(rgb, ui->color_hsv); // somebody else changed it
		}
		UISpacer(ui, 8.0f);
		if(UIColorPicker(ui, ui->color_hsv))
		{
			f32 picked[3];
			UIColorFromHSV(ui->color_hsv, picked);
			b_changed = !bytes_compare(picked, rgb, sizeof(picked));
			bytes_copy(rgb, picked, sizeof(picked));
		}
		bytes_copy(ui->color_rgb, rgb, sizeof(ui->color_rgb));
		UISpacer(ui, 8.0f);
		UIPopupEnd(ui);
	}

	// The colour after this frame's changes.
	f32 shown[3] = { UIClamp01(rgb[0]), UIClamp01(rgb[1]), UIClamp01(rgb[2]) };
	box->background_color = UI_COLOR((u32)(shown[0] * 255.0f + 0.5f), (u32)(shown[1] * 255.0f + 0.5f),
	                                 (u32)(shown[2] * 255.0f + 0.5f), 255);
	box->border_color = (b_open || signal.b_hovering) ? ui->theme.accent : ui->theme.border;
	return b_changed;
}
