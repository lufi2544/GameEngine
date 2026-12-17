/* date = December 17th 2026 */

/* Scene files (.scene, in data/scenes/): the starting state of a map, as text (serializer.h).
 *
 *     camera
 *     {
 *         target { x 0 y 0 z 0 }
 *         view_height 14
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
 *             file_name "../data/cube_simple_uv.obj"
 *             texture_name "../data/floor_tiles.png"
 *         }
 *     }
 *     actor { ... }
 *
 * Loading is two steps, so a broken file never leaves half a scene behind:
 *   1. text -> scene_desc_t (SceneFileRead): only data, nothing is created. Fails as a whole.
 *   2. scene_desc_t -> actors (SceneInstantiate): creates the actors and attaches their components.
 *
 * (scene.h is the renderer's scene of proxies, a different thing.) */

#define SCENE_MAX_ACTORS               MAX_ACTORS
#define SCENE_MAX_COMPONENTS_PER_ACTOR 4

struct scene_component_desc_t
{
	u8 type;                       // enum_game_components
	u8 data[MAX_COMPONENT_SIZE];   // the component struct (e.g. mesh_component_t): defaults + values from the file
};

struct scene_actor_desc_t
{
	transform_t transform;
	scene_component_desc_t components[SCENE_MAX_COMPONENTS_PER_ACTOR];
	u32 component_count;
};

struct scene_desc_t
{
	camera_t camera; // isometric defaults + the values in the file, ready to use (CameraUpdate done)
	scene_actor_desc_t actors[SCENE_MAX_ACTORS];
	u32 actor_count;
	u32 warning_count; // unknown keys skipped while reading (SceneFileRead): saving this scene would lose them
};

/** Text -> scene data. Unknown keys are skipped with a warning; any error stops it (reader->error says where).
 * string_t* members go to the reader's string table. */
global_f b32
SceneFileRead(serializer_reader_t *reader, scene_desc_t *scene);

/** Scene data -> text, in the same format SceneFileRead reads. */
global_f void
SceneFileWrite(serializer_writer_t *writer, scene_desc_t *scene);

/** Reads the file into scratch memory and parses it. On failure error (SERIALIZER_ERROR_MAX chars) says why. */
global_f b32
SceneFileLoad(arena_t *scratch_arena, char *path, string_table_t *strings, scene_desc_t *scene, char *error);

/** Writes the scene as text to the file. */
global_f b32
SceneFileSave(arena_t *scratch_arena, char *path, scene_desc_t *scene);

/** Live actors (transform + components with a scene file name) and camera -> scene data: the inverse of
 * SceneInstantiate, for saving the current state (--dump, save games, the editor). Returns false if an actor has more
 * components than SCENE_MAX_COMPONENTS_PER_ACTOR (the scene is then incomplete). */
global_f b32
SceneCapture(actor_manager_t *manager, camera_t *camera, scene_desc_t *scene);

/** Scene data -> actors in the actor manager, and the scene camera into camera. Returns false if the actor manager
 * runs out of actors (the actors created until then stay). */
global_f b32
SceneInstantiate(scene_desc_t *scene, actor_manager_t *manager, camera_t *camera);

/////////////
/// The scene being played or edited: the engine loads and saves it (EngineLoadScene / EngineSaveScene).

enum enum_live_scene_state
{
	LiveScene_None,                // nothing loaded
	LiveScene_Loaded,
	LiveScene_LoadedWithWarnings,  // loaded, but the file has keys we do not know: saving would lose them
	LiveScene_Failed,              // error in the file or too many actors: what is on screen is not the file
};

struct live_scene_t
{
	char *path;
	u32 state; // enum_live_scene_state
};

/** The scene file -> actors (into an empty actor manager) and camera (isometric default if the file has none, or if
 * it fails). Returns false if it failed: then nothing, or only part of it, was created. */
global_f b32
LiveSceneLoad(live_scene_t *live, char *path, arena_t *scratch_arena, string_table_t *strings,
			  actor_manager_t *actors, camera_t *camera);

/** Live actors and camera -> the scene file, all or nothing (PlatformWriteFile). Refused (false, with a log) unless
 * the scene loaded cleanly: saving over a file that failed would wipe it, and over one with warnings would drop the
 * keys we do not know. Those files are fixed by hand. */
global_f b32
LiveSceneSave(live_scene_t *live, arena_t *scratch_arena, actor_manager_t *actors, camera_t *camera);
