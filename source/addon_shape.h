/* date = December 18th 2026 */
#pragma once

/* What is painted on the level with the editor's brush, as data: an addon shape is a list of strokes, saved as an asset
 * (asset_file.h, "asset AddonShape", in data/addons/). It says where there is something, not what: the effect (water,
 * blood...) is of the component that uses the shape (addon_component_t, addon.h).
 *
 * The strokes are in the axes of the actor they are painted on, in world units: they move and turn with it, and scaling
 * the actor does not stretch them. Only x and z: they are painted from above.
 *
 * Strokes are what is saved and what is undone (the last one goes: AddonShapeSetStrokeCount). To draw them and to ask
 * "how much is there here", they are turned into a mask: a square picture of one byte per point. */

struct string_table_t;

#define ADDON_SHAPES_MAX        32   // in use at once. Handles 1..32: 0 is "none". Also in data/addons.hlsli
#define ADDON_SHAPE_MAX_STROKES 512
#define ADDON_SHAPE_MAX_POINTS  4096 // of all its strokes
#define ADDON_MASK_SIZE         512
#define ADDON_MASK_BYTES        (ADDON_MASK_SIZE * ADDON_MASK_SIZE)
#define ADDON_UPLOADS_MAX       16   // masks on their way to the GPU at once

#define ADDON_BRUSH_RADIUS_MIN  0.05f
#define ADDON_BRUSH_RADIUS_MAX  20.0f
#define ADDON_POINT_STEP        1000.0f // points are kept in thousandths: short numbers in the file

/** How a stroke paints. */
MY_STRUCT()
struct addon_brush_t
{
	MY_PROPERTY()
	f32 radius;

	MY_PROPERTY()
	f32 hardness; // 0..1: how much of the radius is painted whole, from there it fades to the edge

	MY_PROPERTY()
	f32 strength; // 0..1: how much it leaves (erasing: how much it takes)

	MY_PROPERTY()
	bool b_erase;
};

MY_STRUCT()
struct addon_point_t
{
	MY_PROPERTY()
	f32 x;

	MY_PROPERTY()
	f32 z;
};

struct addon_stroke_t
{
	addon_brush_t brush;
	u32 first_point; // in addon_shape_t::points, one stroke after the other
	u32 point_count;
};

struct addon_shape_t
{
	name_t file; // "../data/addons/floor_water.asset", interned; none = a free entry
	addon_stroke_t strokes[ADDON_SHAPE_MAX_STROKES];
	u32 stroke_count;
	addon_point_t points[ADDON_SHAPE_MAX_POINTS];

	f32 half_size; // the mask covers from -half_size to half_size, in x and in z. As small as its strokes allow
	u8 *mask;      // ADDON_MASK_BYTES: a row per z, 255 = all of it
	b32 b_upload;  // the mask is not the GPU's yet (AddonShapesUpload)
	b32 b_changed; // not saved
	b32 b_edited;  // painted since the level was opened: it stays, the editor's undo needs its strokes
	u32 ref_count; // components that took it (AddonShapesGet) and hold it: unloaded at 0 when a level has been loaded
};

struct addon_upload_t
{
	u8 *pixels;
	volatile s32 b_in_flight; // 1 from the command until the render thread has read it
};

/* Every shape in use, one copy of each. Engine thread only. */
struct addon_shapes_t
{
	addon_shape_t *shapes; // ADDON_SHAPES_MAX + 1, indexed by handle. Entry 0 is never used
	addon_upload_t uploads[ADDON_UPLOADS_MAX];
	arena_t *scratch;      // only while a file is read or written
	string_table_t *string_table;
	engine_shared_data_t *shared_data; // from its init: what reading its files needs (the string table)
};

struct engine_shared_data_t;

/** A subsystem (subsystem.h). memory: what it all takes, at once; its file names go in the engine's string table. False
 * (logged) if there is not enough. */
global_f b32
AddonShapesInit(addon_shapes_t *addon_shapes, arena_t *memory, engine_shared_data_t *shared_data);

/** Takes the shape in this asset file, read the first time: its handle. Let go with AssetManagerRelease (AssetType_AddonShape).
 * 0, with a log, if it cannot be read (tried again the next time) or there is no room for more: nothing taken. */
global_f u32
AddonShapesGet(addon_shapes_t *addon_shapes, name_t file);

/** The handle of this shape if it is loaded, without taking it (0 if it is not): for who works on what a component holds (the
 * editor's brush). */
global_f u32
AddonShapesFind(addon_shapes_t *addon_shapes, name_t file);

/** 0 if there is none. */
global_f addon_shape_t*
AddonShapesShapeOf(addon_shapes_t *addon_shapes, u32 handle);

/** A new asset file in the folder, called like name (AssetFileNewPath: never over another one), with the strokes of
 * copy_from (0 = empty). Returns its path, NAME_NONE (logged) if it could not be written: then reason (optional) says why. */
global_f name_t
AddonShapesNew(addon_shapes_t *addon_shapes, char *folder, char *name, addon_shape_t *copy_from, char **reason = 0);

/** Writes the shapes that changed. False (logged) if one could not be written: it is still changed. */
global_f b32
AddonShapesSave(addon_shapes_t *addon_shapes);

/** What was painted and not saved is lost: the next one that asks for those shapes gets them from their files. */
global_f void
AddonShapesForgetChanges(addon_shapes_t *addon_shapes);

/** Lets go of the shapes nobody uses (used: one per handle, ADDON_SHAPES_MAX + 1), but not of the painted ones. Returns how many. */
global_f u32
AddonShapesUnload(addon_shapes_t *addon_shapes, b32 *used);

// Its row of k_asset_types (assets.cpp): let go of a handle that AddonShapesGet gave; unload what nobody holds.
global_f void AddonShapeAssetRelease(engine_shared_data_t *shared_data, u32 handle);
global_f u32 AddonShapeAssetUnloadUnused(engine_shared_data_t *shared_data);

/** Engine thread, while it owns the mailbox, once per frame: sends the masks that changed to the GPU. The ones there is
 * no room for go in the next frames. */
global_f void
AddonShapesUpload(addon_shapes_t *addon_shapes);

/////////////////////////////
/// ONE SHAPE

/** A new stroke, at this point. False if the shape is full. The strokes taken back with AddonShapeSetStrokeCount are gone. */
global_f b32
AddonShapeStrokeBegin(addon_shape_t *shape, addon_brush_t *brush, addon_point_t point);

/** The last stroke goes on to this point. One too near the last one is left out. False if the shape is full. */
global_f b32
AddonShapeStrokePoint(addon_shape_t *shape, addon_point_t point);

/** Takes back the last strokes, or brings back the ones just taken. */
global_f void
AddonShapeSetStrokeCount(addon_shape_t *shape, u32 count);

/** How much there is at this point, 0..1. */
global_f f32
AddonShapeSample(addon_shape_t *shape, f32 x, f32 z);

/** What cannot be, to the nearest that can. */
global_f void
AddonBrushClamp(addon_brush_t *brush);

/** The block of the asset. shape 0: only checked. */
global_f b32
AddonShapeRead(serializer_reader_t *reader, addon_shape_t *shape);

global_f void
AddonShapeWriteMembers(serializer_writer_t *writer, addon_shape_t *shape);
