/* date = December 26th 2026 */
#pragma once

/* A widget animation (asset WidgetAnimation): how something of a widget comes in, goes out or calls attention, the same for any widget. What it does is
 * said by its blueprint, that hears OnWidgetAnimation (widget_function_library.h); the asset, how much. As a camera effect: from C++ it is made with
 * OBJECT_CREATE, its members are changed and it is played with WidgetAnimationPlay. */

#define WIDGET_ANIMATION_INPUTS_MAX 8

MY_STRUCT(DataAsset=WidgetAnimation)
struct widget_animation_t
{
	MY_PROPERTY()
	soft_asset_t blueprint;

	MY_PROPERTY(Input)
	name_t element; // of the widget, with what is in it. None = the whole widget

	MY_PROPERTY(Input)
	f32 seconds;

	MY_PROPERTY()
	object_input_t inputs[WIDGET_ANIMATION_INPUTS_MAX]; // what this one says of the Inputs of its blueprint
};
