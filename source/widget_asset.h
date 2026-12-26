/* date = December 20th 2026 */

/* A widget's asset (asset Widget, data/widgets/): a tree of elements, each one pinned in its parent with anchors (ui.h,
 * UIRectFromAnchors), what the widget manager (widget_manager.h) builds on screen and the widget tool edits.
 *
 *     asset Widget
 *     {
 *         width 180                     # what it was made for, in design pixels: the tool's preview
 *         height 260
 *         element { name "frame" type WidgetElement_Image anchors { ... } offsets { ... } texture "../data/textures/card.asset" }
 *         element { name "title" parent "frame" type WidgetElement_Label text "Strike" ... }
 *         timeline { name "open" seconds 0.6 }
 *         track { timeline "open" element "title" what WidgetAnimated_Y key_count 2 keys { { time 0.2 value -20 } { time 0.6 ease WidgetEase_Smooth } } }
 *     }
 *
 * A timeline moves several of its elements at once: each track, one number of one of them, through its keys (WidgetTrackNumberAt).
 *
 * Its blueprint (blueprint "../data/blueprints/menu_blueprint.asset"; none = it has no logic of its own) runs for each widget of it, while it is there
 * (widget_function_library.h).
 *
 * The parent of an element comes before it (it is laid out first). Offsets are design pixels: times the UI's scale on screen. */

#define WIDGET_ELEMENTS_MAX     32
#define WIDGET_NO_PARENT        0xFF
#define WIDGET_FILE_MAX_SIZE    Kilobyte(64)
#define WIDGET_TIMELINES_MAX    8
#define WIDGET_TRACKS_MAX       32  // of all its timelines
#define WIDGET_KEYS_MAX         8   // of a track

MY_ENUM()
enum enum_widget_element_type : u32
{
	WidgetElement_Panel,       // a rectangle of color; it takes the mouse (what is behind does not get it)
	WidgetElement_Image,       // texture (all of it) times color; it takes no mouse
	WidgetElement_Label,       // text in color, text_scale times its size; it takes no mouse
	WidgetElement_Button,      // texture (or a rectangle of color without one) with its text over it: clickable
	WidgetElement_ProgressBar, // value (0..1) of it in color from the left, the rest back_color; it takes no mouse
	WidgetElement_Widget,      // another widget, made and gone with this one: in this rectangle, drawn in this place of the list

	WidgetElement_Num
};

MY_STRUCT()
struct widget_anchors_t
{
	MY_PROPERTY()
	f32 min_x, min_y, max_x, max_y; // 0..1 of the parent: where each side is pinned (ui_anchors_t)
};

MY_STRUCT()
struct widget_offsets_t
{
	MY_PROPERTY()
	f32 x0, y0, x1, y1; // design pixels from the anchors' points
};

MY_STRUCT()
struct widget_element_t
{
	MY_PROPERTY()
	name_t name;         // unique in the widget: the game names it, and its children say it as their parent
	MY_PROPERTY()
	name_t parent;       // the element it is in; none = the widget's area (the screen, or the element a child widget lives in)
	MY_PROPERTY()
	enum_widget_element_type type;
	MY_PROPERTY()
	widget_anchors_t anchors;
	MY_PROPERTY()
	widget_offsets_t offsets;
	MY_PROPERTY()
	color_t color;      // a panel's, an image's tint, a label's text, a button without texture, a bar's fill
	MY_PROPERTY()
	color_t back_color; // a bar's rest
	MY_PROPERTY()
	name_t texture;      // an asset Texture (image, button)
	MY_PROPERTY()
	soft_asset_t widget; // an asset Widget: the one inside (widget). Never one that this one is in
	MY_PROPERTY()
	name_t text;         // label, button
	MY_PROPERTY()
	u32 text_scale;         // times the font's size, times the UI's scale (1 = the font as it is)
	MY_PROPERTY()
	bool b_center_text;
	MY_PROPERTY()
	f32 value;              // a bar's, 0..1
	MY_PROPERTY()
	bool b_visible;         // hidden: neither it nor what is in it is drawn
};

/* What moves of an element, or of the whole widget: an animation (WidgetManagerAnimate) or a track of a timeline. */
MY_ENUM()
enum enum_widget_animated : u32
{
	WidgetAnimated_Opacity, // 0 is not seen, 1 is as it is; with what is in it
	WidgetAnimated_X,       // design pixels from its place, with what is in it
	WidgetAnimated_Y,
	WidgetAnimated_Value,   // of a bar

	WidgetAnimated_Num
};

/* How a key is reached from the one before it. */
MY_ENUM()
enum enum_widget_ease : u32
{
	WidgetEase_Linear, // always as fast
	WidgetEase_Smooth, // slower at both ends
	WidgetEase_Step,   // at once, when its time comes

	WidgetEase_Num
};

MY_STRUCT()
struct widget_timeline_t
{
	MY_PROPERTY()
	name_t name;    // unique in the widget: who plays it says it
	MY_PROPERTY()
	f32 seconds;
	MY_PROPERTY()
	bool b_loop;    // it begins again and again until it is stopped
};

MY_STRUCT()
struct widget_key_t
{
	MY_PROPERTY()
	f32 time;       // seconds from the beginning of the timeline
	MY_PROPERTY()
	f32 value;
	MY_PROPERTY()
	enum_widget_ease ease;
};

MY_STRUCT()
struct widget_track_t
{
	MY_PROPERTY()
	name_t timeline;
	MY_PROPERTY()
	name_t element;       // none = the whole widget, that has no Value
	MY_PROPERTY()
	enum_widget_animated what;
	MY_PROPERTY()
	u32 key_count;        // one at least
	MY_PROPERTY()
	widget_key_t keys[WIDGET_KEYS_MAX]; // each one after the one before it, inside the timeline
};

struct widget_asset_t
{
	f32 width;  // design pixels: the tool's preview
	f32 height;
	soft_asset_t blueprint; // an asset Blueprint
	widget_element_t elements[WIDGET_ELEMENTS_MAX];
	u32 element_count;
	widget_timeline_t timelines[WIDGET_TIMELINES_MAX];
	u32 timeline_count;
	widget_track_t tracks[WIDGET_TRACKS_MAX];
	u32 track_count;
	u8 parent_of[WIDGET_ELEMENTS_MAX]; // each element's parent's index, WIDGET_NO_PARENT for the area (WidgetAssetCheck)
};

/** A new element's values: pinned at the top left, 100 x 30, white, shown. */
global_f widget_element_t
WidgetElementDefault();

/** Its parents found (parent_of) and it checked: names unique and not empty, every parent before its children, types that exist. False
 * with the reason in error (SERIALIZER_ERROR_MAX) and the element that is wrong. */
global_f b32
WidgetAssetCheck(widget_asset_t *asset, char *error, u32 *out_bad_element);

/** Its timelines checked: names unique and not empty, some time to last, tracks of a timeline and an element that exist (after WidgetAssetCheck), no two of the
 * same number, keys in order and inside. False with the reason in error, and which one is wrong: a timeline, or WIDGET_TIMELINES_MAX + a track. */
global_f b32
WidgetAssetCheckTimelines(widget_asset_t *asset, char *error, u32 *out_bad);

/** The timeline of that name, WIDGET_TIMELINES_MAX if there is none. */
global_f u32
WidgetAssetFindTimeline(widget_asset_t *asset, name_t name);

/** What a track says at this second: between two keys as the second one's ease says; before the first or after the last, that one's. The game and the tool. */
global_f f32
WidgetTrackNumberAt(widget_track_t *track, f32 second);

/** The element of that name, WIDGET_ELEMENTS_MAX if there is none. */
global_f u32
WidgetAssetFindElement(widget_asset_t *asset, char *name, u32 length);

/** Its elements in the order of the tree: every parent followed by all that is in it (its children, theirs...), the roots and the
 * children of each one in the order they had. Then what is in an element is one block of the list. Checked again (parent_of). */
global_f void
WidgetAssetSortTree(widget_asset_t *asset);

/** One past the last element in i (WidgetAssetSortTree's order): i .. that is i and all that is in it. */
global_f u32
WidgetAssetSubtreeEnd(widget_asset_t *asset, u32 i);

/** The same values, element by element (only what is saved), and the same size. */
global_f b32
WidgetAssetEqual(widget_asset_t *a, widget_asset_t *b);

/** The block after "asset Widget": { width, height, element {...}..., timeline {...}..., track {...}... }. Unknown keys: a warning. Checked. */
global_f b32
WidgetRead(serializer_reader_t *reader, widget_asset_t *asset);

global_f void
WidgetWriteMembers(serializer_writer_t *writer, widget_asset_t *asset);
