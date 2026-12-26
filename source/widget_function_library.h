/* date = December 26th 2026 */
#pragma once

/* A widget, for its own blueprint (widget_asset_t::blueprint): what happens to it and what can be done with what is in it. "This widget" is the one that
 * the blueprint runs for, so there is nobody to pick; an element is picked by its name, from the ones the widget has.
 *
 * What is set here goes over what the asset says, in the same place as what the game sets by its ids (WidgetManagerSetText): the last one wins. A
 * blueprint that is not of a widget cannot use them. */

/* The widget is on screen: it was just made, or it was hidden and is shown again. A good place for its animation. */
MY_FUNCTION(Event, Title="When the widget appears")
global_f u32
OnWidgetAppear(engine_shared_data_t *shared_data, widget_t *widget);

/* A button of the widget was pressed and let go. With a button picked, only that one, and the box is called like it; with none, any of them, and
 * "button" says which one it was. */
MY_FUNCTION(Event, Title="When any button is pressed")
global_f u32
OnWidgetButton(engine_shared_data_t *shared_data, widget_t *widget, name_t button);

/* A button of a widget that lives in this one was pressed: a card of the hand. Element: where that widget is, one of this one's; child button: how its
 * button is called there. Empty, any of them. It is heard by all the ones it is in: the hand, and the HUD that has the hand. */
MY_FUNCTION(Event, Title="When a button inside is pressed")
global_f u32
OnWidgetChildButton(engine_shared_data_t *shared_data, widget_t *widget, name_t element, name_t child_button);

/* What a label or a button says, from now on. */
MY_FUNCTION(Title="Set the text")
global_f void
WidgetElementSetText(engine_shared_data_t *shared_data, widget_t *widget, name_t element, name_t text);

/* How full a bar is: 0 is empty, 1 is full, 0.5 is half. */
MY_FUNCTION(Title="Set the value")
global_f void
WidgetElementSetValue(engine_shared_data_t *shared_data, widget_t *widget, name_t element, f32 value);

/* An element, with what is in it, is seen or not. The rest of the widget stays as it is. */
MY_FUNCTION(Title="Show or hide")
global_f void
WidgetElementShow(engine_shared_data_t *shared_data, widget_t *widget, name_t element, bool b_shown);

/* The whole widget is not seen any more. It is still there, with its blueprint and its properties, until somebody shows it again. */
MY_FUNCTION(Title="Hide the widget")
global_f void
WidgetHide(widget_t *widget);

/* The widget goes, with what is in it and its blueprint: nothing after this box is done. */
MY_FUNCTION(Title="Destroy the widget")
global_f void
WidgetDestroy(engine_shared_data_t *shared_data, widget_t *widget);
