/* date = January 23rd 2026 4:35 pm */


#include "render_command.h"

#include "scene_proxy.h"
#include "scene.h"
#include "frame_data.h"

// TODO: Add the mesh list to the engie_shared_data.

enum enum_renderer_flags : u32
{
	RendererFlag_None,
	RendererFlag_WireFrame, 
				
	RendererFlag_Num
};


struct mesh_component_t;
struct mesh_importer_data_t;

/* Entity ids: how the renderer knows who each thing it draws belongs to (actors today, ActorEntityId). They are what
 * the ID buffer stores per pixel for picking, so 0 has to mean "nothing here". */
#define ENTITY_ID_NONE 0

/* What the screen shows. F2 cycles them; --view <name> picks the one to start with (render tests, screenshots). */
enum enum_render_view : u32
{
	RenderView_Normal, // the game
	RenderView_Ids,    // the ID buffer: a flat colour per entity (black = nothing), to debug picking / entity ids

	RenderView_Num
};

struct render_view_desc_t
{
	u32 view;   // enum_render_view
	char *name; // in --view
};

/** The view called name ("normal", "ids"). False if there is none. */
global_f b32
RenderViewFindByName(char *name, u32 *out_view);

// Selection outline (editor): drawn around the visible part of frame_data_t::selected_entity_id.
#define RENDERER_SELECTION_OUTLINE_RADIUS 2.0f // pixels
// The outline is not drawn over something that is in front of the selected entity by more than this (pixels of
// world size at the current zoom). Not 0: where an object touches another (feet on the floor) their depths are only
// ~radius * 2 pixels apart, and the outline must still go round there.
#define RENDERER_SELECTION_OUTLINE_DEPTH_TOLERANCE_PIXELS 8.0f
#define RENDERER_SELECTION_OUTLINE_COLOR  DebugColor(255, 140, 0, 255)

/** Callback signature so we know when the scene proxy on the Renderer memory has been created and the mesh is ready to be rendered. */
typedef void (*scene_proxy_set_t)(void*);

struct engine_shared_data_t;
struct mesh_t;

internal_f bool
RendererInitInternal(arena_t *render_arena);

global_f bool
RendererInit()
{
	arena_t* render_arena = EngineRequestMemory(enum_memory_sandbox_renderer);
	return RendererInitInternal(render_arena);
}

global_f void
RendererUpdate(engine_shared_data_t *engine_data);

global_f void
RendererComputeImportedMesh(mesh_importer_data_t *importer_data, mesh_component_t *_mesh_component, transform_t *transform, const char* _texture_name, u32 entity_id, scene_proxy_set_t set_callback);

/** Engine thread, while it owns the mailbox: the mesh's proxy moves to transform. The render thread reads
 * component->scene_proxy itself (it is the one that sets it): the import was queued before, so by then the proxy
 * exists, or never will (out of proxies, already logged) and the command does nothing. */
global_f void
RendererSetMeshTransform(mesh_component_t *component, transform_t *transform);

global_f scene_proxy_t*
RendererCreateSceneProxy();

struct sprite_component_t;

/** Engine thread, while it owns the mailbox (init/update): the renderer creates the sprite's proxy at feet, loads its
 * texture (once per texture: they are cached) and then sets component->proxy. Called again (the component was
 * edited), the same proxy takes the component's texture and height. A texture that does not load draws nothing. */
global_f void
RendererSetSprite(sprite_component_t *component, string_t *texture_file, vec3_t feet, u32 entity_id);

/** Engine thread, while it owns the mailbox: the mesh is not drawn any more; the render thread releases its GPU
 * buffers and texture and frees its proxy slot (component->scene_proxy back to 0). Its actor is being destroyed. */
global_f void
RendererDestroyMesh(mesh_component_t *component);

/** Engine thread, while it owns the mailbox: the sprite is not drawn any more and its proxy slot is free (the cached
 * texture stays: other sprites may use it). Its actor is being destroyed. */
global_f void
RendererDestroySprite(sprite_component_t *component);

/** Engine thread, while it owns the mailbox: the sprite's proxy moves to feet. Same rules as RendererSetMeshTransform
 * (component->proxy is read on the render thread; 0 = never got a proxy, nothing to move). */
global_f void
RendererSetSpriteFeet(sprite_component_t *component, vec3_t feet);

/** Engine thread, while it owns the mailbox: the UI atlas texture (ui_draw.h) is made from these pixels
 * (UI_ATLAS_WIDTH x UI_ATLAS_HEIGHT, RGBA8) on the render thread, replacing the previous one. The pixels are read
 * later: they must stay alive and unchanged (UIAtlasUpload freezes the atlas). No atlas = no UI is drawn. */
global_f void
RendererSetUIAtlas(u32 *pixels);

/** CPU copy of an image: RGBA, 8 bits per channel, rows from top to bottom with no padding between them.
 * The bytes are sRGB encoded, the same values an image file (PNG) stores. */
struct image_t
{
	u32 width;
	u32 height;
	u8 *pixels; // width * height * 4 bytes
};

/** Receives the captured image. Runs on the RENDER thread, and image->pixels is only valid during the call:
 * copy or save the pixels inside it. */
typedef void (*screenshot_callback_t)(image_t *image, void *user_data);

/** Engine thread: asks the render thread to capture the scene image (window size, before post processing)
 * at the end of the frame being built now.
 * user_data has to stay alive until the callback runs (at most one frame later). */
global_f void
RendererRequestScreenshot(screenshot_callback_t callback, void *user_data);

global_f arena_t* 
RendererGetMemory();

/** Any thread: the latest answer to EngineRequestPick. entity_id = what was drawn at the requested pixel
 * (ENTITY_ID_NONE if nothing, or if the pixel was outside the window), frame_number = the frame_data_t::frame_number
 * of the request it answers. False if no request has been answered yet. Requests the GPU had not finished before
 * newer ones were answered are dropped: frame_number only goes up. */
global_f b32
RendererGetPickResult(u32 *entity_id, u32 *frame_number);
