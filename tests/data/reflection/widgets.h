/* Read by the reflection tests: the functions of the engine about a widget, and its events. */

/** It is seen. */
MY_FUNCTION(Event)
global_f u32
OnTestsAppear(engine_shared_data_t *shared_data, widget_t *widget);

MY_FUNCTION(Event)
global_f u32
OnTestsPressed(engine_shared_data_t *shared_data, widget_t *widget, s32 times);

MY_FUNCTION(Title="Show it")
global_f void
TestsWidgetShow(engine_shared_data_t *shared_data, widget_t *widget, bool b_shown);
