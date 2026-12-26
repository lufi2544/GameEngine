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
