/* date = December 17th 2026 */

/* Level files (.level, in data/levels/): the starting state of a map, as text (serializer.h).
 *
 *     camera
 *     {
 *         target { x 0 y 0 z 0 }
 *         view_height 14
 *     }
 *     lighting
 *     {
 *         ambient { r 0.2 g 0.2 b 0.3 }   # optional, 1 1 1 without it: everything as it is painted
 *     }
 *     actor
 *     {
 *         transform
 *         {
 *             position { x 0 y -0.1 z 0 }
 *             ...
 *         }
 *         component Mesh
 *         {
 *             file_name "../data/meshes/cube_simple_uv.asset"
 *             texture_name "../data/textures/floor_tiles.asset"
 *         }
 *     }
 *     actor { ... }
 *
 * Loading is two steps, so a broken file never leaves half a level behind:
 *   1. text -> level_desc_t (LevelFileRead): only data, nothing is created. Fails as a whole.
 *   2. level_desc_t -> actors (LevelInstantiate): creates the actors and attaches their components.
 *
 * (scene.h is the renderer's scene: its proxies, what is drawn. A level is the file and its data.) */

#define LEVEL_MAX_COMPONENTS_PER_ACTOR 8

#define LEVEL_FILE_MAX_SIZE Kilobyte(256) // text of the biggest level we write

struct level_component_desc_t
{
	u8 type;                       // enum_component_type
	u8 data[MAX_COMPONENT_SIZE];   // the component struct (e.g. mesh_component_t): defaults + values from the file
};

struct level_actor_desc_t
{
	name_t name;                // optional ("name "crate_01""), none = none
	name_t type;                // optional ("type "../data/actors/crate.asset""): the actor asset it was made from
	transform_t transform;
	level_component_desc_t components[LEVEL_MAX_COMPONENTS_PER_ACTOR];
	u32 component_count;
};

struct level_desc_t
{
	camera_t camera; // isometric defaults + the values in the file, ready to use (CameraUpdate done)
	lighting_t lighting; // light.h: full ambient if the file says nothing
	name_t game_mode; // the GameMode asset it is played with (game_mode.h), its path; none = the default
	level_actor_desc_t *actors; // actor_capacity of them (LevelDescCreate): limits.max_actors of the configuration
	u32 actor_capacity;
	u32 actor_count;
	u32 warning_count; // unknown keys skipped while reading (LevelFileRead): saving this level would lose them
	u32 missing_type_count; // actors whose type could not be read (based_on): they are only what they had different, and saving would lose the rest
};

/** The memory of a level_desc_t with room for that many actors. */
global_f u64
LevelDescMemoryFor(u32 actor_capacity);

/** A level_desc_t with room for that many actors (limits.max_actors: as many as can live), empty, in arena. 0 (logged) if there is no
 * room. Never by value: its actors are an array of their own. */
global_f level_desc_t*
LevelDescCreate(arena_t *arena, u32 actor_capacity);

/** dest becomes a copy of src (its camera, light, mode and actors), in dest's own array. False (logged) if src has more actors than
 * dest has room for: dest is not changed. */
global_f b32
LevelDescCopy(level_desc_t *dest, level_desc_t *src);

struct actor_types_t; // actor_difference.h

/** One actor's block: { name, type, transform, components }, after the word "actor" in a level or "asset Actor" in an
 * actor asset (asset_file.h). Unknown keys are skipped with a warning.
 * With based_on instead of type, it is what that type (read with actor_types) says, plus what the block has different (actor_difference.h);
 * b_missing_type: that type could not be read. actor_types 0: based_on is an unknown key. */
global_f b32
LevelActorRead(serializer_reader_t *reader, level_actor_desc_t *actor, actor_types_t *actor_types = 0, b32 *b_missing_type = 0);

/** What goes inside that block (not the block itself). */
global_f void
LevelActorWriteMembers(serializer_writer_t *writer, level_actor_desc_t *actor);

/** Text -> level data. Unknown keys are skipped with a warning; any error stops it (reader->error says where).
 * name_t members go to the reader's string table. actor_types: LevelActorRead. */
global_f b32
LevelFileRead(serializer_reader_t *reader, level_desc_t *level, actor_types_t *actor_types = 0);

/** Level data -> text, in the same format LevelFileRead reads. With actor_types, an actor with a type is based_on it, and only what it has
 * different is written (whole if its type cannot be read: nothing is lost). Without them every actor is whole: --dump, the cooked game. */
global_f void
LevelFileWrite(serializer_writer_t *writer, level_desc_t *level, actor_types_t *actor_types = 0);

/** Reads the file into scratch memory and parses it. On failure error (SERIALIZER_ERROR_MAX chars) says why. */
global_f b32
LevelFileLoad(arena_t *scratch_arena, char *path, engine_shared_data_t *shared_data, level_desc_t *level, char *error);

/** Writes the level as text to the file: its actors with a type, only what they have different from it. shared_data 0: every actor whole. */
global_f b32
LevelFileSave(arena_t *scratch_arena, char *path, level_desc_t *level, engine_shared_data_t *shared_data);

/** Live actors (transform + components with a level file name), camera, ambient light and game mode -> level data: the inverse of
 * LevelInstantiate, for saving the current state (--dump, save games, the editor). The spawned ones (ActorFlag_Spawned) are
 * left out: they are the game's, made again each time. Returns false if an actor has more components than
 * LEVEL_MAX_COMPONENTS_PER_ACTOR (the level is then incomplete). */
global_f b32
LevelCapture(actor_manager_t *actor_manager, camera_t *camera, lighting_t *lighting, name_t game_mode, level_desc_t *level);

/** One actor -> its level data (what LevelCapture does for each): name, transform, the components that can live in a
 * file, only their saved members. False if it has more than LEVEL_MAX_COMPONENTS_PER_ACTOR of them. */
global_f b32
LevelActorCapture(actor_t *actor, level_actor_desc_t *desc);

/** Makes a live actor what desc says, touching only what differs (the editor's undo / redo): name; transform (with
 * ActorManagerActorSetTransform); components of the same type in the same place stay and get the saved values that changed
 * (with their on_changed); from the first that differs on, the actor's go and desc's are attached. Engine thread,
 * with the mailbox. A handle that names nobody: logged, nothing. */
global_f void
LevelActorApply(actor_manager_t *actor_manager, actor_handle_t handle, level_actor_desc_t *desc);

/** A new actor as an actor asset says ("../data/actors/kira.asset": its components, asset_file.h), at transform: its position
 * and rotation are transform's plus the asset's (the asset's place the actor on the ground, like a crate's 0.45 up), its scale the
 * asset's. Its type is the asset; it is ActorFlag_Spawned: the game's, never saved. Engine thread, with the mailbox (its
 * components may tell the renderer). ACTOR_HANDLE_NONE (logged) if the asset cannot be read or there is no free actor. */
MY_GAME_API()
global_f actor_handle_t
ActorManagerSpawnActor(actor_manager_t *actor_manager, char *asset, transform_t *transform);

/** Level data -> actors in the actor manager, and the level's camera, ambient light and game mode into camera, lighting and game_mode
 * (0: not wanted). Returns false if the actor manager runs out of actors (the actors created until then stay). */
global_f b32
LevelInstantiate(level_desc_t *level, actor_manager_t *actor_manager, camera_t *camera, lighting_t *lighting, name_t *game_mode);

/////////////
/// The level being played or edited: the engine loads and saves it (EngineLoadLevel / EngineSaveLevel).

enum enum_live_level_state
{
	LiveLevel_None,                // nothing loaded
	LiveLevel_Loaded,
	LiveLevel_LoadedWithWarnings,  // loaded, but the file has keys we do not know: saving would lose them
	LiveLevel_LoadedWithoutTypes,  // loaded, but a type of its actors could not be read: saving would lose what comes from it
	LiveLevel_New,                 // made in the editor, no file yet (path 0): it needs one to be saved (EngineSaveLevelAs)
	LiveLevel_Failed,              // error in the file or too many actors: what is on screen is not the file
};

struct live_level_t
{
	char *path;
	u32 state; // enum_live_level_state
};

/** The level file -> actors (into an empty actor manager), camera, ambient light and game mode (the defaults if the file has
 * none, or if it fails; game_mode 0: not wanted). Returns false if it failed: then nothing, or only part of it, was created. */
global_f b32
LiveLevelLoad(live_level_t *live, char *path, arena_t *scratch_arena, engine_shared_data_t *shared_data,
			  actor_manager_t *actor_manager, camera_t *camera, lighting_t *lighting, name_t *game_mode);

/** The second half of LiveLevelLoad: level (already read from path) -> actors, into an empty actor manager, and the
 * camera. False if they do not all fit. */
global_f b32
LiveLevelMake(live_level_t *live, char *path, level_desc_t *level, actor_manager_t *actor_manager, camera_t *camera,
              lighting_t *lighting, name_t *game_mode);

/** Live actors, camera, ambient light and game mode -> the level file, all or nothing (PlatformWriteFile). Refused (false, with a log) unless
 * the level loaded cleanly: saving over a file that failed would wipe it, and over one with warnings would drop the
 * keys we do not know. Those files are fixed by hand. reason (optional): if it fails, why, to show it. */
global_f b32
LiveLevelSave(live_level_t *live, arena_t *scratch_arena, actor_manager_t *actor_manager, camera_t *camera, lighting_t *lighting,
              name_t game_mode, char **reason = 0);
