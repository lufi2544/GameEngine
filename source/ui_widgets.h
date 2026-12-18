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
#define UI_PANEL_MARGIN         4.0f  // pixels above and below the contents of a panel

/** Text, not clickable. */
global_f ui_signal_t
UILabel(ui_state_t *ui, char *string);

/** A clickable box with the text centred. b_clicked = pressed and released on it. */
global_f ui_signal_t
UIButton(ui_state_t *ui, char *string);

/** A box laying its children out left to right (Row) or top to bottom (Column), as big as they are. Becomes the
 * parent until the End. string "" = no key. */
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
 * contents; with rect.y1 > rect.y0, at most that tall, and the contents scroll (wheel) when they do not fit. Becomes the parent (a column) until UIPanelEnd. The title is also its key. */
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
UIDragNumber(ui_state_t *ui, char *string, f32 *value, f32 per_pixel, f32 snap);

/** "label [text]": shows text (length characters, not 0 terminated). A click types into it (all of it selected
 * first, printable ASCII, backspace); Enter or a click elsewhere gives b_committed and the typed text is UIEditText
 * that frame; Esc leaves it as it was. The widget changes nothing: whoever calls stores the text if it wants it. */
global_f ui_signal_t
UITextField(ui_state_t *ui, char *string, char *text, u32 length);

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
 * text: no two the same in one list. */
global_f b32
UIDropdownBegin(ui_state_t *ui, char *string, char *current, u32 length);

/** One item of the open list (b_current: shown in the accent colour). True the frame it is clicked (closes the list). */
global_f b32
UIDropdownItem(ui_state_t *ui, char *text, b32 b_current);

global_f void
UIDropdownEnd(ui_state_t *ui);
