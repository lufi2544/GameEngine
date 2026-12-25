/* date = December 25th 2026 */

/* Which asset uses which: for the editor's tree of references.
 *
 * A file says what it uses with its path between quotes ("../data/textures/crate.asset"), whatever its class is: so nothing here knows of
 * classes. Every text between quotes of every asset of the registry is looked for in it. The names of the levels too ("the_drain"): the game's
 * doors say them so.
 *
 * It is a table that is kept: a file is read the first time, and again only when it changes on disk. What an asset uses is in its own file
 * (AssetReferencesReadFile: at once); who uses it, in all the others: they are gone through a little each frame (AssetReferencesBegin and
 * Step), however many there are.
 *
 * It is what the files on disk say. What the code names (the game's HUD, its cards) is not in any file: an asset that nobody uses here may
 * be used by the code. */

#if WITH_EDITOR

#define ASSET_REFERENCES_MAX        4096 // different ones: the project had 659 when this was made
#define ASSET_REFERENCES_BROKEN_MAX 64

struct asset_reference_t
{
	name_t from;   // the asset whose file says it
	name_t to;     // the asset it uses; of a broken one, the path that is not there
	u32 count;     // times it is in the file
	b32 b_by_name; // a level, by its name: not by its path
};

/* A file that was read, as it was then. */
struct asset_references_file_t
{
	name_t path;
	u64 write_time; // PlatformFileWriteTime; 0 = it has to be read again
};

struct asset_references_t
{
	asset_references_file_t files[ASSETS_MAX];
	u32 file_count;
	u32 next;       // the asset of the registry the pass is at
	b32 b_whole;    // a pass got to the end: who uses what is known whole, but for what changed since
	u32 read_count; // files read since it began, for the tests and the tab

	asset_reference_t references[ASSET_REFERENCES_MAX]; // the ones of a file together, the files in no order
	u32 count;
	asset_reference_t broken[ASSET_REFERENCES_BROKEN_MAX]; // to something of the project that does not exist
	u32 broken_count;
	b32 b_full;                                            // some did not fit (logged)
};

/** Reads this file now, if it is new or has changed. One that cannot be read uses nothing (logged). */
global_f void
AssetReferencesReadFile(asset_references_t *asset_references, asset_registry_t *asset_registry, engine_shared_data_t *shared_data, name_t path);

/** Begins a pass over every asset, to see what has changed. What was known is still there meanwhile. */
global_f void
AssetReferencesBegin(asset_references_t *asset_references, asset_registry_t *asset_registry);

/** Goes on with the pass for these milliseconds (one file at least). True if it is over: then who uses what is known whole. */
global_f b32
AssetReferencesStep(asset_references_t *asset_references, asset_registry_t *asset_registry, engine_shared_data_t *shared_data, f64 milliseconds);

/** The references of this asset to others, in the order of its file. In arena: 0 and none if there is none, or no room (logged). */
global_f asset_reference_t*
AssetReferencesUses(arena_t *arena, asset_references_t *asset_references, name_t asset, u32 *out_count);

/** The references of others to this asset, in no order. */
global_f asset_reference_t*
AssetReferencesUsedBy(arena_t *arena, asset_references_t *asset_references, name_t asset, u32 *out_count);

#endif // WITH_EDITOR
