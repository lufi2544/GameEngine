/* date = December 20th 2026 */

/* The game's widgets (subsystem WidgetManager, engine thread only): instances of widget assets (widget_asset.h) that the game makes
 * while it runs, owned by a player controller, and that the engine builds on the game's UI every frame (EngineProcessGameUI).
 *
 * A tree: a widget can be made inside an element of another one (a hand and its cards), and each widget ticks its children. The
 * manager only walks the roots, in the order they were made (the later ones on top); every widget ticks its logic always (where it
 * is: following an actor) and, if it is shown, builds its elements and then its children inside the element they live in. A hidden
 * widget hides its children. Destroying a widget destroys its children.
 *
 * Where it is: a root's area is the screen (moved by WidgetManagerSetPosition), or the point of an actor on screen
 * (WidgetManagerFollowActor: a health bar over a head); a child's area is the rect of its parent's element. Its elements are pinned in
 * it with anchors, their offsets in design pixels times the UI's scale (how many times WIDGET_UI_DESIGN_WIDTH x WIDGET_UI_DESIGN_HEIGHT fits in the window, whole).
 *
 * The game names the elements it changes with its own enum (widget_element_name_desc_t, resolved when it is made) and sets their text,
 * image, value, colour or visibility by that id: what it set wins over the asset. Clicks and the mouse over buttons are one event of
 * the event manager (WidgetManagerEvent, payload widget_event_t). A widget asset saved while the game runs is read again (every
 * WIDGET_RELOAD_SECONDS): its widgets keep what the game set, by name. When the game stops, its widgets go. */

#define WIDGET_UI_DESIGN_WIDTH  640.0f // design pixels of the screen: the UI's scale is as many times as both of its sides fit in the window, whole
#define WIDGET_UI_DESIGN_HEIGHT 360.0f
#define WIDGET_RELOAD_SECONDS   0.25f

/* A widget asset in use, shared by its widgets. */
struct widget_asset_slot_t
{
	name_t file;                    // none = free
	widget_asset_t asset;
	u32 ref_count;                     // its widgets (asset manager: AssetManagerRelease of AssetType_Widget)
	u64 write_time;                    // of the file when it was read
	u32 textures[WIDGET_ELEMENTS_MAX]; // its elements' (asset manager handles), held while somebody uses it; 0 = none
};

#define WIDGET_VALUES_MAX WIDGET_ELEMENTS_MAX // of a widget: the game's ids, and the elements its blueprint set. Never more than elements it has

#define WIDGET_MOTIONS_MAX 32 // of a widget, going on at a time

/* A number of an element, or of the whole widget, that is going from one to another. */
struct widget_motion_t
{
	name_t element; // none = the whole widget
	u32 what;       // enum_widget_animated
	f32 from;
	f32 to;
	f32 seconds;
	f32 at;         // seconds since it began
};

/* Where an animation left it, over its place in the asset. All zero: as the asset says. */
struct widget_shift_t
{
	f32 transparency; // 1 - opacity
	f32 x;            // design pixels
	f32 y;
};

/* The timeline of its asset that a widget is playing. */
struct widget_playing_t
{
	name_t timeline;   // none = none
	f32 at;            // seconds since it began, whichever way it goes
	b32 b_backwards;   // from its end to its beginning
	u32 left_tracks;   // a bit for each track of the asset whose number something else moves since (WidgetManagerAnimate): it is not this one's any more
};

/* What was set on one of its elements: one the game named or, if not, one that its blueprint did. */
struct widget_value_t
{
	name_t set_by_name;           // the element's name, of one that the blueprint set and the game did not name; none = it is the game's, or free
	u32 element;                  // its element in the asset, WIDGET_ELEMENTS_MAX = the asset has none of that name
	b32 b_text;
	char text[WIDGET_TEXT_MAX];
	b32 b_letters;
	u32 letters;                  // of its text, shown (WidgetManagerSetTextLetters)
	u32 texture;                  // taken by this widget (WidgetManagerSetImage), 0 = the asset's
	b32 b_value;
	f32 value;
	b32 b_visible_set;
	b32 b_visible;
	b32 b_color;
	color_t color;
	widget_shift_t shift;
};

struct widget_t
{
	b32 b_alive;
	u32 version;                  // of its handle: up when it is destroyed
	u32 asset;                    // its slot in assets
	u32 parent;                   // slot of the widget it is in, 0 = a root
	u32 parent_id;                // the game's id of the parent's element it lives in: which element that is may change if its asset is read again
	name_t inside;                // the element of the parent whose asset says this one (WidgetElement_Widget), instead of the id; none = somebody made it (WidgetManagerSpawn)
	u32 first_child;              // slots, 0 = none: its children, in the order they were made
	u32 next_sibling;
	widget_element_name_desc_t *names; // the game's table (code of the DLL: its widgets go when the game stops)
	u32 name_count;
	widget_value_t values[WIDGET_VALUES_MAX]; // by the game's id; the ones it did not name are for its blueprint
	b32 b_visible;
	s32 z_order;                  // of the ones without a parent: the greatest is over the others; the same, the last one made
	b32 b_appeared;               // it was on screen the last time its blueprint was told
	f32 x;                        // design pixels its area is moved
	f32 y;
	actor_handle_t follow;        // its area is this actor's point on screen (+ follow_offset); NONE = the screen / its parent's
	vec3_t follow_offset;
	u32 hovered;                  // one bit per element: the mouse was over that button last frame
	widget_shift_t shift;         // of the whole of it
	widget_motion_t motions[WIDGET_MOTIONS_MAX];
	u32 motion_count;
	widget_playing_t playing;
};

struct widget_manager_t
{
	widget_asset_slot_t *assets; // max_assets + 1, by handle; 0 = none
	widget_t *widgets;           // max_widgets + 1, by slot; 0 = none
	u32 *roots;                  // max_widgets: slots of the roots, in the order they were made (the later ones on top)
	u32 max_widgets;             // limits.max_widgets of the configuration
	u32 max_assets;              // limits.max_widget_assets
	u32 root_count;
	u32 event;                                         // its event in the event manager (widget_event_t)
	f32 reload_seconds;                                // since the files were last looked at
	engine_shared_data_t *shared_data;
};

/** The memory its arrays take for that many widgets and assets (its sandbox needs at least this: config.h, ConfigSandboxes). */
global_f u64
WidgetManagerMemoryFor(u32 max_widgets, u32 max_assets);

/** A subsystem (subsystem.h): no widgets; its arrays in memory, as many as limits.max_widgets and limits.max_widget_assets of the
 * configuration say (CONFIG); its event made (the EventManager starts before). False (logged) without a configuration or room. */
global_f b32
WidgetManagerInit(widget_manager_t *widget_manager, arena_t *memory, engine_shared_data_t *shared_data);

/** A widget of this asset (its path, "../data/widgets/hand.asset"), with the game's names of its elements (names, count;
 * 0 = it names none). parent NONE: a root, on the screen; else it lives in the element of the parent that the parent's id parent_id
 * names. NONE (logged) if the asset can not be read, the parent or its element are not there, or there is no room. */
MY_GAME_API()
global_f widget_handle_t
WidgetManagerSpawn(widget_manager_t *widget_manager, char *asset, widget_handle_t parent, u32 parent_id,
                   widget_element_name_desc_t *names, u32 count);

/** The widget that an element of this one says it has inside (WidgetElement_Widget), by the element's name. NONE if it has none. */
MY_GAME_API()
global_f widget_handle_t
WidgetManagerInside(widget_manager_t *widget_manager, widget_handle_t widget, char *element);

/** It and its children go. A handle of one that is gone: nothing. */
MY_GAME_API()
global_f void
WidgetManagerDestroy(widget_manager_t *widget_manager, widget_handle_t widget);

MY_GAME_API()
global_f b32
WidgetManagerIsAlive(widget_manager_t *widget_manager, widget_handle_t widget);

/** The widget of a handle, 0 if it is gone; and the other way, NONE if it is none. */
global_f widget_t*
WidgetManagerFindWidget(widget_manager_t *widget_manager, widget_handle_t widget);

global_f widget_handle_t
WidgetManagerHandleOf(widget_manager_t *widget_manager, widget_t *widget);

/** The blueprint of its asset, SOFT_ASSET_NONE if it has none. */
global_f soft_asset_t
WidgetManagerBlueprint(widget_manager_t *widget_manager, widget_t *widget);

/** What is set on the element with this name, whoever does it: the same place that the game's id has, if the game named it. 0 if the asset has no such
 * element. */
global_f widget_value_t*
WidgetManagerElementValue(widget_manager_t *widget_manager, widget_t *widget, name_t element);

/** This number of the element (none = the whole widget, that has no Value) goes from one to another in these seconds, 0 at once, slower at both ends, and
 * stays there. If it was going somewhere already, it goes on from where it is. Over what the game sets while it lasts. False (logged) if there is no such
 * element or no room. */
global_f b32
WidgetManagerAnimate(widget_manager_t *widget_manager, widget_t *widget, name_t element, u32 what, f32 from, f32 to, f32 seconds);

/** This timeline of its asset plays, from its beginning or, backwards, from its end: at once where it begins, then a frame at a time, and it stays where it
 * ends. The one there was stops where it is; the same one the other way goes back from where it is. A number that both a timeline and WidgetManagerAnimate
 * move is of the last one that began. False (logged) if the widget is gone or has no such timeline. */
MY_GAME_API()
global_f b32
WidgetManagerPlayTimeline(widget_manager_t *widget_manager, widget_handle_t widget, char *timeline, b32 b_backwards);

/** The one it plays stops where it is. False if it was playing none. */
MY_GAME_API()
global_f b32
WidgetManagerStopTimeline(widget_manager_t *widget_manager, widget_handle_t widget);

/** If it is playing this one, or any if timeline is 0. */
MY_GAME_API()
global_f b32
WidgetManagerIsPlayingTimeline(widget_manager_t *widget_manager, widget_handle_t widget, char *timeline);

/** The text of a place: up to WIDGET_TEXT_MAX - 1 characters. */
global_f void
WidgetValueSetText(widget_value_t *value, char *text);

/** What the game sets on the element it named id (copied: up to WIDGET_TEXT_MAX - 1 characters). False if the widget is gone or it
 * named no element id. */
MY_GAME_API()
global_f b32
WidgetManagerSetText(widget_manager_t *widget_manager, widget_handle_t widget, u32 id, char *text);

/** Only the first letters of its text are shown, where they are in the whole one: a line that is being said. */
MY_GAME_API()
global_f b32
WidgetManagerSetTextLetters(widget_manager_t *widget_manager, widget_handle_t widget, u32 id, u32 letters);

/** Its image: an asset Texture (its path), taken by this widget; 0 = back to the asset's. */
MY_GAME_API()
global_f b32
WidgetManagerSetImage(widget_manager_t *widget_manager, widget_handle_t widget, u32 id, char *texture);

/** A bar's value, 0..1. */
MY_GAME_API()
global_f b32
WidgetManagerSetValue(widget_manager_t *widget_manager, widget_handle_t widget, u32 id, f32 value);

MY_GAME_API()
global_f b32
WidgetManagerSetColor(widget_manager_t *widget_manager, widget_handle_t widget, u32 id, color_t color);

/** The element and what is in it shown or not. */
MY_GAME_API()
global_f b32
WidgetManagerSetVisible(widget_manager_t *widget_manager, widget_handle_t widget, u32 id, b32 b_visible);

/** The whole widget (and its children) shown or not: hidden, it still ticks. */
MY_GAME_API()
global_f b32
WidgetManagerSetWidgetVisible(widget_manager_t *widget_manager, widget_handle_t widget, b32 b_visible);

/** Which one is over the others: the greatest; with the same (0 when they are made), the last one made. A child goes with its parent. */
MY_GAME_API()
global_f b32
WidgetManagerSetZOrder(widget_manager_t *widget_manager, widget_handle_t widget, s32 z_order);

/** Its area moved this many design pixels (fanning the cards of a hand). */
MY_GAME_API()
global_f b32
WidgetManagerSetPosition(widget_manager_t *widget_manager, widget_handle_t widget, f32 x, f32 y);

/** Its area is the point of this actor on screen (+ offset in the world) from now on; NONE = not any more. While the actor is gone it
 * is not shown. */
MY_GAME_API()
global_f b32
WidgetManagerFollowActor(widget_manager_t *widget_manager, widget_handle_t widget, actor_handle_t actor, vec3_t offset);

/** Its event in the event manager: clicks and the mouse over buttons (payload widget_event_t). */
MY_GAME_API()
global_f u32
WidgetManagerEvent(widget_manager_t *widget_manager);

/** Engine thread, after the game's logic, inside the game's UI frame: every widget ticks, the shown ones are built (each one its
 * children), events go out. top: the pixels of the view they leave free at the top (what is over it there), 0 = none; the files of the assets in use are looked at every WIDGET_RELOAD_SECONDS. */
global_f void
WidgetManagerProcess(widget_manager_t *widget_manager, ui_state_t *ui, camera_t *camera, actor_manager_t *actor_manager, u32 view_width,
                     u32 view_height, f32 top, f32 dt);

/** The widgets that are on screen now and were not (made, or shown again) say it to their blueprints (OnWidgetAppear). One that is hidden, or in one
 * that is, does when it is shown. The blueprint manager calls it each frame. */
global_f void
WidgetManagerSayAppeared(widget_manager_t *widget_manager);

/** Every widget goes (the game stops). */
global_f void
WidgetManagerClear(widget_manager_t *widget_manager);

/* How the elements of an asset are at a second of one of its timelines, without a widget. */
struct widget_moment_t
{
	widget_shift_t whole;
	widget_shift_t shifts[WIDGET_ELEMENTS_MAX];
	b32 b_values[WIDGET_ELEMENTS_MAX]; // its Value is said by the timeline
	f32 values[WIDGET_ELEMENTS_MAX];
};

global_f void
WidgetAssetMomentAt(widget_asset_t *asset, u32 timeline, f32 second, widget_moment_t *out_moment);

/* The assets that a widget seen without a manager has inside, itself or the ones inside it: read by whoever shows it. */
#define WIDGET_INSIDES_MAX       8
#define WIDGET_INSIDES_DEPTH_MAX 4

struct widget_inside_t
{
	name_t file;
	u64 write_time;                    // of the file when it was read
	widget_asset_t asset;              // without elements if it can not be read
	u32 textures[WIDGET_ELEMENTS_MAX]; // its elements' (asset manager handles), 0 = none
};

struct widget_insides_t
{
	widget_inside_t items[WIDGET_INSIDES_MAX];
	u32 count;
};

/** The one of this file, 0 if it was not read. */
global_f widget_inside_t*
WidgetInsidesFind(widget_insides_t *insides, name_t file);

/** An asset built as it is, or as it is at a moment of a timeline (0 = none), without a widget (the widget tool's preview): in area, at scale; its textures by element (0 = none). Keys
 * from key_seed; extra_flags on every box (UIBoxFlag_NoMouse: the mouse is the tool's). The widgets it has inside, from insides (0 = they are not drawn). */
global_f void
WidgetAssetBuild(ui_state_t *ui, widget_asset_t *asset, u32 *textures, ui_rect_t area, f32 scale, u32 key_seed, u32 extra_flags,
                 widget_moment_t *moment, widget_insides_t *insides);

/** Where every element of an asset is in area at scale (no UI: what a box would be). In widget_asset.cpp. */
global_f void
WidgetAssetLayout(widget_asset_t *asset, ui_rect_t area, f32 scale, ui_rect_t *out_rects);

/** asset type Widget (k_asset_types): letting go of an asset a widget held; what nobody holds goes when a level has loaded. */
global_f void
WidgetAssetRelease(engine_shared_data_t *shared_data, u32 handle);

global_f u32
WidgetAssetUnloadUnused(engine_shared_data_t *shared_data);
