/* date = December 18th 2026 */
#pragma once

/* One copy of every mesh and texture, whoever uses it. The components ask for the file their asset comes from
 * (AssetSource) and get a handle; the first time it is loaded and sent to the GPU, after that it is the same handle:
 * 100 crates are one mesh and one texture, drawn in 100 places.
 *
 * Engine thread only. It knows what is loaded and under which handle; the GPU memory is the renderer's
 * (renderer_t::meshes / textures, the same index), written by the commands sent from here. The mailbox runs them in
 * order, so a proxy that uses a handle always comes after the command that made it.
 *
 * Destroying an actor leaves its mesh for the others (or for undo). What nobody uses goes when the level changes
 * (AssetManagerUnloadUnused), and its handle is free for another file. */

struct asset_registry_t;
struct actor_manager_t;
struct animations_manager_t;

#define ASSET_MANAGER_MAX_MESHES   256 // handles 1..255: 0 is "none" (nothing is drawn)
#define ASSET_MANAGER_MAX_TEXTURES 256

struct loaded_mesh_t
{
	string_t *file; // "../data/meshes/crate.obj", interned: comparing pointers is comparing files
	u32 vertex_num;
	u32 face_num;
	u32 uv_coords_num;
	vec3_t min; // the box around it
	vec3_t max;
};

struct loaded_texture_t
{
	string_t *file;
};

struct asset_manager_t
{
	engine_shared_data_t *shared_data; // memory and the count of imports in flight

	// Indexed by handle. Entry 0 is never used; from *_count on, none has been. Before it, file 0 = unloaded: free.
	loaded_mesh_t meshes[ASSET_MANAGER_MAX_MESHES];
	u32 mesh_count;
	loaded_texture_t textures[ASSET_MANAGER_MAX_TEXTURES];
	u32 texture_count;
};

struct engine_shared_data_t;

/** A subsystem (subsystem.h): nothing loaded. The list is in its struct; the meshes are read into the geometry sandbox
 * (engine->shared_data). memory: not used. */
global_f b32
AssetManagerInit(asset_manager_t *manager, arena_t *memory, engine_shared_data_t *shared_data);

/** Engine thread, while it owns the mailbox: the handle of the mesh in this file (.obj), imported the first time. 0,
 * with a log, if the file does not exist or has no faces (tried again the next time it is asked for), or if there are
 * no handles left. */
global_f u32
AssetManagerMesh(asset_manager_t *manager, string_t *file);

/** Engine thread, while it owns the mailbox: the handle of the texture in this file (.png), loaded the first time by
 * the render thread. If it cannot be loaded (logged there) the handle has no texture: its sprites are not drawn and
 * its meshes are black. 0, with a log, if there are no handles left. */
global_f u32
AssetManagerTexture(asset_manager_t *manager, string_t *file);

/** Engine thread, while it owns the mailbox: unloads the meshes and textures that no live actor's component names (an
 * Animation uses the textures of all its states). Returns how many. From shared_data: the actors, the registry (a component
 * names an asset, what is loaded is its file) and the animations. */
global_f u32
AssetManagerUnloadUnused(asset_manager_t *manager, engine_shared_data_t *shared_data);
