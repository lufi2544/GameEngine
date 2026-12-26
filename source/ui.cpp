/* date = December 17th 2026 */

// Styles a box gets when nobody pushed anything (the bottom of every stack, set at UIBeginFrame).
#define UI_DEFAULT_TEXT_PADDING     6.0f
#define UI_DEFAULT_BACKGROUND_COLOR UI_COLOR(37, 37, 44, 255)
#define UI_DEFAULT_TEXT_COLOR       UI_COLOR(220, 220, 220, 255)
#define UI_DEFAULT_BORDER_COLOR     UI_COLOR(70, 70, 82, 255)
#define UI_HOT_BRIGHTEN             18  // added to each channel of a hot background (DrawHotEffects)
#define UI_ACTIVE_BRIGHTEN          36  // ... of an active one
#define UI_IMAGE_HOT_VEIL           UI_COLOR(255, 255, 255, 40) // over a hot image (DrawImage + DrawHotEffects)
#define UI_IMAGE_ACTIVE_VEIL        UI_COLOR(0, 0, 0, 70)       // ... over an active one

/////////////////////
//// Stacks
// The same three lines for every style: a macro instead of nine copies. The bottom entry (the default) is never popped.

#define UI_STACK_PUSH(ui, name, value)                                                      \
	if((ui)->stacks.name##_count < UI_STACK_MAX)                                            \
	{                                                                                       \
		(ui)->stacks.name[(ui)->stacks.name##_count++] = (value);                           \
	}                                                                                       \
	else                                                                                    \
	{                                                                                       \
		LOG(LogUI, Warning, "The " #name " stack is full (%u), push ignored", UI_STACK_MAX);   \
	}

#define UI_STACK_POP(ui, name)                                                              \
	if((ui)->stacks.name##_count > 1)                                                       \
	{                                                                                       \
		--(ui)->stacks.name##_count;                                                        \
	}                                                                                       \
	else                                                                                    \
	{                                                                                       \
		LOG(LogUI, Warning, "Pop of " #name " without a push, ignored");                       \
	}

#define UI_STACK_TOP(ui, name) ((ui)->stacks.name[(ui)->stacks.name##_count - 1])

#define UI_STACK_RESET(ui, name, value)                                                     \
	(ui)->stacks.name[0] = (value);                                                         \
	(ui)->stacks.name##_count = 1;

global_f void
UIPushParent(ui_state_t *ui, ui_box_t *box)
{
	UI_STACK_PUSH(ui, parent, box);
}

global_f void
UIPopParent(ui_state_t *ui)
{
	UI_STACK_POP(ui, parent);
}

global_f void
UIPushChildLayoutAxis(ui_state_t *ui, u32 axis)
{
	UI_STACK_PUSH(ui, child_layout_axis, axis);
}

global_f void
UIPopChildLayoutAxis(ui_state_t *ui)
{
	UI_STACK_POP(ui, child_layout_axis);
}

global_f void
UIPushPrefWidth(ui_state_t *ui, ui_size_t size)
{
	UI_STACK_PUSH(ui, pref_width, size);
}

global_f void
UIPopPrefWidth(ui_state_t *ui)
{
	UI_STACK_POP(ui, pref_width);
}

global_f void
UIPushPrefHeight(ui_state_t *ui, ui_size_t size)
{
	UI_STACK_PUSH(ui, pref_height, size);
}

global_f void
UIPopPrefHeight(ui_state_t *ui)
{
	UI_STACK_POP(ui, pref_height);
}

global_f void
UIPushFont(ui_state_t *ui, font_t *font)
{
	UI_STACK_PUSH(ui, font, font);
}

global_f void
UIPopFont(ui_state_t *ui)
{
	UI_STACK_POP(ui, font);
}

global_f void
UIPushTextPadding(ui_state_t *ui, f32 padding)
{
	UI_STACK_PUSH(ui, text_padding, padding);
}

global_f void
UIPopTextPadding(ui_state_t *ui)
{
	UI_STACK_POP(ui, text_padding);
}

global_f void
UIPushBackgroundColor(ui_state_t *ui, ui_color_t color)
{
	UI_STACK_PUSH(ui, background_color, color);
}

global_f void
UIPopBackgroundColor(ui_state_t *ui)
{
	UI_STACK_POP(ui, background_color);
}

global_f void
UIPushTextColor(ui_state_t *ui, ui_color_t color)
{
	UI_STACK_PUSH(ui, text_color, color);
}

global_f void
UIPopTextColor(ui_state_t *ui)
{
	UI_STACK_POP(ui, text_color);
}

global_f void
UIPushTextScale(ui_state_t *ui, f32 scale)
{
	UI_STACK_PUSH(ui, text_scale, scale);
}

global_f void
UIPopTextScale(ui_state_t *ui)
{
	UI_STACK_POP(ui, text_scale);
}

global_f void
UIPushLabelWidth(ui_state_t *ui, f32 width)
{
	UI_STACK_PUSH(ui, label_width, width);
}

global_f void
UIPopLabelWidth(ui_state_t *ui)
{
	UI_STACK_POP(ui, label_width);
}

global_f void
UIPushBorderColor(ui_state_t *ui, ui_color_t color)
{
	UI_STACK_PUSH(ui, border_color, color);
}

global_f void
UIPopBorderColor(ui_state_t *ui)
{
	UI_STACK_POP(ui, border_color);
}
/////////////////////
//// Sizes

global_f ui_size_t
UIPixels(f32 pixels, f32 strictness)
{
	ui_size_t size = { UISize_Pixels, pixels, strictness };
	return size;
}

global_f ui_size_t
UITextContent(f32 strictness)
{
	ui_size_t size = { UISize_TextContent, 0.0f, strictness };
	return size;
}

global_f ui_size_t
UIParentPct(f32 pct, f32 strictness)
{
	ui_size_t size = { UISize_ParentPct, pct, strictness };
	return size;
}

global_f ui_size_t
UIChildrenSum(f32 strictness)
{
	ui_size_t size = { UISize_ChildrenSum, 0.0f, strictness };
	return size;
}

/////////////////////
//// Helpers

internal_f b32
UIRectContains(ui_rect_t rect, f32 x, f32 y)
{
	return (x >= rect.x0) && (x < rect.x1) && (y >= rect.y0) && (y < rect.y1);
}

internal_f ui_rect_t
UIRectIntersect(ui_rect_t a, ui_rect_t b)
{
	ui_rect_t result;
	result.x0 = (a.x0 > b.x0) ? a.x0 : b.x0;
	result.y0 = (a.y0 > b.y0) ? a.y0 : b.y0;
	result.x1 = (a.x1 < b.x1) ? a.x1 : b.x1;
	result.y1 = (a.y1 < b.y1) ? a.y1 : b.y1;
	return result;
}

internal_f b32
UIRectIsEmpty(ui_rect_t rect)
{
	return (rect.x1 <= rect.x0) || (rect.y1 <= rect.y0);
}

internal_f ui_color_t
UIColorBrighten(ui_color_t color, u32 amount)
{
	ui_color_t result = color & 0xFF000000; // alpha as it is
	for(u32 channel = 0;
		channel < 3;
		++channel)
	{
		u32 value = ((color >> (channel * 8)) & 0xFF) + amount;
		if(value > 255)
		{
			value = 255;
		}
		result |= value << (channel * 8);
	}
	return result;
}

/** Index of the first "##" in the string, or its length if there is none: the part that is shown. */
internal_f u32
UIDisplayLength(char *string)
{
	u32 idx = 0;
	while(string[idx])
	{
		if((string[idx] == '#') && (string[idx + 1] == '#'))
		{
			return idx;
		}
		++idx;
	}
	return idx;
}

global_f u64
UIKeyFromString(u64 seed, char *string)
{
	if(string[0] == 0)
	{
		return 0; // keyless
	}

	// "###": only what follows counts, the shown part can change and the box stays the same.
	char *hashed = string;
	for(u32 idx = 0;
		string[idx];
		++idx)
	{
		if((string[idx] == '#') && (string[idx + 1] == '#') && (string[idx + 2] == '#'))
		{
			hashed = &string[idx + 3];
			break;
		}
	}

	// FNV-1a, 64 bits, started from the seed (the parent's key) so equal strings in different parents differ.
	u64 hash = 14695981039346656037ull ^ seed;
	for(u32 idx = 0;
		hashed[idx];
		++idx)
	{
		hash ^= (u8)hashed[idx];
		hash *= 1099511628211ull;
	}
	return (hash != 0) ? hash : 1; // 0 means keyless
}

internal_f ui_box_t*
UIFindBox(ui_state_t *ui, u64 key)
{
	ui_box_t *box = ui->table[key % UI_BOX_TABLE_SIZE];
	while(box && (box->key != key))
	{
		box = box->hash_next;
	}
	return box;
}

internal_f void
UIFreeBox(ui_state_t *ui, ui_box_t *box)
{
	box->b_in_use = false;
	box->key = 0;
	box->hash_next = ui->free_boxes;
	ui->free_boxes = box;
}

internal_f ui_box_t*
UIAllocateBox(ui_state_t *ui)
{
	ui_box_t *box = ui->free_boxes;
	if(!box)
	{
		return 0;
	}
	ui->free_boxes = box->hash_next;
	*box = {};
	return box;
}

/////////////////////
//// Init / frame

global_f b32
UIInit(ui_state_t *ui, arena_t *arena)
{
	*ui = {};
	u64 boxes_size = sizeof(ui_box_t) * UI_MAX_BOXES;
	u64 hits_size = sizeof(ui_hit_t) * UI_MAX_BOXES;
	if((arena->used + boxes_size + hits_size + UI_FRAME_MEMORY) > arena->size)
	{
		LOG(LogUI, Error, "UIInit: the UI memory (%llu bytes) does not fit in the arena", boxes_size + hits_size + UI_FRAME_MEMORY);
		return false;
	}

	ui->boxes = (ui_box_t*)push_size(arena, boxes_size);
	ui->hits = (ui_hit_t*)push_size(arena, hits_size);
	ui->frame_memory = push_arena(arena, UI_FRAME_MEMORY);

	ui->theme.panel_background  = UI_COLOR(30, 30, 36, 245);
	ui->theme.title_background  = UI_COLOR(48, 48, 60, 255);
	ui->theme.button_background = UI_COLOR(52, 54, 66, 255);
	ui->theme.field_background  = UI_COLOR(22, 22, 28, 255);
	ui->theme.text              = UI_DEFAULT_TEXT_COLOR;
	ui->theme.text_weak         = UI_COLOR_WEAK;
	ui->theme.border            = UI_DEFAULT_BORDER_COLOR;
	ui->theme.accent            = UI_COLOR_ACCENT;
	ui->theme.background        = UI_COLOR_BACKGROUND;
	ui->theme.panel_padding     = 8.0f;
	ui->theme.row_gap           = 4.0f;
	ui->theme.line_gap          = 2.0f;

	// Every box starts free, linked by hash_next.
	for(u32 idx = UI_MAX_BOXES;
		idx > 0;
		--idx)
	{
		ui->boxes[idx - 1] = {};
		UIFreeBox(ui, &ui->boxes[idx - 1]);
	}
	return true;
}

global_f void
UIBeginFrame(ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw)
{
	++ui->frame_index;
	ui->frame_memory.used = 0;
	ui->b_out_of_boxes = false;
	ui->input = *input;
	ui->draw = draw;

	// Keyless boxes lived one frame.
	while(ui->frame_keyless)
	{
		ui_box_t *box = ui->frame_keyless;
		ui->frame_keyless = box->hash_next;
		UIFreeBox(ui, box);
	}

	// Keyed boxes the last frame did not declare are gone.
	for(u32 bucket = 0;
		bucket < UI_BOX_TABLE_SIZE;
		++bucket)
	{
		ui_box_t **link = &ui->table[bucket];
		while(*link)
		{
			ui_box_t *box = *link;
			if(box->last_frame_touched < (ui->frame_index - 1))
			{
				*link = box->hash_next;
				UIFreeBox(ui, box);
			}
			else
			{
				link = &box->hash_next;
			}
		}
	}

	// What is under the mouse NOW, on the last layout. The last hit in drawing order is the one on top.
	ui->hot_key = 0;
	ui->b_mouse_over_ui = false;
	for(u32 idx = 0;
		idx < ui->hit_count;
		++idx)
	{
		ui_hit_t *hit = &ui->hits[idx];
		if(UIRectContains(hit->rect, input->mouse_x, input->mouse_y))
		{
			ui->b_mouse_over_ui = true;
			ui->hot_key = hit->b_clickable ? hit->key : 0;
		}
	}

	// The wheel scrolls the innermost ScrollY box under the mouse (the layout clamps it to its contents).
	if(input->wheel != 0.0f)
	{
		u64 scroll_key = 0;
		for(u32 idx = 0;
			idx < ui->scroll_hit_count;
			++idx)
		{
			if(UIRectContains(ui->scroll_hits[idx].rect, input->mouse_x, input->mouse_y))
			{
				scroll_key = ui->scroll_hits[idx].key;
			}
		}
		ui_box_t *scroll_box = scroll_key ? UIFindBox(ui, scroll_key) : 0;
		if(scroll_box)
		{
			scroll_box->scroll_y -= input->wheel * UI_SCROLL_PIXELS_PER_NOTCH;
		}
	}

	// The active box is gone, or the release was missed (focus lost): nothing is active any more.
	if(ui->active_key && (!UIFindBox(ui, ui->active_key) || (!input->b_left_down && !input->b_left_released)))
	{
		ui->active_key = 0;
	}

	// The box being typed into is gone (another actor selected, the panel closed): what was typed is dropped.
	if(ui->focus_key && !UIFindBox(ui, ui->focus_key))
	{
		UIClearFocus(ui);
	}

	// The popup: closed if the last frame did not declare it, with Esc, or with a press outside it. That press is the
	// UI's: nothing under it gets it (not a widget, not the world behind).
	ui->b_popup_ate_click = false;
	ui->popup_box = 0;
	if(ui->popup_key)
	{
		b32 b_declared = ui->popup_declared_frame == (ui->frame_index - 1);
		b32 b_press_outside = input->b_left_pressed && !UIRectContains(ui->popup_rect, input->mouse_x, input->mouse_y);
		// The right button outside closes it too, but it is not eaten: it may open the menu of what it was pressed on.
		b32 b_right_outside = input->b_right_pressed && !UIRectContains(ui->popup_rect, input->mouse_x, input->mouse_y);
		if(!b_declared || input->b_escape_pressed || b_press_outside || b_right_outside)
		{
			ui->popup_key = 0;
		}
		if(b_declared && b_press_outside)
		{
			ui->b_popup_ate_click = true;
			ui->hot_key = 0;
			ui->b_mouse_over_ui = true;
		}
	}

	UI_STACK_RESET(ui, child_layout_axis, UIAxis_X);
	UI_STACK_RESET(ui, pref_width, UITextContent(1.0f));
	UI_STACK_RESET(ui, pref_height, UITextContent(1.0f));
	UI_STACK_RESET(ui, font, 0);
	UI_STACK_RESET(ui, text_padding, UI_DEFAULT_TEXT_PADDING);
	UI_STACK_RESET(ui, background_color, UI_DEFAULT_BACKGROUND_COLOR);
	UI_STACK_RESET(ui, text_color, UI_DEFAULT_TEXT_COLOR);
	UI_STACK_RESET(ui, border_color, UI_DEFAULT_BORDER_COLOR);
	UI_STACK_RESET(ui, text_scale, 1.0f);
	UI_STACK_RESET(ui, label_width, 0.0f);

	// The root: the whole window. Built with an empty parent stack, then it is the bottom of it.
	ui->stacks.parent_count = 0;
	ui->root = 0;
	ui_box_t *root = UIBuildBox(ui, 0, "###ui_root");
	root->pref_size[UIAxis_X] = UIPixels(input->window_width, 1.0f);
	root->pref_size[UIAxis_Y] = UIPixels(input->window_height, 1.0f);
	ui->root = root;

	// The popups' root: another whole window, its own tree (no parent), laid out and drawn after root.
	ui->stacks.parent_count = 0;
	ui->popup_root = 0;
	ui_box_t *popup_root = UIBuildBox(ui, 0, "###ui_popup_root");
	popup_root->pref_size[UIAxis_X] = UIPixels(input->window_width, 1.0f);
	popup_root->pref_size[UIAxis_Y] = UIPixels(input->window_height, 1.0f);
	ui->popup_root = popup_root;
	UI_STACK_RESET(ui, parent, root);
}

global_f void
UIPopupOpen(ui_state_t *ui, u64 key)
{
	ui->popup_key = key;
	ui->popup_declared_frame = ui->frame_index; // it may be declared later this frame, or from the next one on
	ui->popup_rect = {};
	ui->popup_search[0] = 0;
	ui->b_popup_new = true;
	ui->popup_open_x = ui->input.mouse_x;
	ui->popup_open_y = ui->input.mouse_y;
}

global_f b32
UIPopupIsOpen(ui_state_t *ui, u64 key)
{
	return key && (ui->popup_key == key);
}

global_f void
UIPopupClose(ui_state_t *ui)
{
	ui->popup_key = 0;
}

global_f b32
UIPopupBegin(ui_state_t *ui, u64 key, ui_rect_t anchor)
{
	if(!UIPopupIsOpen(ui, key) || !ui->popup_root || ui->popup_box)
	{
		return false;
	}
	ui->popup_declared_frame = ui->frame_index;

	UIPushParent(ui, ui->popup_root);
	u32 flags = UIBoxFlag_DrawBackground | UIBoxFlag_DrawBorder | UIBoxFlag_Clip | UIBoxFlag_FloatingX |
	            UIBoxFlag_FloatingY;
	// Keyed: it scrolls (a long list). One popup at a time, so one key; closed it is not declared and the next one
	// starts at the top.
	ui_box_t *box = UIBuildBox(ui, flags | UIBoxFlag_ScrollY, "###ui_popup_box");
	box->fixed_position[UIAxis_X] = anchor.x0;
	box->fixed_position[UIAxis_Y] = anchor.y1;
	ui->popup_anchor_top = anchor.y0;
	box->pref_size[UIAxis_X] = UIPixels(anchor.x1 - anchor.x0, 1.0f);
	box->pref_size[UIAxis_Y] = UIChildrenSum(1.0f);
	box->max_height = UI_POPUP_MAX_HEIGHT;
	box->child_layout_axis = UIAxis_Y;
	box->background_color = ui->theme.panel_background | 0xFF000000; // what is behind is not read through it
	box->border_color = ui->theme.border;
	ui->popup_box = box;
	UIPushParent(ui, box);
	return true;
}

global_f b32
UIPopupBeginAtMouse(ui_state_t *ui, u64 key, f32 width)
{
	return UIPopupBegin(ui, key, ui_rect_t{ ui->popup_open_x, ui->popup_open_y, ui->popup_open_x + width, ui->popup_open_y });
}

global_f void
UIPopupEnd(ui_state_t *ui)
{
	UIPopParent(ui); // the popup box
	UIPopParent(ui); // popup_root
}

global_f b32
UIWantsMouse(ui_state_t *ui)
{
	return ui->b_mouse_over_ui || (ui->active_key != 0) || ui->input.b_mouse_elsewhere;
}

global_f b32
UIWantsKeyboard(ui_state_t *ui)
{
	return (ui->focus_key != 0) || (ui->popup_key != 0) || ui->input.b_keyboard_elsewhere; // an open popup takes Esc (it closes it)
}

global_f void
UISetFocus(ui_state_t *ui, ui_box_t *box, char *text, u32 length)
{
	if(!box || !box->key)
	{
		UIClearFocus(ui);
		return;
	}

	if(length > UI_EDIT_MAX)
	{
		length = UI_EDIT_MAX;
	}
	ui->focus_key = box->key;
	bytes_copy(ui->edit_text, text, length);
	ui->edit_length = length;
	ui->edit_caret = length;
	ui->b_edit_select_all = true;
}

global_f void
UIClearFocus(ui_state_t *ui)
{
	ui->focus_key = 0;
	ui->b_edit_select_all = false;
}

/////////////////////
//// Finding boxes

/** The key that what is in this box starts from: its own, or its nearest ancestor's with one. */
internal_f u64
UIBoxSeed(ui_box_t *box)
{
	while(box && !box->key)
	{
		box = box->parent;
	}
	return box ? box->key : 0;
}

/** The one after this in the tree of root: its first child, its next one, or the next one of who it is in. 0 = it was the last. */
internal_f ui_box_t*
UIBoxAfter(ui_box_t *box, ui_box_t *root)
{
	if(box->first)
	{
		return box->first;
	}
	while((box != root) && !box->next)
	{
		box = box->parent;
	}
	return (box != root) ? box->next : 0;
}

internal_f b32
UIBoxIsSeen(ui_box_t *box)
{
	return (box->visible_rect.x1 > box->visible_rect.x0) && (box->visible_rect.y1 > box->visible_rect.y0);
}

global_f ui_box_t*
UIFindBoxByText(ui_state_t *ui, char *text, b32 b_clickable, u32 *count)
{
	ui_box_t *roots[] = { ui->popup_root, ui->root };
	ui_box_t *found = 0;
	u32 found_count = 0;
	u32 length = cstr_size(text);
	for(u32 root_idx = 0;
		(root_idx < ArrayCount(roots)) && !found;
		++root_idx)
	{
		for(ui_box_t *box = roots[root_idx];
			box;
			box = UIBoxAfter(box, roots[root_idx]))
		{
			b32 b_says_it = (box->text_length == length) && bytes_compare(box->text, text, length);
			if(b_says_it && (!b_clickable || (box->flags & UIBoxFlag_Clickable)) && UIBoxIsSeen(box))
			{
				found = found ? found : box;
				++found_count;
			}
		}
	}
	if(count)
	{
		*count = found_count;
	}
	return found;
}

global_f ui_box_t*
UIFindBoxByKey(ui_state_t *ui, char *string)
{
	ui_box_t *roots[] = { ui->popup_root, ui->root };
	for(u32 root_idx = 0;
		root_idx < ArrayCount(roots);
		++root_idx)
	{
		for(ui_box_t *box = roots[root_idx];
			box;
			box = UIBoxAfter(box, roots[root_idx]))
		{
			if(box->key && (box->key == UIKeyFromString(UIBoxSeed(box->parent), string)) && UIBoxIsSeen(box))
			{
				return box;
			}
		}
	}
	return 0;
}

/////////////////////
//// Building

global_f ui_box_t*
UIBuildBox(ui_state_t *ui, u32 flags, char *string)
{
	ui_box_t *parent = (ui->stacks.parent_count > 0) ? UI_STACK_TOP(ui, parent) : 0;

	// The seed: the nearest keyed ancestor, so the same string under different parents gives different boxes.
	u64 seed = 0;
	for(ui_box_t *ancestor = parent;
		ancestor;
		ancestor = ancestor->parent)
	{
		if(ancestor->key)
		{
			seed = ancestor->key;
			break;
		}
	}

	u64 key = UIKeyFromString(seed, string);
	ui_box_t *box = 0;
	if(key)
	{
		box = UIFindBox(ui, key);
		if(box && (box->last_frame_touched == ui->frame_index))
		{
			// Two boxes with the same key in one frame: the second one gets none (it works, but cannot be hot).
			LOG(LogUI, Warning, "The key of \"%s\" is used twice this frame (use ## to tell them apart)", string);
			box = 0;
			key = 0;
		}
	}

	if(!box)
	{
		box = UIAllocateBox(ui);
		if(!box)
		{
			// Out of boxes: a throwaway box outside the tree, so the caller still has something to write to.
			if(!ui->b_out_of_boxes)
			{
				ui->b_out_of_boxes = true;
				LOG(LogUI, Warning, "Out of boxes (%u), the rest of this frame's UI is not shown", UI_MAX_BOXES);
			}
			static ui_box_t s_dummy;
			s_dummy = {};
			return &s_dummy;
		}

		box->key = key;
		if(key)
		{
			box->b_in_use = true;
			box->hash_next = ui->table[key % UI_BOX_TABLE_SIZE];
			ui->table[key % UI_BOX_TABLE_SIZE] = box;
		}
		else
		{
			box->hash_next = ui->frame_keyless;
			ui->frame_keyless = box;
		}
	}

	// This frame's tree and request (size, rects and the cache links stay from the last frame).
	box->last_frame_touched = ui->frame_index;
	box->parent = parent;
	box->first = 0;
	box->last = 0;
	box->next = 0;
	box->prev = 0;
	if(parent)
	{
		box->prev = parent->last;
		if(parent->last)
		{
			parent->last->next = box;
		}
		else
		{
			parent->first = box;
		}
		parent->last = box;
	}

	box->flags = flags;
	UIBoxSetText(ui, box, string, UIDisplayLength(string));

	box->pref_size[UIAxis_X] = UI_STACK_TOP(ui, pref_width);
	box->pref_size[UIAxis_Y] = UI_STACK_TOP(ui, pref_height);
	box->child_layout_axis = UI_STACK_TOP(ui, child_layout_axis);
	box->fixed_position[UIAxis_X] = 0.0f;
	box->fixed_position[UIAxis_Y] = 0.0f;
	box->font = UI_STACK_TOP(ui, font);
	box->text_padding = UI_STACK_TOP(ui, text_padding);
	box->background_color = UI_STACK_TOP(ui, background_color);
	box->text_color = UI_STACK_TOP(ui, text_color);
	box->border_color = UI_STACK_TOP(ui, border_color);
	box->child_gap = 0.0f;
	box->side_padding = 0.0f;
	box->b_spacer = false;
	box->max_height = 0.0f;
	box->custom_draw = 0;
	box->text_scale = UI_STACK_TOP(ui, text_scale);
	box->image_texture = 0;
	box->image_uv = ui_rect_t{ 0.0f, 0.0f, 1.0f, 1.0f };
	box->image_color = UI_COLOR(255, 255, 255, 255);
	return box;
}

global_f void
UIBoxSetImage(ui_box_t *box, u32 texture, ui_rect_t uv, ui_color_t color)
{
	box->image_texture = texture;
	box->image_uv = uv;
	box->image_color = color;
}

global_f ui_box_t*
UIBuildBoxAt(ui_state_t *ui, u32 flags, char *string, ui_rect_t rect)
{
	ui_box_t *box = UIBuildBox(ui, flags | UIBoxFlag_FloatingX | UIBoxFlag_FloatingY, string);
	box->fixed_position[UIAxis_X] = rect.x0;
	box->fixed_position[UIAxis_Y] = rect.y0;
	f32 width = rect.x1 - rect.x0;
	f32 height = rect.y1 - rect.y0;
	box->pref_size[UIAxis_X] = UIPixels((width > 0.0f) ? width : 0.0f, 1.0f);
	box->pref_size[UIAxis_Y] = UIPixels((height > 0.0f) ? height : 0.0f, 1.0f);
	return box;
}

global_f ui_rect_t
UIRectFromAnchors(ui_rect_t parent, ui_anchors_t anchors, ui_rect_t offsets, f32 scale)
{
	f32 width = parent.x1 - parent.x0;
	f32 height = parent.y1 - parent.y0;
	ui_rect_t rect = {};
	rect.x0 = F32Round(parent.x0 + width * anchors.min_x + offsets.x0 * scale);
	rect.y0 = F32Round(parent.y0 + height * anchors.min_y + offsets.y0 * scale);
	rect.x1 = F32Round(parent.x0 + width * anchors.max_x + offsets.x1 * scale);
	rect.y1 = F32Round(parent.y0 + height * anchors.max_y + offsets.y1 * scale);
	return rect;
}

global_f u32
UIScaleForWindow(f32 window_width, f32 window_height, f32 design_width, f32 design_height)
{
	if((design_width <= 0.0f) || (design_height <= 0.0f))
	{
		return 1;
	}
	f32 times_wide = window_width / design_width;
	f32 times_high = window_height / design_height;
	u32 scale = (u32)F32Floor((times_wide < times_high) ? times_wide : times_high);
	return (scale > 0) ? scale : 1;
}

global_f void
UIBoxSetText(ui_state_t *ui, ui_box_t *box, char *text, u32 length)
{
	box->text = 0;
	box->text_length = 0;
	if(length == 0)
	{
		return;
	}
	if((ui->frame_memory.used + length) > ui->frame_memory.size)
	{
		LOG(LogUI, Warning, "Out of frame memory for text, a text is not shown");
		return;
	}
	box->text = (char*)push_size(&ui->frame_memory, length);
	bytes_copy(box->text, text, length);
	box->text_length = length;
}

global_f ui_signal_t
UISignalFromBox(ui_state_t *ui, ui_box_t *box)
{
	ui_signal_t signal = {};
	signal.box = box;
	u64 key = box->key;
	if(!key || !(box->flags & UIBoxFlag_Clickable))
	{
		return signal; // keyless or not clickable: no signals
	}

	ui_input_t *input = &ui->input;
	signal.b_hovering = (ui->hot_key == key) && ((ui->active_key == 0) || (ui->active_key == key));

	signal.b_right_clicked = signal.b_hovering && input->b_right_pressed;
	if(signal.b_hovering && input->b_left_pressed && ((ui->active_key == 0) || (ui->active_key == key)))
	{
		signal.b_pressed = true;
		if(ui->active_key != key)
		{
			ui->active_key = key;
			ui->press_x = input->mouse_x;
			ui->press_y = input->mouse_y;
			ui->b_drag_started = false;
		}
	}

	if(ui->active_key == key)
	{
		signal.drag_delta_x = input->mouse_x - ui->press_x;
		signal.drag_delta_y = input->mouse_y - ui->press_y;
		b32 b_past_threshold = (signal.drag_delta_x * signal.drag_delta_x + signal.drag_delta_y * signal.drag_delta_y) >=
			(UI_DRAG_THRESHOLD * UI_DRAG_THRESHOLD);
		if(b_past_threshold)
		{
			ui->b_drag_started = true;
		}
		signal.b_drag_started = ui->b_drag_started;
		if(input->b_left_released)
		{
			// active_key is cleared at UIEndFrame: every signal of this box this frame says the same.
			signal.b_released = true;
			signal.b_clicked = (ui->hot_key == key);
			signal.b_double_clicked = signal.b_clicked && (ui->click_key == key) && !ui->b_drag_started &&
			                          (input->time - ui->click_time <= UI_DOUBLE_CLICK_SECONDS);
		}
		else
		{
			signal.b_dragging = input->b_left_down;
		}
	}
	return signal;
}

/////////////////////
//// Layout (one axis at a time, in passes like RAD)

internal_f void
UILayoutIndependent(ui_box_t *box, u32 axis)
{
	ui_size_t size = box->pref_size[axis];
	if(size.kind == UISize_Pixels)
	{
		box->size[axis] = size.value;
	}
	else if(size.kind == UISize_TextContent)
	{
		f32 text = 0.0f;
		if(box->font)
		{
			text = (axis == UIAxis_X) ? FontTextWidth(box->font, box->text, box->text_length) : FontLineHeight(box->font);
			text *= box->text_scale;
		}
		box->size[axis] = (axis == UIAxis_X) ? (text + 2.0f * box->text_padding) : (text + box->text_padding);
	}
	else if(size.kind == UISize_None)
	{
		box->size[axis] = 0.0f;
	}

	for(ui_box_t *child = box->first;
		child;
		child = child->next)
	{
		UILayoutIndependent(child, axis);
	}
}

internal_f b32
UIBoxIsFloating(ui_box_t *box, u32 axis)
{
	u32 flag = (axis == UIAxis_X) ? UIBoxFlag_FloatingX : UIBoxFlag_FloatingY;
	return (box->flags & flag) != 0;
}

/** What a box has for its children: all of it but the padding at its sides. */
internal_f f32
UIBoxInnerSize(ui_box_t *box, u32 axis)
{
	f32 inner = box->size[axis] - ((axis == UIAxis_X) ? (2.0f * box->side_padding) : 0.0f);
	return (inner > 0.0f) ? inner : 0.0f;
}

/** The room between this child and the next one that is not floating. */
internal_f f32
UIBoxGapAfter(ui_box_t *box, ui_box_t *child)
{
	if((box->child_gap <= 0.0f) || child->b_spacer)
	{
		return 0.0f;
	}
	for(ui_box_t *next = child->next;
		next;
		next = next->next)
	{
		if(!UIBoxIsFloating(next, box->child_layout_axis))
		{
			return next->b_spacer ? 0.0f : box->child_gap;
		}
	}
	return 0.0f;
}

internal_f void
UILayoutUpwards(ui_box_t *box, u32 axis)
{
	if((box->pref_size[axis].kind == UISize_ParentPct) && box->parent)
	{
		f32 room = UIBoxIsFloating(box, axis) ? box->parent->size[axis] : UIBoxInnerSize(box->parent, axis);
		box->size[axis] = room * box->pref_size[axis].value;
	}

	for(ui_box_t *child = box->first;
		child;
		child = child->next)
	{
		UILayoutUpwards(child, axis);
	}
}

internal_f void
UILayoutDownwards(ui_box_t *box, u32 axis)
{
	for(ui_box_t *child = box->first;
		child;
		child = child->next)
	{
		UILayoutDownwards(child, axis);
	}

	if(box->pref_size[axis].kind == UISize_ChildrenSum)
	{
		f32 total = 0.0f;
		for(ui_box_t *child = box->first;
			child;
			child = child->next)
		{
			// Floating children take no room; ParentPct ones depend on this size (counting them would be circular).
			if(UIBoxIsFloating(child, axis) || (child->pref_size[axis].kind == UISize_ParentPct))
			{
				continue;
			}
			if(axis == box->child_layout_axis)
			{
				total += child->size[axis] + UIBoxGapAfter(box, child);
			}
			else if(child->size[axis] > total)
			{
				total = child->size[axis];
			}
		}
		box->size[axis] = total + ((axis == UIAxis_X) ? (2.0f * box->side_padding) : 0.0f);
		if((axis == UIAxis_Y) && (box->max_height > 0.0f) && (total > box->max_height))
		{
			box->size[axis] = box->max_height;
		}

		// Now that this size is known, the children that are a share of it (a separator across a column sized by
		// its contents) get theirs, and so does everything below them.
		for(ui_box_t *child = box->first;
			child;
			child = child->next)
		{
			UILayoutUpwards(child, axis);
		}
	}
}

/** Children that do not fit shrink, each by what its strictness lets go of. */
internal_f void
UILayoutSolveViolations(ui_box_t *box, u32 axis)
{
	// What scrolls lets its children be as tall as they want.
	b32 b_scrolls = (axis == UIAxis_Y) && (box->flags & UIBoxFlag_ScrollY);
	f32 available = b_scrolls ? 1e30f : UIBoxInnerSize(box, axis);
	if(axis == box->child_layout_axis)
	{
		// Along the layout axis: the children together.
		f32 total = 0.0f;
		f32 total_allowed = 0.0f;
		for(ui_box_t *child = box->first;
			child;
			child = child->next)
		{
			if(!UIBoxIsFloating(child, axis))
			{
				total += child->size[axis] + UIBoxGapAfter(box, child);
				total_allowed += child->size[axis] * (1.0f - child->pref_size[axis].strictness);
			}
		}

		f32 violation = total - available;
		if((violation > 0.0f) && (total_allowed > 0.0f))
		{
			f32 share = (violation < total_allowed) ? (violation / total_allowed) : 1.0f;
			for(ui_box_t *child = box->first;
				child;
				child = child->next)
			{
				if(!UIBoxIsFloating(child, axis))
				{
					child->size[axis] -= child->size[axis] * (1.0f - child->pref_size[axis].strictness) * share;
				}
			}
		}
	}
	else
	{
		// Across it: each child on its own.
		for(ui_box_t *child = box->first;
			child;
			child = child->next)
		{
			f32 violation = child->size[axis] - available;
			f32 allowed = child->size[axis] * (1.0f - child->pref_size[axis].strictness);
			if(!UIBoxIsFloating(child, axis) && (violation > 0.0f))
			{
				child->size[axis] -= (violation < allowed) ? violation : allowed;
			}
		}
	}

	for(ui_box_t *child = box->first;
		child;
		child = child->next)
	{
		UILayoutSolveViolations(child, axis);
	}
}

internal_f void
UILayoutPosition(ui_box_t *box, u32 axis)
{
	// Scrolling: everything goes up by scroll_y, kept between the top and the end of the contents.
	f32 offset = 0.0f;
	if((axis == UIAxis_Y) && (box->flags & UIBoxFlag_ScrollY))
	{
		f32 content = 0.0f;
		for(ui_box_t *child = box->first;
			child;
			child = child->next)
		{
			if(UIBoxIsFloating(child, axis))
			{
				continue;
			}
			if(axis == box->child_layout_axis)
			{
				content += child->size[axis] + UIBoxGapAfter(box, child);
			}
			else if(child->size[axis] > content)
			{
				content = child->size[axis];
			}
		}
		box->content_height = content;
		f32 most = content - box->size[axis];
		if(box->scroll_y > most)
		{
			box->scroll_y = most;
		}
		if(box->scroll_y < 0.0f)
		{
			box->scroll_y = 0.0f;
		}
		offset = -box->scroll_y;
	}

	offset += (axis == UIAxis_X) ? box->side_padding : 0.0f;
	f32 cursor = offset;
	for(ui_box_t *child = box->first;
		child;
		child = child->next)
	{
		if(UIBoxIsFloating(child, axis))
		{
			child->rel_position[axis] = child->fixed_position[axis];
		}
		else if(axis == box->child_layout_axis)
		{
			child->rel_position[axis] = cursor;
			cursor += child->size[axis] + UIBoxGapAfter(box, child);
		}
		else
		{
			child->rel_position[axis] = offset;
		}
		UILayoutPosition(child, axis);
	}
}

/** Final rects from the relative positions, and what of them is visible (cut by Clip ancestors). */
internal_f void
UILayoutRects(ui_box_t *box, ui_rect_t clip)
{
	f32 origin_x = box->parent ? box->parent->rect.x0 : 0.0f;
	f32 origin_y = box->parent ? box->parent->rect.y0 : 0.0f;
	box->rect.x0 = origin_x + box->rel_position[UIAxis_X];
	box->rect.y0 = origin_y + box->rel_position[UIAxis_Y];
	box->rect.x1 = box->rect.x0 + box->size[UIAxis_X];
	box->rect.y1 = box->rect.y0 + box->size[UIAxis_Y];
	box->visible_rect = UIRectIntersect(box->rect, clip);

	ui_rect_t children_clip = (box->flags & UIBoxFlag_Clip) ? box->visible_rect : clip;
	for(ui_box_t *child = box->first;
		child;
		child = child->next)
	{
		UILayoutRects(child, children_clip);
	}
}

/////////////////////
//// Drawing

internal_f void
UIDrawBox(ui_state_t *ui, ui_box_t *box, ui_rect_t clip, b32 b_inside_clickable)
{
	ui_draw_list_t *draw = ui->draw;
	UIDrawSetClip(draw, clip);
	ui_rect_t rect = box->rect;

	if(box->flags & UIBoxFlag_DrawBackground)
	{
		ui_color_t color = box->background_color;
		if((box->flags & UIBoxFlag_DrawHotEffects) && box->key)
		{
			if(ui->active_key == box->key)
			{
				color = UIColorBrighten(color, UI_ACTIVE_BRIGHTEN);
			}
			else if(ui->hot_key == box->key)
			{
				color = UIColorBrighten(color, UI_HOT_BRIGHTEN);
			}
		}
		UIDrawRect(draw, rect, color);
	}
	if(box->flags & UIBoxFlag_DrawImage)
	{
		UIDrawImage(draw, rect, box->image_uv, box->image_color, box->image_texture);
		// A veil over it, not a tint: an image can not be made brighter than it is by multiplying its colour.
		if((box->flags & UIBoxFlag_DrawHotEffects) && box->key)
		{
			if(ui->active_key == box->key)
			{
				UIDrawRect(draw, rect, UI_IMAGE_ACTIVE_VEIL);
			}
			else if(ui->hot_key == box->key)
			{
				UIDrawRect(draw, rect, UI_IMAGE_HOT_VEIL);
			}
		}
	}
	if(box->custom_draw)
	{
		box->custom_draw(draw, box);
	}

	if(box->flags & UIBoxFlag_DrawBorder)
	{
		UIDrawFrame(draw, rect, 1.0f, box->border_color);
	}

	// Scrolled out of sight: its letters would only take room in the list.
	if((box->flags & UIBoxFlag_DrawText) && box->font && (box->text_length > 0) && !UIRectIsEmpty(box->visible_rect))
	{
		// The text is cut to the box too (and to the clip): a label never spills over its neighbours.
		UIDrawSetClip(draw, box->visible_rect);
		f32 width = FontTextWidth(box->font, box->text, box->text_length) * box->text_scale;
		f32 x = (box->flags & UIBoxFlag_TextCenterX) ? (rect.x0 + (box->size[UIAxis_X] - width) * 0.5f)
		                                            : (rect.x0 + box->text_padding);
		f32 y = rect.y0 + (box->size[UIAxis_Y] - FontLineHeight(box->font) * box->text_scale) * 0.5f;
		FontEmitScaled(draw, box->font, x, y, box->text, box->text_length, box->text_color, box->text_scale);
	}

	// What takes the mouse, in drawing order (children after their parent: on top of it). The pieces of a clickable
	// widget (the square of a checkbox) do not: the mouse over them is the widget's.
	b32 b_clickable = (box->flags & UIBoxFlag_Clickable) != 0;
	b32 b_takes_mouse = b_clickable || ((box->flags & UIBoxFlag_DrawBackground) && !b_inside_clickable);
	b_takes_mouse = b_takes_mouse && !(box->flags & UIBoxFlag_NoMouse);
	if(b_takes_mouse && !UIRectIsEmpty(box->visible_rect) && (ui->hit_count < UI_MAX_BOXES))
	{
		ui_hit_t *hit = &ui->hits[ui->hit_count++];
		hit->rect = box->visible_rect;
		hit->key = box->key;
		hit->b_clickable = b_clickable;
	}

	b32 b_scrolls = (box->flags & UIBoxFlag_ScrollY) && box->key && !UIRectIsEmpty(box->visible_rect);
	if(b_scrolls && (ui->scroll_hit_count < UI_MAX_SCROLL_BOXES))
	{
		ui_hit_t *hit = &ui->scroll_hits[ui->scroll_hit_count++];
		hit->rect = box->visible_rect;
		hit->key = box->key;
		hit->b_clickable = false;
	}

	ui_rect_t children_clip = (box->flags & UIBoxFlag_Clip) ? box->visible_rect : clip;
	for(ui_box_t *child = box->first;
		child;
		child = child->next)
	{
		UIDrawBox(ui, child, children_clip, b_inside_clickable || b_clickable);
	}

	// The scroll bar, on top of the children: how much of the contents is seen, and where. Only to look at.
	f32 height = box->size[UIAxis_Y];
	if(b_scrolls && (box->content_height > height) && (height > 0.0f))
	{
		UIDrawSetClip(draw, box->visible_rect);
		f32 bar_height = height * height / box->content_height;
		f32 bar_y = rect.y0 + height * box->scroll_y / box->content_height;
		UIDrawRect(draw, ui_rect_t{ rect.x1 - UI_SCROLLBAR_WIDTH - 1.0f, bar_y, rect.x1 - 1.0f, bar_y + bar_height },
		           ui->theme.text_weak);
	}
}

/** Everything under root gets its place, with root at the corner of the window. */
internal_f void
UILayoutTree(ui_box_t *root, ui_rect_t window)
{
	for(u32 axis = 0;
		axis < UIAxis_Num;
		++axis)
	{
		UILayoutIndependent(root, axis);
		UILayoutUpwards(root, axis);
		UILayoutDownwards(root, axis);
		UILayoutSolveViolations(root, axis);
		UILayoutPosition(root, axis);
	}
	root->rel_position[UIAxis_X] = 0.0f;
	root->rel_position[UIAxis_Y] = 0.0f;
	UILayoutRects(root, window);
}

global_f void
UIEndFrame(ui_state_t *ui)
{
	TRACE(UIEndFrame);
	ui_box_t *root = ui->root;
	if(!root)
	{
		return;
	}

	ui_rect_t window = { 0.0f, 0.0f, ui->input.window_width, ui->input.window_height };
	UILayoutTree(root, window);

	ui->hit_count = 0;
	ui->scroll_hit_count = 0;
	UIDrawBox(ui, root, window, false);

	// The popups after everything: drawn on top, and later in the hits (on top for the mouse too).
	ui_box_t *popup_root = ui->popup_root;
	if(popup_root)
	{
		UILayoutTree(popup_root, window);

		// Past the bottom of the window (its height is only known now): above its opener, or as low as it fits.
		ui_box_t *popup = ui->popup_box;
		if(popup && (popup->rect.y1 > window.y1))
		{
			f32 height = popup->rect.y1 - popup->rect.y0;
			f32 top = ui->popup_anchor_top - height;
			if(top < 0.0f)
			{
				top = (window.y1 > height) ? (window.y1 - height) : 0.0f;
			}
			popup->rel_position[UIAxis_Y] = top;
			UILayoutRects(popup_root, window);
		}
		// Past its right side: against it.
		if(popup && (popup->rect.x1 > window.x1))
		{
			f32 left = window.x1 - (popup->rect.x1 - popup->rect.x0);
			popup->rel_position[UIAxis_X] = (left > 0.0f) ? left : 0.0f;
			UILayoutRects(popup_root, window);
		}
		UIDrawBox(ui, popup_root, window, false);
	}
	ui->popup_rect = ui->popup_box ? ui->popup_box->rect : ui_rect_t{};
	UIDrawSetClip(ui->draw, UI_RECT_NO_CLIP);

	// Signals of this frame have seen the release: nothing is active from now on.
	if(ui->input.b_left_released)
	{
		// The click of now, to know the next one is the second. After a double click it starts again: a third is not another.
		b32 b_click = (ui->active_key != 0) && (ui->active_key == ui->hot_key) && !ui->b_drag_started;
		b32 b_double = b_click && (ui->click_key == ui->active_key) && (ui->input.time - ui->click_time <= UI_DOUBLE_CLICK_SECONDS);
		ui->click_key = (b_click && !b_double) ? ui->active_key : 0;
		ui->click_time = ui->input.time;
		ui->active_key = 0;
	}
}
