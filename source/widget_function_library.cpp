/* date = December 26th 2026 */

/** Where what is set on this element goes, 0 (said in its box) if the widget has none with that name. */
internal_f widget_value_t*
WidgetFindElementToSet(engine_shared_data_t *shared_data, widget_t *widget, name_t element)
{
	widget_value_t *value = WidgetManagerElementValue(SUBSYSTEM(shared_data, WidgetManager), widget, element);
	if(!value)
	{
		BlueprintManagerReport(SUBSYSTEM(shared_data, BlueprintManager), LogVerbosity_Warning, "the widget has no element \"%s\"",
		                       NameIsNone(element) ? (char*)"" : NameText(element));
	}
	return value;
}

global_f void
WidgetAnimationPlay(engine_shared_data_t *shared_data, widget_animation_t *animation, widget_handle_t widget)
{
	// On whom: its object says it, so its blueprint is about that widget and ends with it.
	object_manager_t *object_manager = SUBSYSTEM(shared_data, ObjectManager);
	object_t *object = ObjectManagerFind(object_manager, ObjectManagerHandleOf(object_manager, animation));
	b32 b_alive = WidgetManagerIsAlive(SUBSYSTEM(shared_data, WidgetManager), widget);
	if(!object || !b_alive)
	{
		BlueprintManagerReport(SUBSYSTEM(shared_data, BlueprintManager), LogVerbosity_Warning, "there is no %s: nothing is played",
		                       (char*)(b_alive ? "animation (from C++, it is made with OBJECT_CREATE)" : "widget"));
		return;
	}
	object->widget = widget;
	if(OnWidgetAnimation(shared_data, 0, animation) == 0)
	{
		BlueprintManagerReport(SUBSYSTEM(shared_data, BlueprintManager), LogVerbosity_Warning, "%s did not begin (it has no \"When the animation starts\", or that object is still going on)",
		                       NameIsNone(animation->blueprint.path) ? (char*)"an animation without a blueprint" : NameText(animation->blueprint.path));
	}
}

global_f b32
WidgetTimelinePlay(blueprint_call_t *call, widget_t *widget, name_t timeline, bool b_backwards, bool b_wait)
{
	widget_manager_t *widget_manager = SUBSYSTEM(call->shared_data, WidgetManager);
	widget_handle_t handle = WidgetManagerHandleOf(widget_manager, widget);
	char *name = NameIsNone(timeline) ? (char*)"" : NameText(timeline);
	if(call->b_first)
	{
		blueprint_manager_t *blueprint_manager = SUBSYSTEM(call->shared_data, BlueprintManager);
		if(!WidgetManagerPlayTimeline(widget_manager, handle, name, b_backwards))
		{
			BlueprintManagerReport(blueprint_manager, LogVerbosity_Warning, "the widget has no timeline \"%s\"", name);
			return true;
		}

		// One that never ends is not waited for.
		widget_asset_t *asset = &widget_manager->assets[widget->asset].asset;
		if(b_wait && asset->timelines[WidgetAssetFindTimeline(asset, timeline)].b_loop)
		{
			BlueprintManagerReport(blueprint_manager, LogVerbosity_Warning, "\"%s\" goes round and round: it never ends, so it is not waited for", name);
			return true;
		}
	}
	return !b_wait || !WidgetManagerIsPlayingTimeline(widget_manager, handle, name);
}

global_f void
WidgetTimelineStop(engine_shared_data_t *shared_data, widget_t *widget)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	WidgetManagerStopTimeline(widget_manager, WidgetManagerHandleOf(widget_manager, widget));
}

global_f widget_handle_t
WidgetSelf(engine_shared_data_t *shared_data, widget_t *widget)
{
	return WidgetManagerHandleOf(SUBSYSTEM(shared_data, WidgetManager), widget);
}

global_f widget_handle_t
WidgetInside(engine_shared_data_t *shared_data, widget_t *widget, name_t element)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	widget_handle_t inside = WidgetManagerInside(widget_manager, WidgetManagerHandleOf(widget_manager, widget), NameText(element));
	if(inside.value == 0)
	{
		BlueprintManagerReport(SUBSYSTEM(shared_data, BlueprintManager), LogVerbosity_Warning, (char*)"\"%s\" has no widget inside", NameText(element));
	}
	return inside;
}

/** A number of an element begins to go somewhere, or it is said in its box why not. Whether whoever asked for it can go on: it is there, or never will. */
internal_f b32
WidgetAnimateElement(blueprint_call_t *call, widget_t *widget, name_t element, u32 what, f32 from, f32 to, f32 seconds)
{
	if(call->b_first && !WidgetManagerAnimate(SUBSYSTEM(call->shared_data, WidgetManager), widget, element, what, from, to, seconds))
	{
		BlueprintManagerReport(SUBSYSTEM(call->shared_data, BlueprintManager), LogVerbosity_Warning,
		                       (widget->motion_count == WIDGET_MOTIONS_MAX) ? (char*)"\"%s\" is not animated: too many things of this widget are moving already" :
		                                                                              (char*)"\"%s\" is not animated: the widget has no such element",
		                       NameIsNone(element) ? (char*)"(the whole widget)" : NameText(element));
		return true;
	}
	return call->seconds >= seconds;
}

global_f b32
WidgetElementFade(blueprint_call_t *call, widget_t *widget, name_t element, f32 from, f32 to, f32 seconds)
{
	return WidgetAnimateElement(call, widget, element, WidgetAnimated_Opacity, from, to, seconds);
}

global_f b32
WidgetElementMove(blueprint_call_t *call, widget_t *widget, name_t element, f32 from_x, f32 from_y, f32 to_x, f32 to_y, f32 seconds)
{
	b32 b_over = WidgetAnimateElement(call, widget, element, WidgetAnimated_X, from_x, to_x, seconds); // both, also when they are there at once
	return WidgetAnimateElement(call, widget, element, WidgetAnimated_Y, from_y, to_y, seconds) || b_over;
}

global_f b32
WidgetElementFill(blueprint_call_t *call, widget_t *widget, name_t element, f32 from, f32 to, f32 seconds)
{
	return WidgetAnimateElement(call, widget, element, WidgetAnimated_Value, from, to, seconds);
}

global_f void
WidgetElementSetNumber(engine_shared_data_t *shared_data, widget_t *widget, name_t element, s32 number)
{
	widget_value_t *value = WidgetFindElementToSet(shared_data, widget, element);
	if(value)
	{
		char text[16];
		text_format(text, sizeof(text), "%d", number);
		WidgetValueSetText(value, text);
	}
}

global_f void
WidgetElementSetText(engine_shared_data_t *shared_data, widget_t *widget, name_t element, name_t text)
{
	widget_value_t *value = WidgetFindElementToSet(shared_data, widget, element);
	if(value)
	{
		WidgetValueSetText(value, NameIsNone(text) ? (char*)"" : NameText(text));
	}
}

global_f void
WidgetElementSetValue(engine_shared_data_t *shared_data, widget_t *widget, name_t element, f32 value)
{
	widget_value_t *place = WidgetFindElementToSet(shared_data, widget, element);
	if(place)
	{
		place->value = value;
		place->b_value = true;
	}
}

global_f void
WidgetElementShow(engine_shared_data_t *shared_data, widget_t *widget, name_t element, bool b_shown)
{
	widget_value_t *value = WidgetFindElementToSet(shared_data, widget, element);
	if(value)
	{
		value->b_visible = b_shown;
		value->b_visible_set = true;
	}
}

global_f widget_handle_t
WidgetCreate(engine_shared_data_t *shared_data, soft_asset_t asset, bool b_hidden, s32 z_order)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	char *file = NameIsNone(asset.path) ? (char*)"" : NameText(asset.path);
	widget_handle_t widget = WidgetManagerSpawn(widget_manager, file, WIDGET_HANDLE_NONE, 0, 0, 0);
	if(widget.value == 0)
	{
		BlueprintManagerReport(SUBSYSTEM(shared_data, BlueprintManager), LogVerbosity_Error, "the widget %s was not made: it cannot be read, or there are too many", file);
		return widget;
	}
	WidgetManagerSetWidgetVisible(widget_manager, widget, !b_hidden);
	WidgetManagerSetZOrder(widget_manager, widget, z_order);
	return widget;
}

global_f void
WidgetShow(widget_t *widget)
{
	widget->b_visible = true;
}

global_f void
WidgetHide(widget_t *widget)
{
	widget->b_visible = false;
}

global_f void
WidgetDestroy(engine_shared_data_t *shared_data, widget_t *widget)
{
	widget_manager_t *widget_manager = SUBSYSTEM(shared_data, WidgetManager);
	WidgetManagerDestroy(widget_manager, WidgetManagerHandleOf(widget_manager, widget));
}
