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

/* What the GPU takes, for the telemetry: TRACE_GPU(Meshes) measures what is sent to it from there to the end of the scope.
 * Render thread only. TRACE (trace.h) in the same place measures the CPU: how long it takes to SEND that work. */
global_f void
RendererGPUScopeBegin(u32 name, char *text);

global_f void
RendererGPUScopeEnd();

struct renderer_gpu_scope_t
{
	b32 b_open;

	renderer_gpu_scope_t(u32 name, char *text)
	{
		b_open = (g_trace.recording != 0);
		if(b_open)
		{
			RendererGPUScopeBegin(name, text);
		}
	}

	~renderer_gpu_scope_t()
	{
		if(b_open)
		{
			RendererGPUScopeEnd();
		}
	}
};

#define TRACE_GPU(Name) renderer_gpu_scope_t TRACE_JOIN(trace_gpu_scope_, __LINE__)(TRACE_NAME(#Name))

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

/** For the asset manager (engine thread, while it owns the mailbox): the GPU mesh of this handle is made from the
 * imported data, whose arrays have to stay alive until *pending is decremented (by the render thread, when done). */
global_f void
RendererCreateMesh(u32 mesh, mesh_importer_data_t *data, volatile s32 *pending);

/** For the asset manager (engine thread, while it owns the mailbox): the render thread loads this .png as the texture
 * of this handle. */
global_f void
RendererCreateTexture(u32 texture, name_t file);

/** For the asset manager (engine thread, while it owns the mailbox): the GPU memory of this handle is let go. Nothing
 * that is drawn may still use it. */
global_f void
RendererUnloadMesh(u32 mesh);

global_f void
RendererUnloadTexture(u32 texture);

/** Engine thread, while it owns the mailbox: the component is drawn with this mesh and texture (handles of the asset
 * manager) at transform, giving off `emissive` light by itself and as wet as `wetness` says. The first time its proxy is made (component->scene_proxy, set by the render thread; it stays
 * 0 if there are no proxies left); after that the same proxy changes. */
global_f void
RendererSetMesh(mesh_component_t *component, u32 mesh, u32 texture, f32 emissive, f32 wetness, transform_t *transform, u32 entity_id);

/** Engine thread, while it owns the mailbox: the mesh's proxy moves to transform. The render thread reads
 * component->scene_proxy itself (it is the one that sets it): RendererSetMesh was queued before, so by then the proxy
 * exists, or never will (out of proxies, already logged) and the command does nothing. */
global_f void
RendererSetMeshTransform(mesh_component_t *component, transform_t *transform);

global_f scene_proxy_t*
RendererCreateSceneProxy();

struct sprite_component_t;

/** Engine thread, while it owns the mailbox (init/update): the renderer creates the sprite's proxy at feet with this
 * texture (a handle of the asset manager) and then sets component->proxy. cell: the piece of the texture to draw (width 0
 * = all of it). b_mirrored: its left is drawn on its right. Called again (the component was edited, or its animation goes on), the same proxy takes the new values and
 * the component's height. A texture that did not load draws nothing. */
global_f void
RendererSetSprite(sprite_component_t *component, u32 texture, animation_cell_t cell, b32 b_mirrored, vec3_t feet, u32 entity_id);

/** Engine thread, while it owns the mailbox: the mesh is not drawn any more and its proxy slot is free
 * (component->scene_proxy back to 0). The GPU mesh and texture stay: others may use them. */
global_f void
RendererDestroyMesh(mesh_component_t *component);

/** Engine thread, while it owns the mailbox: the sprite is not drawn any more and its proxy slot is free. The
 * texture stays: others may use it. */
global_f void
RendererDestroySprite(sprite_component_t *component);

/** Engine thread, while it owns the mailbox: the sprite's proxy moves to feet. Same rules as RendererSetMeshTransform
 * (component->proxy is read on the render thread; 0 = never got a proxy, nothing to move). */
global_f void
RendererSetSpriteFeet(sprite_component_t *component, vec3_t feet);

struct light_component_t;

/** Engine thread, while it owns the mailbox: the component's light lights the scene from position. The first time its
 * proxy is made (component->proxy, set by the render thread; with MAX_LIGHTS already there, logged and it lights
 * nothing); after that the same proxy changes. */
global_f void
RendererSetLight(light_component_t *component, vec3_t position, u32 entity_id);

/** Engine thread, while it owns the mailbox: the light moves. Same rules as RendererSetMeshTransform. */
global_f void
RendererSetLightPosition(light_component_t *component, vec3_t position);

/** Engine thread, while it owns the mailbox: the light goes off and its proxy slot is free. */
global_f void
RendererDestroyLight(light_component_t *component);

struct addon_component_t;
struct addon_proxy_t;

/** Engine thread, while it owns the mailbox: the addon is seen on its actor as proxy says (copied). The first time its
 * proxy is made (component->proxy, set by the render thread; with ADDON_PROXIES_MAX already there, logged and it is not
 * seen); after that the same one changes. */
global_f void
RendererSetAddon(addon_component_t *component, addon_proxy_t *proxy);

/** Engine thread, while it owns the mailbox: the addon is not seen any more and its proxy slot is free. */
global_f void
RendererDestroyAddon(addon_component_t *component);

/** Engine thread, while it owns the mailbox: the mask of an addon shape (its handle; ADDON_MASK_SIZE x ADDON_MASK_SIZE, a
 * byte per point, from -half_size to half_size). The pixels are read later, by the render thread: it sets in_flight to 0
 * when it is done with them. False: it could not be sent, and nobody reads them. */
global_f b32
RendererSetAddonMask(u32 shape, u8 *pixels, f32 half_size, volatile s32 *in_flight);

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

/** Engine thread: asks the render thread to capture the image of a window (WINDOW_MAIN or a child, open) at the end of the
 * frame being built now.
 * user_data has to stay alive until the callback runs (at most one frame later). */
global_f void
RendererRequestScreenshot(screenshot_callback_t callback, void *user_data, u32 window);

struct renderer_t;
struct renderer_view_t;

/** Render thread: the view of the window the screenshot is of. The main one if that window is not drawn. */
global_f renderer_view_t*
RendererScreenshotView(renderer_t *renderer);

/** Render thread, after RendererUpdate: how long that frame waited (for the screen, or for the GPU to be done with an older one).
 * Not work: the performance overlay takes it out of the render thread's time. */
global_f f32
RendererFrameWaitMs();

/** Any thread: how long the GPU took for the last whole frame it measured, in ms; < 0 if none. Measured while
 * frame_data_t::b_measure_gpu (the performance overlay is open) and while the telemetry records. On a software device (warp) it
 * is that device's time. */
global_f f32
RendererGPUFrameMs();

global_f arena_t* 
RendererGetMemory();

/** Any thread: the latest answer to EngineRequestPick. entity_id = what was drawn at the requested pixel
 * (ENTITY_ID_NONE if nothing, or if the pixel was outside the window), frame_number = the frame_data_t::frame_number
 * of the request it answers. False if no request has been answered yet. Requests the GPU had not finished before
 * newer ones were answered are dropped: frame_number only goes up. */
global_f b32
RendererGetPickResult(u32 *entity_id, u32 *frame_number);
