/* date = December 26th 2026 */
#pragma once

/* A widget, for its own blueprint (widget_asset_t::blueprint): what happens to it and what can be done with what is in it. "This widget" is the one that
 * the blueprint runs for, so there is nobody to pick; an element is picked by its name, from the ones the widget has.
 *
 * An animation is an asset WidgetAnimation (widget_animation.h) whose blueprint hears OnWidgetAnimation, and runs on the widget it is played on: there,
 * "this widget" is that one. What it leaves (moved, not seen) stays until another one changes it.
 *
 * Another widget can be said by a wire, from whoever made it (WidgetCreate) or from a property that keeps it: then any blueprint can use these boxes.
 *
 * What is set here goes over what the asset says, in the same place as what the game sets by its ids (WidgetManagerSetText): the last one wins. */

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

/* The animation begins, on the widget it was played on. It has what whoever played it said: which element, its seconds. There is no actor. */
MY_FUNCTION(Event, DataAsset=WidgetAnimation, Title="When the animation starts")
global_f u32
OnWidgetAnimation(engine_shared_data_t *shared_data, actor_t *actor, widget_animation_t *animation);

/* Makes a widget and gives it, to the boxes after this one or to a property that keeps it. It is on screen; hidden, not until it
 * is shown. The one with the greatest z order is over the others; with the same, the last one made. It stays when the level changes, until somebody destroys it. */
MY_FUNCTION(Action, Category=Widget, Required=(asset), Title="Create a widget")
global_f widget_handle_t
WidgetCreate(engine_shared_data_t *shared_data, soft_asset_t asset, bool b_hidden, s32 z_order);

/* Plays an animation on a widget, or on one of its elements: it slides in, fades, appears, disappears. Without a wire in widget it is this one. What
 * is left empty is as the animation says; without an element, all of the widget. */
MY_FUNCTION(Category=Widget, Title="Play a widget animation")
global_f void
WidgetAnimationPlay(engine_shared_data_t *shared_data, widget_animation_t *animation, widget_handle_t widget);

// The game calls it too.
MY_GAME_API()
global_f void
WidgetAnimationPlay(engine_shared_data_t *shared_data, widget_animation_t *animation, widget_handle_t widget);

/* A timeline of the widget has got to its end, or to its beginning if it went backwards. With one picked, only that one; with none, any of them. One that goes
 * round and round never ends. */
MY_FUNCTION(Event, Title="When a timeline ends")
global_f u32
OnWidgetTimelineEnd(engine_shared_data_t *shared_data, widget_t *widget, name_t timeline);

/* Plays one of the timelines of the widget, the ones made under its drawing. Backwards, from its end to its beginning: the same one opens and closes. With
 * wait, it goes on when it is over. */
MY_FUNCTION(Latent, Title="Play a timeline")
global_f b32
WidgetTimelinePlay(blueprint_call_t *call, widget_t *widget, name_t timeline, bool b_backwards, bool b_wait);

/* The timeline that is playing stops: everything stays where it is now. */
MY_FUNCTION(Title="Stop the timeline")
global_f void
WidgetTimelineStop(engine_shared_data_t *shared_data, widget_t *widget);

/* The widget itself, for the boxes that ask for one: self. */
MY_FUNCTION(Title="This widget")
global_f widget_handle_t
WidgetSelf(engine_shared_data_t *shared_data, widget_t *widget);

/* The widget that one of its elements has inside (an element of type Widget): to play something on it, or to change what it says. */
MY_FUNCTION(Title="The widget inside", Required=(element))
global_f widget_handle_t
WidgetInside(engine_shared_data_t *shared_data, widget_t *widget, name_t element);

/* What a label or a button says, from now on. Left empty, nothing. */
MY_FUNCTION(Title="Set the text")
global_f void
WidgetElementSetText(engine_shared_data_t *shared_data, widget_t *widget, name_t element, name_t text);

/* A label or a button says a number: coins, points, a counter. */
MY_FUNCTION(Title="Set the number")
global_f void
WidgetElementSetNumber(engine_shared_data_t *shared_data, widget_t *widget, name_t element, s32 number);

/* How full a bar is: 0 is empty, 1 is full, 0.5 is half. */
MY_FUNCTION(Title="Set the value")
global_f void
WidgetElementSetValue(engine_shared_data_t *shared_data, widget_t *widget, name_t element, f32 value);

/* An element, with what is in it, is seen or not. The rest of the widget stays as it is. */
MY_FUNCTION(Title="Show or hide")
global_f void
WidgetElementShow(engine_shared_data_t *shared_data, widget_t *widget, name_t element, bool b_shown);

/* An element, or all of the widget if none is picked, goes from being seen this much to this much: 0 is not at all, 1 is as it is. Fade in, fade out. It
 * goes on when it is there. */
MY_FUNCTION(Latent, Title="Fade the element")
global_f b32
WidgetElementFade(blueprint_call_t *call, widget_t *widget, name_t element, f32 from, f32 to, f32 seconds);

/* An element, or all of the widget if none is picked, moves: slide, enter, leave. In pixels from its place, that is 0, 0: from y 40 to 0, it comes up to
 * where it goes. It goes on when it is there. */
MY_FUNCTION(Latent, Title="Move the element")
global_f b32
WidgetElementMove(blueprint_call_t *call, widget_t *widget, name_t element, f32 from_x, f32 from_y, f32 to_x, f32 to_y, f32 seconds);

/* A bar fills or empties little by little: 0 is empty, 1 is full. It goes on when it is there. */
MY_FUNCTION(Latent, Title="Fill the bar")
global_f b32
WidgetElementFill(blueprint_call_t *call, widget_t *widget, name_t element, f32 from, f32 to, f32 seconds);

/* The whole widget is seen again: its "When the widget appears" begins. If it is on screen already, nothing changes. */
MY_FUNCTION(Title="Show the widget")
global_f void
WidgetShow(widget_t *widget);

/* The whole widget is not seen any more. It is still there, with its blueprint and its properties, until somebody shows it again. */
MY_FUNCTION(Title="Hide the widget")
global_f void
WidgetHide(widget_t *widget);

/* The widget goes, with what is in it and its blueprint: nothing after this box is done, if it is its own. */
MY_FUNCTION(Title="Destroy the widget")
global_f void
WidgetDestroy(engine_shared_data_t *shared_data, widget_t *widget);
