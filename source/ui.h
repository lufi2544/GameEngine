/* date = December 17th 2026 */

/* Immediate mode UI, after RAD Debugger / Ryan Fleury's design, minimal version. Engine code, generic: whoever wants a
 * UI (today the editor) owns a ui_state_t and, every frame:
 *
 *     UIBeginFrame(ui, &input, draw_list);     // input: mouse and window of this frame (ui_input_t)
 *     UIPushChildLayoutAxis(ui, UIAxis_Y);
 *     ui_box_t *panel = UIBuildBox(ui, UIBoxFlag_DrawBackground, "inspector");
 *     UIPushParent(ui, panel);
 *         if(UISignalFromBox(ui, UIBuildBox(ui, UIBoxFlag_Clickable | UIBoxFlag_DrawText, "Save")).b_clicked) ...
 *     UIPopParent(ui);
 *     UIEndFrame(ui);                          // layout + draw list
 *
 * Every frame the code declares the whole tree of boxes again ("immediate"). Boxes with a key (from their string) are
 * the same box from frame to frame: they keep the rect of the previous frame, which is what the mouse is tested
 * against. Boxes not declared in a frame are recycled at the start of the next one.
 *
 * Strings: "Save" shows and is keyed by "Save" (mixed with the nearest keyed parent: "Save" in two panels are two
 * boxes). "Save##bar" shows "Save", keyed by the whole string. "Save###id" shows "Save", keyed only by "id" (the text
 * can change, the box stays the same). "" = no key: a box for this frame only (layout, decoration); it cannot be hot.
 *
 * Sizes, per axis (ui_size_t): Pixels, TextContent (the text + text_padding), ParentPct (a share of the parent),
 * ChildrenSum (what the children need). Strictness 0..1 = how much of it must be kept when the parent is too small
 * (1 = never shrink, 0 = can shrink to nothing).
 *
 * Signals: from the mouse of this frame and the rects of the previous one (a box built this frame has not been laid
 * out yet). The left button; of the right one, only its press (b_right_clicked: a menu). */

#define UI_MAX_BOXES       2048 // keyed boxes alive at once (pool) + keyless boxes per frame
#define UI_BOX_TABLE_SIZE  1024 // hash buckets of the keyed boxes
#define UI_STACK_MAX       32   // depth of every style stack
#define UI_FRAME_MEMORY    Megabyte(1) // text and keyless boxes of one frame
#define UI_DRAG_THRESHOLD  3.0f // pixels the mouse must move from the press before it is a drag (a click wobbles)
#define UI_DOUBLE_CLICK_SECONDS 0.35 // at most, between the two clicks
#define UI_SCROLL_PIXELS_PER_NOTCH 48.0f // a wheel notch over a ScrollY box
#define UI_SCROLLBAR_WIDTH 4.0f
#define UI_POPUP_MAX_HEIGHT 300.0f      // a longer popup (dropdown list) scrolls
#define UI_MAX_SCROLL_BOXES 32          // ScrollY boxes on screen at once (more: the wheel does not reach them)
#define UI_EDIT_MAX        256  // characters of the text being typed into a box (focus)
#define UI_TEXT_BACKSPACE  8    // in ui_input_t::text: delete the last character

enum enum_ui_axis
{
	UIAxis_X,
	UIAxis_Y,

	UIAxis_Num
};

enum enum_ui_size_kind
{
	UISize_None,         // 0: the box gets no size on this axis
	UISize_Pixels,       // value pixels
	UISize_TextContent,  // the text plus the box's text_padding: on x on each side, on y half on each side
	UISize_ParentPct,    // value (0..1) of the parent's size
	UISize_ChildrenSum,  // along the layout axis the sum of the children, across it the biggest (children that are
	                     // ParentPct on that axis do not count: they get their share once this size is known)
};

struct ui_size_t
{
	u32 kind;        // enum_ui_size_kind
	f32 value;
	f32 strictness;  // 0..1
};

enum enum_ui_box_flags
{
	UIBoxFlag_Clickable       = (1 << 0), // takes the mouse: can be hot / active, gives signals
	UIBoxFlag_DrawBackground  = (1 << 1), // a rect of background_color (blocks the mouse: what is behind does not get
	                                      // it; except inside a Clickable box: it is a piece of that widget)
	UIBoxFlag_DrawBorder      = (1 << 2), // 1 pixel of border_color around
	UIBoxFlag_DrawText        = (1 << 3), // the display part of its string, with font and text_color
	UIBoxFlag_DrawHotEffects  = (1 << 4), // background lighter when hot, more when active
	UIBoxFlag_Clip            = (1 << 5), // children are cut to its rect
	UIBoxFlag_FloatingX       = (1 << 6), // x from fixed_position (relative to the parent), not from the layout
	UIBoxFlag_FloatingY       = (1 << 7),
	UIBoxFlag_TextCenterX     = (1 << 8), // text centred instead of left aligned (with the padding)
	UIBoxFlag_ScrollY         = (1 << 9), // children laid out from -scroll_y, and not shrunk to fit in y (they may be
	                                      // taller: that is what scrolls); the wheel over it scrolls; a bar shows
	                                      // where. Needs a key (scroll_y is kept) and usually Clip
	UIBoxFlag_DrawImage       = (1 << 10), // image_uv of image_texture over its rect, times image_color (UIBoxSetImage),
	                                       // over its background; with DrawHotEffects a light veil when hot, a dark one
	                                       // when active
	UIBoxFlag_NoMouse         = (1 << 11), // never takes the mouse, not even with a background: what is behind gets it
	                                       // (a health bar over the world)
};

struct ui_box_t;

/** Draws what a box cannot by itself (the colours of a picker), over its background and under its border, in its rect. */
typedef void (*ui_box_draw_t)(ui_draw_list_t *draw, ui_box_t *box);

struct ui_box_t
{
	// Tree of this frame.
	ui_box_t *parent;
	ui_box_t *first;
	ui_box_t *last;
	ui_box_t *next;
	ui_box_t *prev;

	// Cache (keyed boxes only).
	ui_box_t *hash_next;
	u64 key;                    // 0 = keyless
	u64 last_frame_touched;
	b32 b_in_use;               // from the pool, keyed: alive in the table

	// What the code asked for this frame.
	u32 flags;                  // enum_ui_box_flags
	char *text;                 // display part, copied to the frame memory (not 0 terminated)
	u32 text_length;
	ui_size_t pref_size[UIAxis_Num];
	u32 child_layout_axis;      // enum_ui_axis
	f32 fixed_position[UIAxis_Num]; // for Floating: relative to the parent's top left
	font_t *font;
	f32 text_padding;           // pixels left and right of the text (half of it above and below)
	ui_color_t background_color;
	ui_color_t text_color;
	ui_color_t border_color;
	ui_box_draw_t custom_draw;  // 0 = nothing more
	f32 custom_values[3];       // for custom_draw
	f32 child_gap;              // pixels between two children, along the axis they are laid out; none next to a spacer or a separator
	f32 side_padding;           // pixels its children leave free on its left and its right
	b32 b_spacer;               // only room (UISpacer, UISeparator)
	f32 max_height;             // > 0: a ChildrenSum height stops there (a panel as tall as its contents, up to it)
	f32 text_scale;             // its letters this many times their size (whole numbers: pixel art stays sharp)
	u32 image_texture;          // DrawImage: an asset manager handle, 0 = the atlas
	ui_rect_t image_uv;         // 0..1 of the texture
	ui_color_t image_color;

	// Scroll (ScrollY, keyed boxes keep it): how far down its children are seen, and how tall they are together.
	f32 scroll_y;
	f32 content_height;

	// Layout result (kept: the next frame's signals use it).
	f32 size[UIAxis_Num];
	f32 rel_position[UIAxis_Num];
	ui_rect_t rect;             // pixels, the whole box
	ui_rect_t visible_rect;     // rect cut by the clip of its ancestors: what the mouse can hit
};

struct ui_signal_t
{
	ui_box_t *box;
	b32 b_hovering;  // the mouse is over it (and nothing on top of it)
	b32 b_pressed;   // left button went down on it this frame: it becomes active
	b32 b_released;  // left button went up this frame while it was active (anywhere)
	b32 b_clicked;   // released over it, having been pressed on it
	b32 b_double_clicked; // ... for the second time in UI_DOUBLE_CLICK_SECONDS (b_clicked is true too)
	b32 b_right_clicked;  // right button went down on it this frame (its menu: UIPopupOpen, UIPopupBeginAtMouse)
	b32 b_dragging;  // active and the button still down
	b32 b_drag_started; // active, and the mouse moved UI_DRAG_THRESHOLD from the press (stays until the release):
	                    // what moves a value; a click that wobbles a pixel does not
	b32 b_committed; // text widgets: what was typed was accepted this frame (Enter or a click elsewhere)
	f32 drag_delta_x; // mouse now - mouse when pressed, pixels
	f32 drag_delta_y;
};

/** The mouse and window of a frame, filled by whoever uses the UI (the editor from g_input, tests by hand). */
struct ui_input_t
{
	f32 mouse_x;          // pixels of the drawing area, origin top left
	f32 mouse_y;
	b32 b_left_down;
	b32 b_left_pressed;   // went down this frame
	b32 b_left_released;  // went up this frame
	b32 b_right_pressed;  // right button went down this frame
	b32 b_ctrl;           // Ctrl held (snapping in widgets)
	f64 time;             // seconds, from whenever (double clicks)
	u8 *text;             // typed this frame, in order: printable ASCII and UI_TEXT_BACKSPACE (input.h's text)
	u32 text_count;
	b32 b_enter_pressed;  // went down this frame
	b32 b_escape_pressed;
	f32 window_width;
	f32 window_height;
	f32 wheel;            // notches this frame, > 0 away from the user (scrolls up)
	b32 b_mouse_elsewhere;    // the mouse is another UI's (another window, the tabs on top): nothing under this one is its either
	b32 b_keyboard_elsewhere; // the same with what is typed
};

/** A rect that takes the mouse, from the last layout, in drawing order (the last one containing the mouse is on top). */
struct ui_hit_t
{
	ui_rect_t rect;
	u64 key;              // 0: blocks the mouse but cannot be hot (background, keyless box)
	b32 b_clickable;
};

struct ui_stacks_t
{
	ui_box_t *parent[UI_STACK_MAX];             u32 parent_count;
	u32 child_layout_axis[UI_STACK_MAX];        u32 child_layout_axis_count;
	ui_size_t pref_width[UI_STACK_MAX];         u32 pref_width_count;
	ui_size_t pref_height[UI_STACK_MAX];        u32 pref_height_count;
	font_t *font[UI_STACK_MAX];                 u32 font_count;
	f32 text_padding[UI_STACK_MAX];             u32 text_padding_count;
	ui_color_t background_color[UI_STACK_MAX];  u32 background_color_count;
	ui_color_t text_color[UI_STACK_MAX];        u32 text_color_count;
	ui_color_t border_color[UI_STACK_MAX];      u32 border_color_count;
	f32 text_scale[UI_STACK_MAX];               u32 text_scale_count;
	f32 label_width[UI_STACK_MAX];              u32 label_width_count; // of the labels of the fields: 0 = as wide as each text
};

/** The colours that mean something, the same everywhere: for the tables that cannot ask the theme. */
#define UI_COLOR_BACKGROUND UI_COLOR(17, 17, 21, 255)
#define UI_COLOR_WEAK       UI_COLOR(150, 150, 160, 255)
#define UI_COLOR_ACCENT     UI_COLOR(255, 140, 0, 255)   // the orange of the selection outline
#define UI_COLOR_ERROR      UI_COLOR(255, 95, 95, 255)
#define UI_COLOR_WARNING    UI_COLOR(255, 210, 90, 255)
#define UI_COLOR_GOOD       UI_COLOR(110, 200, 120, 255)

/** The colours of the widgets (ui_widgets.h), and the room between them. UIInit sets the defaults; change them freely. */
struct ui_theme_t
{
	ui_color_t panel_background;
	ui_color_t title_background;
	ui_color_t button_background;
	ui_color_t field_background;
	ui_color_t text;
	ui_color_t text_weak;   // labels next to values
	ui_color_t border;
	ui_color_t accent;      // checked boxes, values being dragged
	ui_color_t background;  // behind the panels of a tool: nothing is there

	// The room between things, pixels: here, so that every panel has the same.
	f32 panel_padding;      // from the sides of a panel to what is in it
	f32 row_gap;            // between two things in a row
	f32 line_gap;           // between two lines of a panel or a column
};

struct ui_state_t
{
	// Boxes: a fixed pool. Keyed boxes live in the table and are freed when a frame does not declare them; keyless
	// ones are taken for one frame and given back at the next UIBeginFrame.
	ui_box_t *boxes;                            // UI_MAX_BOXES
	ui_box_t *free_boxes;
	ui_box_t *frame_keyless;                    // keyless boxes of this frame (linked by hash_next), freed next frame
	ui_box_t *table[UI_BOX_TABLE_SIZE];
	b32 b_out_of_boxes;                         // logged once per frame

	arena_t frame_memory;                       // texts of this frame, reset at UIBeginFrame
	u64 frame_index;

	ui_box_t *root;                             // the whole window
	ui_box_t *popup_root;                       // the whole window too, laid out and drawn AFTER root: on top of
	                                            // every panel and not clipped by them (UIPopupBegin)
	ui_draw_list_t *draw;
	ui_input_t input;

	// Mouse.
	ui_hit_t *hits;                             // UI_MAX_BOXES, from the last layout
	u32 hit_count;
	ui_hit_t scroll_hits[UI_MAX_SCROLL_BOXES];  // ScrollY boxes of the last layout, in drawing order (the wheel goes
	u32 scroll_hit_count;                       // to the last one under the mouse: the innermost)
	u64 hot_key;                                // clickable box under the mouse (0 = none)
	u64 active_key;                             // box the left button was pressed on, until released (0 = none)
	b32 b_mouse_over_ui;                        // the mouse is over something of the UI
	f32 press_x;                                // mouse when active_key was pressed
	f32 press_y;
	u64 click_key;                              // the last box clicked, and when: clicked again soon, it is a double click
	f64 click_time;
	b32 b_drag_started;                         // active_key moved UI_DRAG_THRESHOLD from the press
	f32 drag_start_value;                       // for widgets that drag a value: what it was at the press

	// Keyboard: one box at a time gets the typed text (a field being typed into). The text being typed lives here,
	// not in the box: there is only one. Widgets decide when to take and leave the focus (ui_widgets.cpp).
	u64 focus_key;                              // 0 = nobody: the keyboard is not the UI's
	char edit_text[UI_EDIT_MAX];
	u32 edit_length;
	u32 edit_caret;                             // where the next character goes: from 0 to edit_length
	b32 b_edit_select_all;                      // all of edit_text is selected: the first character replaces it

	// Colour picker (one: its popup). Hue, saturation and value of color_rgb, the colour it last gave: black has no hue
	// and grey neither, so they cannot be taken back from the colour without losing where the marks were.
	f32 color_hsv[3];
	f32 color_rgb[3];

	// Popup: one open at a time (a dropdown's list). Identified by the key of the box that opened it.
	u64 popup_key;                              // 0 = none open
	u64 popup_declared_frame;                   // UIPopupBegin ran in this frame: one not declared closes
	ui_box_t *popup_box;                        // this frame's popup box (0 if not declared yet)
	ui_rect_t popup_rect;                       // its rect in the last layout: a click outside closes it
	char popup_search[64];                      // what is searched in its list (UIDropdownSearch): empty when it opens
	b32 b_popup_new;                            // it was just opened: its search takes the keyboard
	f32 popup_open_x;                           // where the mouse was when it opened (UIPopupBeginAtMouse)
	f32 popup_open_y;
	f32 popup_anchor_top;                       // the opener's top edge: the popup goes above it if it does not fit below
	b32 b_popup_ate_click;                      // this frame's press closed the popup: it is the UI's, not the world's

	ui_theme_t theme;

	ui_stacks_t stacks;
};

/** Memory from the arena (box pool, hit list, frame memory). False, pushing nothing, if it does not fit. */
global_f b32
UIInit(ui_state_t *ui, arena_t *arena);

/** Start of a UI frame: frees the boxes the last frame did not declare, finds what is under the mouse, makes the root
 * (the whole window) the parent. draw (required) is filled at UIEndFrame. */
global_f void
UIBeginFrame(ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw);

/** Lays out the tree and adds it to the draw list. */
global_f void
UIEndFrame(ui_state_t *ui);

/** True if the mouse is over the UI or the UI is dragging something: the rest of the program (picking, camera) must
 * not take this mouse. Valid from UIBeginFrame on. */
global_f b32
UIWantsMouse(ui_state_t *ui);

/** True if a box has the keyboard focus (someone is typing into the UI): the rest of the program must not take the
 * keys. Valid from UIBeginFrame on. */
global_f b32
UIWantsKeyboard(ui_state_t *ui);

/** Keyboard focus for widgets: the box gets the typed text, starting with `text` all selected. 0 or a keyless box
 * clears it. The focus also goes when its box is not declared in a frame (as the active box does). */
global_f void
UISetFocus(ui_state_t *ui, ui_box_t *box, char *text, u32 length);

/** The focus goes; edit_text stays as it was until the next UISetFocus (a widget reads it the frame it commits). */
global_f void
UIClearFocus(ui_state_t *ui);

/** Popups (a dropdown's list): drawn over everything, under popup_root. One open at a time, identified by the key of
 * the box that opens it. It closes with a click outside it (that click is the UI's: UIWantsMouse, nothing under it
 * gets it), with Esc (while one is open the UI wants the keyboard: Esc is not the app's), with UIPopupClose, or when
 * a frame does not declare it. */
global_f void
UIPopupOpen(ui_state_t *ui, u64 key);

global_f b32
UIPopupIsOpen(ui_state_t *ui, u64 key);

global_f void
UIPopupClose(ui_state_t *ui);

/** If the popup of `key` is open: builds its box under popup_root, below anchor (pixels, the opener's rect), at least
 * as wide as it, children top to bottom; it is the parent until UIPopupEnd. Returns false (and builds nothing) if it
 * is not open: then do not call UIPopupEnd. */
global_f b32
UIPopupBegin(ui_state_t *ui, u64 key, ui_rect_t anchor);

/** The same, where the mouse was when it was opened (the menu of a right click), width pixels wide. */
global_f b32
UIPopupBeginAtMouse(ui_state_t *ui, u64 key, f32 width);

global_f void
UIPopupEnd(ui_state_t *ui);

/** A box, child of the current parent, with the current styles. Same key as last frame = same box. */
global_f ui_box_t*
UIBuildBox(ui_state_t *ui, u32 flags, char *string);

global_f ui_signal_t
UISignalFromBox(ui_state_t *ui, ui_box_t *box);

/** Replaces the text the box shows this frame (copied to the frame memory), keeping its key. For widgets that only
 * know their text after asking for the signal (a value changed by a drag shows the new value the same frame). */
global_f void
UIBoxSetText(ui_state_t *ui, ui_box_t *box, char *text, u32 length);

/** What a DrawImage box shows: a rect of a texture (uv 0..1; texture an asset manager handle, 0 = the atlas), tinted. */
global_f void
UIBoxSetImage(ui_box_t *box, u32 texture, ui_rect_t uv, ui_color_t color);

/** A box at a rect of pixels relative to its parent's top left (floating: it takes no room in the parent's layout), of exactly
 * that size. What a layout decided outside the UI (anchors, UIRectFromAnchors) is built with this. */
global_f ui_box_t*
UIBuildBoxAt(ui_state_t *ui, u32 flags, char *string, ui_rect_t rect);

/* Where a rect is pinned in its parent (as Unreal's anchors): each side at a share of the parent (0..1). min == max on an axis:
 * a point, and the offsets give the size there; min 0, max 1: it stretches with the parent. */
struct ui_anchors_t
{
	f32 min_x;
	f32 min_y;
	f32 max_x;
	f32 max_y;
};

/** The rect of something pinned at `anchors` of `parent`, its sides `offsets` pixels from those points (x0 y0 from the min
 * anchor, x1 y1 from the max one), the offsets times `scale` (the UI's, a whole number). Rounded to whole pixels. */
global_f ui_rect_t
UIRectFromAnchors(ui_rect_t parent, ui_anchors_t anchors, ui_rect_t offsets, f32 scale);

/** The UI's scale for a window this big when it was made for design_width x design_height: as many times as it fits, a whole number, 1 at
 * least. Whole steps keep pixel art sharp (each pixel of it is 1, 2, 3... pixels of the screen, never 1.5). */
global_f u32
UIScaleForWindow(f32 window_width, f32 window_height, f32 design_width, f32 design_height);

/** The key a string gives under a seed (see the top of this file). Exposed for tests. */
global_f u64
UIKeyFromString(u64 seed, char *string);

/** The box of the last frame whose shown text is this one, among the ones that are seen. An open list is looked at first: what is under it
 * does not count if it is there. count (optional): how many there are, the first one is returned. Until the next UIBeginFrame. */
global_f ui_box_t*
UIFindBoxByText(ui_state_t *ui, char *text, b32 b_clickable, u32 *count);

/** The one built with this string ("###tab_3"), whatever it is in. 0 if it is not seen. */
global_f ui_box_t*
UIFindBoxByKey(ui_state_t *ui, char *string);

/** Sizes. */
global_f ui_size_t UIPixels(f32 pixels, f32 strictness);
global_f ui_size_t UITextContent(f32 strictness);
global_f ui_size_t UIParentPct(f32 pct, f32 strictness);
global_f ui_size_t UIChildrenSum(f32 strictness);

/** Style stacks: a box takes the top of each when built. Push / pop in pairs. Overflow / underflow: logged, ignored. */
global_f void UIPushParent(ui_state_t *ui, ui_box_t *box);
global_f void UIPopParent(ui_state_t *ui);
global_f void UIPushChildLayoutAxis(ui_state_t *ui, u32 axis);
global_f void UIPopChildLayoutAxis(ui_state_t *ui);
global_f void UIPushPrefWidth(ui_state_t *ui, ui_size_t size);
global_f void UIPopPrefWidth(ui_state_t *ui);
global_f void UIPushPrefHeight(ui_state_t *ui, ui_size_t size);
global_f void UIPopPrefHeight(ui_state_t *ui);
global_f void UIPushFont(ui_state_t *ui, font_t *font);
global_f void UIPopFont(ui_state_t *ui);
global_f void UIPushTextPadding(ui_state_t *ui, f32 padding);
global_f void UIPopTextPadding(ui_state_t *ui);

/** The labels of the fields (ui_widgets.h) at least this wide: the fields under each other begin in the same place. 0 = each as wide as its text. */
global_f void UIPushLabelWidth(ui_state_t *ui, f32 width);
global_f void UIPopLabelWidth(ui_state_t *ui);
global_f void UIPushBackgroundColor(ui_state_t *ui, ui_color_t color);
global_f void UIPopBackgroundColor(ui_state_t *ui);
global_f void UIPushTextColor(ui_state_t *ui, ui_color_t color);
global_f void UIPopTextColor(ui_state_t *ui);
global_f void UIPushBorderColor(ui_state_t *ui, ui_color_t color);
global_f void UIPopBorderColor(ui_state_t *ui);
