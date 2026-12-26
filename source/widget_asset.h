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
 *     }
 *
 * Its blueprint (blueprint "../data/blueprints/menu_blueprint.asset"; none = it has no logic of its own) runs for each widget of it, while it is there
 * (widget_function_library.h).
 *
 * The parent of an element comes before it (it is laid out first). Offsets are design pixels: times the UI's scale on screen. */

#define WIDGET_ELEMENTS_MAX     32
#define WIDGET_NO_PARENT        0xFF
#define WIDGET_FILE_MAX_SIZE    Kilobyte(64)

MY_ENUM()
enum enum_widget_element_type : u32
{
	WidgetElement_Panel,       // a rectangle of color; it takes the mouse (what is behind does not get it)
	WidgetElement_Image,       // texture (all of it) times color; it takes no mouse
	WidgetElement_Label,       // text in color, text_scale times its size; it takes no mouse
	WidgetElement_Button,      // texture (or a rectangle of color without one) with its text over it: clickable
	WidgetElement_ProgressBar, // value (0..1) of it in color from the left, the rest back_color; it takes no mouse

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

struct widget_asset_t
{
	f32 width;  // design pixels: the tool's preview
	f32 height;
	soft_asset_t blueprint; // an asset Blueprint
	widget_element_t elements[WIDGET_ELEMENTS_MAX];
	u32 element_count;
	u8 parent_of[WIDGET_ELEMENTS_MAX]; // each element's parent's index, WIDGET_NO_PARENT for the area (WidgetAssetCheck)
};

/** A new element's values: pinned at the top left, 100 x 30, white, shown. */
global_f widget_element_t
WidgetElementDefault();

/** Its parents found (parent_of) and it checked: names unique and not empty, every parent before its children, types that exist. False
 * with the reason in error (SERIALIZER_ERROR_MAX) and the element that is wrong. */
global_f b32
WidgetAssetCheck(widget_asset_t *asset, char *error, u32 *out_bad_element);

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

/** The block after "asset Widget": { width, height, element {...}... }. Unknown keys: a warning. Checked. */
global_f b32
WidgetRead(serializer_reader_t *reader, widget_asset_t *asset);

global_f void
WidgetWriteMembers(serializer_writer_t *writer, widget_asset_t *asset);
