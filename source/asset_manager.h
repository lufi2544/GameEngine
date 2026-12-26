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
 * (AssetManagerUnloadUnused), and its handle is free for another file.
 *
 * It keeps too the assets of the reflected classes the game asks for (a dialog: asset_type_desc_t::meta_type), read and kept by path:
 * AssetManagerGet. A slot per asset, each with memory of its own (REFLECTED_ASSET_SIZE_MAX: its struct, with its arrays inside). The struct it
 * gives is good while the game runs: the slot is not given to another asset until the game stops (AssetManagerClearReflected). If its
 * file changes it is read again in place (AssetManagerUpdate, every REFLECTED_ASSET_RELOAD_SECONDS): the struct stays where it was, its
 * lists may be others, so the game does not keep pointers to their elements between frames. If the new file is wrong, the struct is left
 * empty (zeroed: no lists), logged. */

struct asset_registry_t;
struct actor_manager_t;
struct animations_manager_t;

#define ASSET_MANAGER_MAX_MESHES   256 // handles 1..255: 0 is "none" (nothing is drawn)
#define ASSET_MANAGER_MAX_TEXTURES 256

struct loaded_mesh_t
{
	name_t file; // "../data/meshes/crate.obj", interned: comparing pointers is comparing files
	u32 ref_count;  // who took it (AssetManagerMesh) and has not let it go (AssetManagerRelease): unloaded at 0
	u32 vertex_num;
	u32 face_num;
	u32 uv_coords_num;
	vec3_t min; // the box around it
	vec3_t max;
};

#define REFLECTED_ASSETS_MAX           128
#define REFLECTED_ASSET_SIZE_MAX       Kilobyte(64) // one asset's struct
#define REFLECTED_ASSET_RELOAD_SECONDS 0.5f

/* An asset of a reflected class, read. */
struct reflected_asset_slot_t
{
	name_t path;    // NAME_NONE = free
	u32 asset_type; // its class
	u64 write_time; // of the file when it was read
	b32 b_unreadable; // it could not be read, and it was said: whoever asks gets 0, until its file changes
	void *data;     // its struct: REFLECTED_ASSET_SIZE_MAX of its own, always the same (0: the asset manager was given no memory)
};

struct loaded_texture_t
{
	name_t file;
	u32 ref_count; // as loaded_mesh_t's: components and animations (the drawings of their states)
};

struct asset_manager_t
{
	engine_shared_data_t *shared_data; // memory and the count of imports in flight

	// Indexed by handle. Entry 0 is never used; from *_count on, none has been. Before it, file 0 = unloaded: free.
	loaded_mesh_t meshes[ASSET_MANAGER_MAX_MESHES];
	u32 mesh_count;
	loaded_texture_t textures[ASSET_MANAGER_MAX_TEXTURES];
	u32 texture_count;

	reflected_asset_slot_t reflected[REFLECTED_ASSETS_MAX];
	f32 reflected_reload_seconds;
};

struct engine_shared_data_t;

/** A subsystem (subsystem.h): nothing loaded. The list is in its struct; the meshes are read into the geometry sandbox
 * (engine->shared_data). memory: the reflected assets' slots (REFLECTED_ASSETS_MAX * REFLECTED_ASSET_SIZE_MAX); 0 = none (it loads no
 * reflected asset). False (logged) if it is given memory that is too small. */
global_f b32
AssetManagerInit(asset_manager_t *asset_manager, arena_t *memory, engine_shared_data_t *shared_data);

/** Engine thread, while it owns the mailbox: takes the mesh in this file (.obj), imported the first time; its handle. Whoever
 * takes it lets it go with AssetManagerRelease. 0, with a log, if the file does not exist or has no faces (tried again the next
 * time it is asked for), or if there are no handles left: nothing taken. */
global_f u32
AssetManagerMesh(asset_manager_t *asset_manager, name_t file);

/** Engine thread, while it owns the mailbox: takes the texture in this file (.png), loaded the first time by the render
 * thread; its handle. Let go with AssetManagerRelease. If it cannot be loaded (logged there) the handle has no texture: its
 * sprites are not drawn and its meshes are black. 0, with a log, if there are no handles left. */
global_f u32
AssetManagerTexture(asset_manager_t *asset_manager, name_t file);

/** The handle of this texture if it is loaded, without taking it (0 if it is not): for who shows what another one took (a
 * sprite, the drawing of its animation). */
global_f u32
AssetManagerTextureFind(asset_manager_t *asset_manager, name_t file);

/** Lets go of an asset that was taken: the handle that taking it gave, of its type (enum_asset_type). The release of its row
 * in k_asset_types (assets.cpp) does it. Handle 0: nothing. Let go more times than taken: logged, nothing. */
global_f void
AssetManagerRelease(engine_shared_data_t *shared_data, u32 type, u32 handle);

/** Engine thread, while it owns the mailbox, when a level has been loaded (the level change tells it): every type of asset
 * (k_asset_types) unloads what nobody holds any more. What both levels use is held by the new one: it stays. Returns how many. */
global_f u32
AssetManagerUnloadUnused(engine_shared_data_t *shared_data);

/** The asset soft names, of the Data Asset class asset_type (a dialog), read the first time and kept: its struct. 0 (logged)
 * if soft names nothing, is not an asset of that class (AssetRegistryIsOfType), cannot be read or there is no free slot. */
MY_GAME_API()
global_f void*
AssetManagerGet(asset_manager_t *asset_manager, soft_asset_t soft, u32 asset_type);

/** Every frame: the files of the reflected assets read are looked at every REFLECTED_ASSET_RELOAD_SECONDS; one that changed is read again
 * in its slot. */
global_f void
AssetManagerUpdate(asset_manager_t *asset_manager, f32 dt);

/** Every reflected asset's slot free: the game stopped (its classes may be others next time). */
global_f void
AssetManagerClearReflected(asset_manager_t *asset_manager);

global_f void MeshAssetRelease(engine_shared_data_t *shared_data, u32 handle);
global_f u32 MeshAssetUnloadUnused(engine_shared_data_t *shared_data);
global_f void TextureAssetRelease(engine_shared_data_t *shared_data, u32 handle);
global_f u32 TextureAssetUnloadUnused(engine_shared_data_t *shared_data);
