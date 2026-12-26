/* date = December 20th 2026 */
#pragma once

/* What the engine and game.dll agree on about widgets (widget_manager.h): only types, game.dll includes it too. */

#define WIDGET_TEXT_MAX         256 // what the game can set as an element's text (WidgetManagerSetText), with its 0
#define WIDGET_IDS_MAX  16         // the elements the game names in one widget: its enum, 0 .. WIDGET_IDS_MAX - 1
#define WIDGET_ID_NONE  0xFFFFFFFF // an element the game did not name

/* A widget in the game's hands: slot and version, as an actor handle. 0 = none; one of a widget that is gone names nobody. */
MY_STRUCT()
struct widget_handle_t
{
	MY_PROPERTY()
	u32 value;
};

#define WIDGET_HANDLE_NONE (widget_handle_t{ 0 })

/* The game names the elements of a widget it uses with its own enum, not with texts: a table of its enum -> the element's name in the
 * asset, resolved once when the widget is made (as the actions' names). */
struct widget_element_name_desc_t
{
	u32 id;     // the game's enum, < WIDGET_IDS_MAX
	char *name; // the element's name in the asset
};

enum enum_widget_event
{
	WidgetEvent_Clicked,    // pressed and released on a button
	WidgetEvent_HoverBegin, // the mouse came over a button
	WidgetEvent_HoverEnd,   // ... and left it (or it stopped being shown)
};

/* The payload of the widget manager's event (WidgetManagerEvent): one event for every widget, the game looks at which one. */
struct widget_event_t
{
	widget_handle_t widget;
	u32 id;   // the game's id of the element, WIDGET_ID_NONE if it did not name it
	u32 type; // enum_widget_event
};
