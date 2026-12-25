/* date = December 17th 2026 */

/* Basic widgets, made only of the UI core (ui.h): what the editor's panels are built from. Colours from ui->theme,
 * font from the font stack (push the mono font around numbers, like RAD). Strings follow the core's key rules
 * ("Save##toolbar", "x###position_x").
 *
 *     UIPanelBegin(ui, "Inspector", ui_rect_t{ 10, 10, 270, 10 });   // y1 == y0: as tall as its contents
 *         if(UIButton(ui, "Save").b_clicked) ...
 *         UICheckbox(ui, "Show grid", &b_grid);
 *         UIDragNumber(ui, "x###position_x", &position.x, 0.01f, 0.5f);
 *     UIPanelEnd(ui);
 */

#define UI_DRAG_NUMBER_WIDTH    90.0f // pixels of the value box of UIDragNumber
#define UI_DRAG_NUMBER_DECIMALS 3     // shown (the value keeps all its precision)
#define UI_TEXT_FIELD_WIDTH     200.0f // pixels of the text box of UITextField
#define UI_COLOR_BUTTON_WIDTH   48.0f // UIColorButton: the sample, and the square and the hue bar of its popup
#define UI_COLOR_BUTTON_HEIGHT  16.0f
#define UI_COLOR_SQUARE_WIDTH   192.0f
#define UI_COLOR_SQUARE_HEIGHT  144.0f
#define UI_COLOR_HUE_WIDTH      18.0f
#define UI_COLOR_CELL           6.0f  // pixels of each step of the square
#define UI_PANEL_MARGIN         4.0f  // pixels above and below the contents of a panel
#define UI_IMAGE_DISABLED_COLOR UI_COLOR(140, 140, 140, 160) // a disabled image button: greyed and see through

/** Text, not clickable. */
global_f ui_signal_t
UILabel(ui_state_t *ui, char *string);

/** A clickable box with the text centred. b_clicked = pressed and released on it. */
global_f ui_signal_t
UIButton(ui_state_t *ui, char *string);

/** An image of width x height pixels: uv (0..1) of a texture (an asset manager handle, 0 = the atlas), tinted by color. It takes no
 * mouse. */
global_f ui_box_t*
UIImage(ui_state_t *ui, char *string, u32 texture, ui_rect_t uv, ui_color_t color, f32 width, f32 height);

/** An image that is a button: a light veil over it while the mouse is over it, a dark one while pressed. Disabled: greyed, it still
 * takes the mouse (what is behind does not get the click) but it never says clicked. string needs a key ("###card_2"). */
global_f ui_signal_t
UIImageButton(ui_state_t *ui, char *string, u32 texture, ui_rect_t uv, f32 width, f32 height, b32 b_disabled);

/** A bar of width x height pixels filled from the left: fraction (0..1) of it fill_color, the rest back_color. It takes no mouse
 * (it may float over the world: a character's health). */
global_f ui_box_t*
UIProgressBar(ui_state_t *ui, char *string, f32 fraction, f32 width, f32 height, ui_color_t fill_color, ui_color_t back_color);

/** The label of a field: its text, as wide as the column of labels (UIPushLabelWidth) or more. */
global_f ui_box_t*
UIFieldLabel(ui_state_t *ui, char *string);

/** A box laying its children out left to right (Row) or top to bottom (Column), as big as they are, with the theme's gap between them (none
 * next to a UISpacer: it says how much). Becomes the parent until the End. string "" = no key. */
global_f ui_box_t*
UIRowBegin(ui_state_t *ui, char *string);

global_f void
UIRowEnd(ui_state_t *ui);

global_f ui_box_t*
UIColumnBegin(ui_state_t *ui, char *string);

global_f void
UIColumnEnd(ui_state_t *ui);

/** Empty room along the parent's layout axis. */
global_f void
UISpacer(ui_state_t *ui, f32 pixels);

/** A thin line across the parent (horizontal in a column, vertical in a row). */
global_f void
UISeparator(ui_state_t *ui);

/** A floating panel at rect (pixels) with a title bar, background, border, its contents clipped to it. As tall as its
 * contents (the theme's padding at their sides: side_padding of the box it returns); with rect.y1 > rect.y0, at most that tall, and the contents scroll (wheel) when they do not fit. Becomes the parent (a column) until UIPanelEnd. The title is also its key. */
global_f ui_box_t*
UIPanelBegin(ui_state_t *ui, char *title, ui_rect_t rect);

global_f void
UIPanelEnd(ui_state_t *ui);

/** A square and a text; a click on either toggles *value. */
global_f ui_signal_t
UICheckbox(ui_state_t *ui, char *string, b32 *value);

/** "label [value]": dragging the value left / right changes *value by per_pixel for every pixel, from what it was
 * when pressed; with Ctrl it lands on multiples of snap (0 = no snap). The label is the display part of string.
 * A click without dragging (less than UI_DRAG_THRESHOLD) types into it instead: the value all selected, digits,
 * '.', '-', '+', 'e', backspace; Enter or a click elsewhere accepts it (if it is a number, else the value stays), Esc
 * leaves it as it was. The returned signal is the value box's: b_dragging while it changes, b_released when the drag
 * ends, b_committed when a typed value was accepted. */
global_f ui_signal_t
UIDragNumber(ui_state_t *ui, char *string, f32 *value, f32 per_pixel, f32 snap, f32 width = UI_DRAG_NUMBER_WIDTH);

/** "label [text]": shows text (length characters, not 0 terminated). A click types into it (all of it selected
 * first, printable ASCII, backspace); Enter or a click elsewhere gives b_committed and the typed text is UIEditText
 * that frame; Esc leaves it as it was. The widget changes nothing: whoever calls stores the text if it wants it. */
global_f ui_signal_t
UITextField(ui_state_t *ui, char *string, char *text, u32 length);

/** A text as long as it takes, in lines cut between words, width pixels: its label above and the text in as many lines as it needs, more while it
 * is typed. A click puts the caret where it is, to fix a word without writing it all again. The rest, like UITextField. */
global_f ui_signal_t
UITextArea(ui_state_t *ui, char *string, char *text, u32 length, f32 width);

/** A field to search with, width pixels: text (0 terminated, capacity with it) changes WHILE it is typed, unlike UITextField's. Empty, it
 * shows the display part of string. Esc or its x empty it. True if the text changed this frame. */
global_f b32
UISearchField(ui_state_t *ui, char *string, char *text, u32 capacity, f32 width);

/** The text a widget just committed (valid the frame its signal says b_committed). Not 0 terminated. */
global_f char*
UIEditText(ui_state_t *ui, u32 *length);

/** value with at most decimals decimals and no trailing zeros ("1.5", "-0.25", "3"); huge or special values as
 * TextWriteF32 writes them. Returns the characters written, 0 if it does not fit (nothing written then). */
global_f u32
UIFormatF32(char *dest, u32 capacity, f32 value, u32 decimals);

/** A dropdown: "label [current]", a click opens a list under it (a popup: over everything) and a click on an item
 * picks it and closes the list; a click outside or Esc closes it without picking.
 *     if(UIDropdownBegin(ui, "texture###tex", current, length))
 *     {
 *         if(UIDropdownItem(ui, "crate.png", b_is_current)) ...
 *         UIDropdownEnd(ui);
 *     }
 * Returns true while the list is open (then build the items and call UIDropdownEnd). Items are keyed by their
 * text: no two the same in one list. width: pixels of the box, without its label. */
global_f b32
UIDropdownBegin(ui_state_t *ui, char *string, char *current, u32 length, f32 width = UI_TEXT_FIELD_WIDTH, f32 list_width = 0.0f);

/** The first thing in the list of a dropdown: a field that has the keyboard since it opens. What is typed so far (empty when it opens); whoever
 * makes the items leaves out the ones that do not match. */
global_f char*
UIDropdownSearch(ui_state_t *ui);

/** One item of the open list (b_current: shown in the accent colour). True the frame it is clicked (closes the list). */
global_f b32
UIDropdownItem(ui_state_t *ui, char *text, b32 b_current);

global_f void
UIDropdownEnd(ui_state_t *ui);

/** rgb <-> hue, saturation and value, all 0..1 (hue 0 = red, 1/3 = green, 2/3 = blue; 1 is red again). */
global_f void
UIColorToHSV(f32 *rgb, f32 *hsv);

global_f void
UIColorFromHSV(f32 *hsv, f32 *rgb);

/** A sample of the colour (3 f32, 0..1, as it is seen: sRGB). A click opens a picker under it (a popup): a square with
 * how pure (to the right) and how bright (up) it is, and a bar with the hue; press or drag in them. Returns true if the
 * colour changed this frame. string: its key ("###color"). */
global_f b32
UIColorButton(ui_state_t *ui, char *string, f32 *rgb);
