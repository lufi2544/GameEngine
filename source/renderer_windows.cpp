/* date = January 23rd 2026 1:35 pm */


#include "d3d11.h"
#include "d3dcompiler.h"


//////// This the windows platform renderer, for now I have a list of gpu_mesh_t that will be the real GPU data that we will put to the GPU for it to render.
///  The idea in the future is to have a real pipeline, where we can remov and add meshes at runtime( mark them as stale or something ), and a proper memory
///  managment for the CPU side( right now I have a list_t for the gpu_mesh_t, but this is not optimal, since we intend to have contiguous memory on this, maybe array? or index hash map to a preallocated array or something... )
///////

// TODO: move this to another .h

// The geometry of a mesh, once in GPU memory however many proxies draw it.
struct gpu_mesh_t
{
	ID3D11Buffer* vertex_buffer;
	ID3D11Buffer* index_buffer;

	u32 indexes_count;	

	// The sphere around it (its own units): what cannot be seen from a light is not drawn in its shadows.
	vec3_t centre;
	f32 radius;
};

struct gpu_texture_t
{
	ID3D11ShaderResourceView *srv; // 0 if the file could not be loaded: sprites are not drawn, meshes are black
	u32 width;
	u32 height;
};

// The GPU may run up to 3 frames behind (DXGI's default frame latency): one slot more than that keeps a request
// going every frame while the older ones finish.
#define RENDERER_PICK_SLOTS 4

struct renderer_pick_slot_t
{
	ID3D11Texture2D *staging;  // 1x1 R32_UINT, readable by the CPU
	u32 frame_number;          // the request it holds
	b32 b_pending;             // copied, not read yet
};

struct renderer_bloom_level_t
{
	ID3D11Texture2D          *texture;
	ID3D11RenderTargetView   *rtv;
	ID3D11ShaderResourceView *srv;
	u32 width;
	u32 height;
};

#define RENDERER_REFLECTION_DIVISOR 1 // how much smaller than the window the reflection is. 2 = a third of its time, but far signs cannot be read in it

#define RENDERER_SHADOW_SIZE    512  // pixels of each side of a face

#define RENDERER_BLOOM_LEVELS   6    // the smallest is 1/64 of the window: how far the glow goes
#define RENDERER_BLOOM_STRENGTH 0.35f

/** What the scene is being drawn for (RenderMeshes, RenderSprites). */
enum enum_draw_pass
{
	DrawPass_Screen,
	DrawPass_Ids,        // the hidden image of entity ids
	DrawPass_Reflection  // upside down, for the wet ground
};

enum enum_bloom_mode // BLOOM_* in bloom_ps.hlsl
{
	BloomMode_Bright,
	BloomMode_Down,
	BloomMode_Up,
};

/* What the GPU takes (TRACE_GPU). A timestamp query is an order like a draw: when the GPU gets to it, it writes down its
 * own clock. They are read some frames later, without ever waiting for the GPU: each frame takes one of these, and with all
 * of them still waiting the frame is not measured. The disjoint query goes around the frame and says how fast the GPU's clock
 * went, and whether it changed on the way: then its times mean nothing. */
#define RENDERER_GPU_TIMER_FRAMES 8
#define RENDERER_GPU_TIMER_SCOPES 32 // TRACE_GPUs in a frame
#define RENDERER_GPU_TIMER_DEPTH  8

struct renderer_gpu_frame_t
{
	ID3D11Query *disjoint;
	ID3D11Query *times[(RENDERER_GPU_TIMER_SCOPES + 1) * 2]; // two for each scope, and two for the frame
	u32 time_count;
	renderer_gpu_scope_times_t scopes[RENDERER_GPU_TIMER_SCOPES]; // in the order they ended
	u32 scope_count;
	u32 frame_number;
	u32 session;   // trace_t::recording when it was drawn
	u64 cpu_begin; // when the CPU began to send it
	b32 b_pending; // the GPU has not answered yet
};

struct renderer_gpu_timer_t
{
	b32 b_ready; // the queries could be made
	renderer_gpu_frame_t frames[RENDERER_GPU_TIMER_FRAMES];
	u32 next;                                  // the one the next frame takes = the oldest
	renderer_gpu_frame_t *current;             // the one being drawn, 0 = it is not measured
	renderer_gpu_scope_times_t open[RENDERER_GPU_TIMER_DEPTH];
	u32 open_count;                            // also the ones that did not fit
	u64 last_end;                              // in CPU ticks: where the last frame was put
	u32 last_session;
};

/* The GPU's time of a whole frame for the performance overlay (perf_overlay.h): two timestamps around it, read frames later
 * without waiting, like the telemetry's. Not while recording: then the telemetry's frames say it (RendererGPUFrameToTrace). */
#define RENDERER_GPU_WHOLE_FRAMES 4

struct renderer_gpu_whole_frame_t
{
	ID3D11Query *disjoint;
	ID3D11Query *begin;
	ID3D11Query *end;
	b32 b_pending; // the GPU has not answered yet
};

struct renderer_gpu_whole_timer_t
{
	b32 b_ready;
	renderer_gpu_whole_frame_t frames[RENDERER_GPU_WHOLE_FRAMES];
	u32 next;                            // the one the next frame takes = the oldest
	renderer_gpu_whole_frame_t *current; // the one being drawn, 0 = it is not measured
};

/* A window as the renderer has it (window_manager.h): where its image goes, and the images that have its size. The scene, the UI... are
 * drawn the same way for every one, with renderer_t::view on it. A child's are made the first frame it is shown and released when it is
 * closed. */
struct renderer_view_t
{
	window_t *window; // 0 = not in use
	IDXGISwapChain *swap_chain;
	ID3D11RenderTargetView *target_view;

	// Size of the swap chain back buffer (= window client area). Only the render thread touches it after init.
	u32 backbuffer_width;
	u32 backbuffer_height;

	/* The 3D scene is not drawn straight into the window: it goes into our own image (same size as the window),
	 * which is finished (glow, UI) and then copied to the back buffer.
	 *
	 * MSAA (anti aliasing): the scene image stores 4 samples per pixel, so the edges of the geometry get
	 * smoothed instead of showing stair steps. A multisampled image cannot be read like a normal texture,
	 * so at the end of the frame it is "resolved" (the 4 samples averaged) into scene_resolved. */
	ID3D11Texture2D          *scene_msaa;        // multisampled, the scene is drawn here
	ID3D11RenderTargetView   *scene_msaa_rtv;
	ID3D11Texture2D          *depth_buffer;      // multisampled too, it has to match the scene image
	ID3D11DepthStencilView   *depth_view;
	ID3D11Texture2D          *scene_hdr;         // 1 sample per pixel: the resolve writes it, bloom and compose read it
	ID3D11ShaderResourceView *scene_hdr_srv;
	ID3D11Texture2D          *scene_resolved;    // the finished image, 0..1: compose and the UI write it, the blit and the
	                                             // screenshot read it
	ID3D11ShaderResourceView *scene_resolved_srv;
	ID3D11RenderTargetView   *scene_resolved_rtv; // the UI is drawn here, after the resolve (no MSAA: sharp text)

	/* Bloom (bloom_ps.hlsl): the glow of what is over white. Images of 1/2, 1/4, 1/8... of the window. */
	renderer_bloom_level_t bloom[RENDERER_BLOOM_LEVELS];

	/* The scene upside down, as the wet ground reflects it (RenderReflection, WetSurface in triangle_ps.hlsl). HDR, so a neon
	 * glows in a puddle too. With mipmaps: wet but not a puddle = blurry. Only drawn if something is wet. */
	ID3D11Texture2D          *reflection;
	ID3D11RenderTargetView   *reflection_rtv;
	ID3D11ShaderResourceView *reflection_srv;
	ID3D11Texture2D          *reflection_depth;
	ID3D11DepthStencilView   *reflection_dsv;
	u32                       reflection_width;
	u32                       reflection_height;

	/* Screenshot. The GPU keeps the scene image in memory the CPU cannot read, so it is first copied
	 * into a "staging" texture (a GPU -> CPU transfer texture) and then read from there into pixels. */
	ID3D11Texture2D *screenshot_staging;

	/* ID buffer (picking): a second, hidden image of the scene where every pixel stores the entity id drawn there.
	 * R32_UINT and NO MSAA: anti aliasing blends neighbour samples, and the blend of ids 3 and 5 would be 4, another
	 * entity. Own depth buffer (1 sample) so it hides things exactly like the screen does.
	 * Only drawn when somebody asks (EngineRequestPick): it costs a second pass over the scene. */
	ID3D11Texture2D          *id_texture;
	ID3D11RenderTargetView   *id_rtv;
	ID3D11ShaderResourceView *id_srv;             // read by the outline and the ID view
	ID3D11Texture2D          *id_depth_buffer;     // R32_TYPELESS: written as D32_FLOAT, read as R32_FLOAT
	ID3D11DepthStencilView   *id_depth_view;
	ID3D11ShaderResourceView *id_depth_srv;       // the outline reads what is visible at each pixel

	/* Selection: depth of the selected entity drawn ALONE (nothing in front hides it), 1 sample.
	 * Where it is < 1 there is the selected entity, whole: the outline goes round all of it, so what stands on it
	 * (crates on the floor) does not cut lines inside. Only drawn while something is selected. */
	ID3D11Texture2D          *selection_depth_buffer;
	ID3D11DepthStencilView   *selection_depth_view;
	ID3D11ShaderResourceView *selection_depth_srv;
};

struct renderer_t
{
	arena_t *memory;

	// A view per window (window_manager.h), by its number; view is the one being drawn.
	renderer_view_t views[WINDOWS_MAX];
	renderer_view_t *view;
	
	ID3D11Device* device;
	ID3D11DeviceContext *context;
	ID3D11InputLayout* input_layout;
	
	ID3D11VertexShader* vertex_shader;
	ID3D11PixelShader* pixel_shader;

	ID3D11VertexShader* grid_vs;
	ID3D11PixelShader*  grid_ps;
	ID3D11Buffer*       cb_grid;
	ID3D11BlendState*   bs_alpha;
	
	u32                       msaa_samples;      // 4, or 1 if the GPU does not support it

	// Bloom (bloom_ps.hlsl): the glow of what is over white (renderer_view_t::bloom).
	ID3D11PixelShader  *bloom_ps;
	ID3D11PixelShader  *compose_ps;
	ID3D11Buffer       *cb_bloom;
	ID3D11BlendState   *bs_add;
	ID3D11SamplerState *sampler_linear_clamp;

	b32                       b_reflection; // the view being drawn has one this frame

	ID3D11Buffer       *cb_lighting; // ambient and lights of the frame, for the meshes (triangle_ps.hlsl)

	/* Shadows (data/shadows.hlsli): MAX_SHADOW_LIGHTS cubes of 6 depth images, one for each light that casts them. Not of
	 * the size of the window. */
	ID3D11Texture2D          *shadow_maps;
	ID3D11DepthStencilView   *shadow_dsv[MAX_SHADOW_LIGHTS * LIGHT_SHADOW_FACES];
	ID3D11ShaderResourceView *shadow_srv;
	ID3D11SamplerState       *sampler_shadow;
	light_proxy_t            *shadow_lights[MAX_SHADOW_LIGHTS]; // whose is each cube, this frame
	u32                       shadow_light_count;
	b32                       b_shadow_lights_full;             // already in the log
	
	/* What is painted on the level (addon_shape.h, data/addons.hlsli): an image per shape, one byte per point. */
	ID3D11Texture2D          *addon_masks;
	ID3D11ShaderResourceView *addon_masks_srv;
	f32                       addon_half_size[ADDON_SHAPES_MAX + 1]; // by handle: what each one covers, 0 = not here yet
	ID3D11Buffer             *cb_addons;

	ID3D11VertexShader *blit_vs;
	ID3D11PixelShader  *blit_ps;
	ID3D11SamplerState *sampler_point_clamp;
	
	// Screenshot of a window (renderer_view_t: where the CPU reads it).
	b32                    screenshot_pending;  // render thread only (set by the mailbox command)
	screenshot_callback_t  screenshot_callback;
	void                  *screenshot_user_data;
	u32                    screenshot_window;   // window_manager.h
	
	ID3D11DepthStencilState* ds_wireframe_overlay;
	
	// mvp -> model/view/projection
	ID3D11Buffer *cb_mvp;	
	ID3D11Buffer *cb_debug;
	
	ID3D11RasterizerState *rs_wireframe;
	ID3D11RasterizerState *rs_solid;	
	
	// What the asset manager has loaded, by its handles (0 = none: an empty mesh, no texture). Each once: the proxies of
	// the scene say which one they draw.
	gpu_mesh_t meshes[ASSET_MANAGER_MAX_MESHES];
	gpu_texture_t textures[ASSET_MANAGER_MAX_TEXTURES];

	ID3D11SamplerState *sampler_world;  // anisotropic + mipmaps, wrap: 3D world textures
	ID3D11SamplerState *sampler_sprite; // point, clamp: pixel art sprites
	
	// Billboard sprites (data/sprite_vs.hlsl, data/sprite_ps.hlsl).
	ID3D11VertexShader       *sprite_vs;
	ID3D11PixelShader        *sprite_ps;
	ID3D11Buffer             *cb_sprite;

	// UI on top of everything (ui_draw.h, data/ui_vs.hlsl, data/ui_ps.hlsl). One texture for all of it: the atlas.
	ID3D11VertexShader       *ui_vs;
	ID3D11PixelShader        *ui_ps;
	ID3D11InputLayout        *ui_input_layout;
	ID3D11Buffer             *ui_vertex_buffer;  // UI_DRAW_MAX_VERTICES, rewritten every frame
	ID3D11Buffer             *cb_ui;
	ID3D11ShaderResourceView *ui_atlas_srv;
	ID3D11RasterizerState    *rs_ui;             // scissor on, no culling

	// Debug shapes on top of the scene (debug_draw.h, data/debug_vs.hlsl, data/debug_ps.hlsl).
	ID3D11VertexShader      *debug_vs;
	ID3D11PixelShader       *debug_ps;
	ID3D11InputLayout       *debug_input_layout;
	ID3D11Buffer            *debug_vertex_buffer; // DEBUG_DRAW_MAX_VERTICES, rewritten every frame
	ID3D11Buffer            *cb_debug_draw;
	ID3D11DepthStencilState *ds_no_depth;         // no depth test and no depth write: always on top
	ID3D11DepthStencilState *ds_overlay;          // the world overlay: depth tested (nearer or equal), not written

	// ID buffer (picking) and selection outline: their images are in renderer_view_t.

	ID3D11VertexShader      *id_vs;               // meshes
	ID3D11PixelShader       *id_ps;               // meshes
	ID3D11PixelShader       *sprite_id_ps;        // sprites (with the alpha cut), sprite_vs is shared
	ID3D11PixelShader       *debug_id_ps;         // debug shapes with a pick id, debug_vs is shared
	ID3D11Buffer            *cb_id;               // the entity id of the next draw
	ID3D11PixelShader       *outline_ps;          // selection outline (fullscreen, blit_vs is shared)
	ID3D11PixelShader       *id_view_ps;          // --view ids (fullscreen)
	ID3D11Buffer            *cb_outline;

	/* Reading the picked pixel back. The GPU runs 1-2 frames behind the CPU: mapping the pixel right after the copy
	 * would make the render thread wait for the GPU to catch up. Instead each request copies its pixel into its own
	 * small staging texture, and they are read later, only once the GPU says they are ready (DO_NOT_WAIT).
	 * A request never overwrites a slot still waiting: if the GPU is slow, new requests are skipped until a slot is
	 * read. Overwriting the oldest instead would starve: with the GPU always behind, no request would ever finish. */
	renderer_pick_slot_t pick_slots[RENDERER_PICK_SLOTS];
	u32 pick_next_slot;           // the slot the next request uses = the oldest one (requests go round in order)
	u32 pick_last_frame;          // frame number of the last published answer
	volatile s64 pick_result;     // (frame_number << 32) | entity_id, 0 = no answer yet. Written by the render thread.

	renderer_gpu_timer_t gpu_timer;
	renderer_gpu_whole_timer_t gpu_whole_timer;

	// Of the frame being drawn, for the telemetry.
	u32 draw_calls;
	u32 triangles;

	// For the performance overlay (perf_overlay.h).
	f32 frame_wait_ms;         // render thread: what this frame waited, Present (RendererFrameWaitMs)
	volatile u32 gpu_frame_us; // the GPU's time of the last whole frame, µs + 1 (0 = none)
};

global renderer_t g_renderer;

struct renderer_init_params
{
	HWND window_handle;
	u32 width;
	u32 height;
};

#define RENDERER_MSAA_SAMPLES 4

// The scene while it is drawn: 16 bit floats, linear. A light or a neon can be brighter than white, and how much brighter is
// what makes the glow: in the 0..1 of a normal image it would be lost.
#define RENDERER_HDR_FORMAT DXGI_FORMAT_R16G16B16A16_FLOAT

// The finished image and the window.
// sRGB: writing linear colour stores it sRGB encoded (8 bits are spent where the eye notices), reading gives linear back.
#define RENDERER_SCENE_FORMAT DXGI_FORMAT_R8G8B8A8_UNORM_SRGB

internal_f void
RendererReleaseResource(IUnknown **resource)
{
	if(*resource)
	{
		(*resource)->Release();
		*resource = 0;
	}
}

/** Releases everything that has the size of the window (before a resize). */
internal_f void
RendererReleaseSizeDependentResources(renderer_t *renderer)
{
	// Nothing can stay bound to the back buffer when the swap chain resizes it.
	renderer->context->OMSetRenderTargets(0, 0, 0);
	ID3D11ShaderResourceView *null_srv = 0;
	renderer->context->PSSetShaderResources(0, 1, &null_srv);
	
	RendererReleaseResource((IUnknown**)&renderer->view->target_view);
	RendererReleaseResource((IUnknown**)&renderer->view->scene_msaa_rtv);
	RendererReleaseResource((IUnknown**)&renderer->view->scene_msaa);
	RendererReleaseResource((IUnknown**)&renderer->view->depth_view);
	RendererReleaseResource((IUnknown**)&renderer->view->depth_buffer);
	RendererReleaseResource((IUnknown**)&renderer->view->scene_hdr_srv);
	RendererReleaseResource((IUnknown**)&renderer->view->scene_hdr);
	RendererReleaseResource((IUnknown**)&renderer->view->reflection_rtv);
	RendererReleaseResource((IUnknown**)&renderer->view->reflection_srv);
	RendererReleaseResource((IUnknown**)&renderer->view->reflection);
	RendererReleaseResource((IUnknown**)&renderer->view->reflection_dsv);
	RendererReleaseResource((IUnknown**)&renderer->view->reflection_depth);
	for(u32 idx = 0;
		idx < RENDERER_BLOOM_LEVELS;
		++idx)
	{
		RendererReleaseResource((IUnknown**)&renderer->view->bloom[idx].rtv);
		RendererReleaseResource((IUnknown**)&renderer->view->bloom[idx].srv);
		RendererReleaseResource((IUnknown**)&renderer->view->bloom[idx].texture);
	}
	RendererReleaseResource((IUnknown**)&renderer->view->scene_resolved_srv);
	RendererReleaseResource((IUnknown**)&renderer->view->scene_resolved_rtv);
	RendererReleaseResource((IUnknown**)&renderer->view->scene_resolved);
	RendererReleaseResource((IUnknown**)&renderer->view->screenshot_staging);
	RendererReleaseResource((IUnknown**)&renderer->view->id_rtv);
	RendererReleaseResource((IUnknown**)&renderer->view->id_srv);
	RendererReleaseResource((IUnknown**)&renderer->view->id_texture);
	RendererReleaseResource((IUnknown**)&renderer->view->id_depth_view);
	RendererReleaseResource((IUnknown**)&renderer->view->id_depth_srv);
	RendererReleaseResource((IUnknown**)&renderer->view->id_depth_buffer);
	RendererReleaseResource((IUnknown**)&renderer->view->selection_depth_view);
	RendererReleaseResource((IUnknown**)&renderer->view->selection_depth_srv);
	RendererReleaseResource((IUnknown**)&renderer->view->selection_depth_buffer);
}

/** Creates everything that has the size of the window: back buffer view, scene image (MSAA + resolved),
 * depth buffer and the screenshot staging texture. */
internal_f bool
RendererCreateSizeDependentResources(renderer_t *renderer, u32 width, u32 height)
{
	ID3D11Device *device = renderer->device;
	
	// 1. Back buffer view.
	ID3D11Texture2D* backbuffer = 0;
	HRESULT hr = renderer->view->swap_chain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&backbuffer);
	if(FAILED(hr))
	{
		return false;
	}
	
	/* The back buffer memory is plain UNORM (flip model swap chains do not accept sRGB formats), but the view is
	 * created as UNORM_SRGB: the GPU then converts our linear colours to sRGB when writing, which is what the
	 * monitor expects. Shaders always work in linear colour, needed for correct lighting later. */
	D3D11_RENDER_TARGET_VIEW_DESC rtv_desc = {};
	rtv_desc.Format = RENDERER_SCENE_FORMAT;
	rtv_desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
	hr = device->CreateRenderTargetView(backbuffer, &rtv_desc, &renderer->view->target_view);
	
	// Decrease the memory reference count, the view keeps its own reference.
	backbuffer->Release();
	if(FAILED(hr))
	{
		return false;
	}
	
	// 2. Multisampled scene image + its depth buffer (both need the same sample count).
	D3D11_TEXTURE2D_DESC desc = {};
	desc.Width = width;
	desc.Height = height;
	desc.MipLevels = 1;
	desc.ArraySize = 1;
	desc.Format = RENDERER_HDR_FORMAT;
	desc.SampleDesc.Count = renderer->msaa_samples;
	desc.BindFlags = D3D11_BIND_RENDER_TARGET;
	if(FAILED(device->CreateTexture2D(&desc, 0, &renderer->view->scene_msaa)) ||
	   FAILED(device->CreateRenderTargetView(renderer->view->scene_msaa, 0, &renderer->view->scene_msaa_rtv)))
	{
		return false;
	}
	
	D3D11_TEXTURE2D_DESC depth_desc = desc;
	depth_desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	depth_desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
	if(FAILED(device->CreateTexture2D(&depth_desc, 0, &renderer->view->depth_buffer)) ||
	   FAILED(device->CreateDepthStencilView(renderer->view->depth_buffer, 0, &renderer->view->depth_view)))
	{
		return false;
	}
	
	// 3. The scene resolved (1 sample per pixel), still HDR, and the images of its glow: each half the one before.
	D3D11_TEXTURE2D_DESC hdr_desc = desc;
	hdr_desc.SampleDesc.Count = 1;
	hdr_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
	if(FAILED(device->CreateTexture2D(&hdr_desc, 0, &renderer->view->scene_hdr)) ||
	   FAILED(device->CreateShaderResourceView(renderer->view->scene_hdr, 0, &renderer->view->scene_hdr_srv)))
	{
		return false;
	}
	for(u32 idx = 0;
		idx < RENDERER_BLOOM_LEVELS;
		++idx)
	{
		hdr_desc.Width = (hdr_desc.Width > 1) ? (hdr_desc.Width / 2) : 1;
		hdr_desc.Height = (hdr_desc.Height > 1) ? (hdr_desc.Height / 2) : 1;
		renderer_bloom_level_t *level = &renderer->view->bloom[idx];
		level->width = hdr_desc.Width;
		level->height = hdr_desc.Height;
		if(FAILED(device->CreateTexture2D(&hdr_desc, 0, &level->texture)) ||
		   FAILED(device->CreateRenderTargetView(level->texture, 0, &level->rtv)) ||
		   FAILED(device->CreateShaderResourceView(level->texture, 0, &level->srv)))
		{
			return false;
		}
	}

	//    What the wet ground reflects, with all its mipmaps, and its depth.
	D3D11_TEXTURE2D_DESC reflection_desc = desc;
	reflection_desc.Width = (width > RENDERER_REFLECTION_DIVISOR) ? (width / RENDERER_REFLECTION_DIVISOR) : 1;
	reflection_desc.Height = (height > RENDERER_REFLECTION_DIVISOR) ? (height / RENDERER_REFLECTION_DIVISOR) : 1;
	reflection_desc.MipLevels = 0;
	reflection_desc.SampleDesc.Count = 1;
	reflection_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
	reflection_desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
	D3D11_TEXTURE2D_DESC reflection_depth_desc = reflection_desc;
	reflection_depth_desc.MipLevels = 1;
	reflection_depth_desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	reflection_depth_desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
	reflection_depth_desc.MiscFlags = 0;
	if(FAILED(device->CreateTexture2D(&reflection_desc, 0, &renderer->view->reflection)) ||
	   FAILED(device->CreateRenderTargetView(renderer->view->reflection, 0, &renderer->view->reflection_rtv)) ||
	   FAILED(device->CreateShaderResourceView(renderer->view->reflection, 0, &renderer->view->reflection_srv)) ||
	   FAILED(device->CreateTexture2D(&reflection_depth_desc, 0, &renderer->view->reflection_depth)) ||
	   FAILED(device->CreateDepthStencilView(renderer->view->reflection_depth, 0, &renderer->view->reflection_dsv)))
	{
		return false;
	}
	renderer->view->reflection_width = reflection_desc.Width;
	renderer->view->reflection_height = reflection_desc.Height;

	//    The finished image: readable by shaders (blit), copyable to staging (screenshot) and drawable (compose, and the
	//    UI on top).
	D3D11_TEXTURE2D_DESC resolved_desc = desc;
	resolved_desc.Format = RENDERER_SCENE_FORMAT;
	resolved_desc.SampleDesc.Count = 1;
	resolved_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
	if(FAILED(device->CreateTexture2D(&resolved_desc, 0, &renderer->view->scene_resolved)) ||
	   FAILED(device->CreateShaderResourceView(renderer->view->scene_resolved, 0, &renderer->view->scene_resolved_srv)) ||
	   FAILED(device->CreateRenderTargetView(renderer->view->scene_resolved, 0, &renderer->view->scene_resolved_rtv)))
	{
		return false;
	}
	
	// 4. Screenshot staging texture: same size and format as the resolved image, CopyResource requires it.
	D3D11_TEXTURE2D_DESC staging_desc = resolved_desc;
	staging_desc.BindFlags = 0;
	staging_desc.Usage = D3D11_USAGE_STAGING;
	staging_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	if(FAILED(device->CreateTexture2D(&staging_desc, 0, &renderer->view->screenshot_staging)))
	{
		return false;
	}
	
	// 5. ID buffer for picking + its depth buffer: one sample per pixel (an id cannot be averaged).
	D3D11_TEXTURE2D_DESC id_desc = resolved_desc;
	id_desc.Format = DXGI_FORMAT_R32_UINT;
	id_desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	if(FAILED(device->CreateTexture2D(&id_desc, 0, &renderer->view->id_texture)) ||
	   FAILED(device->CreateRenderTargetView(renderer->view->id_texture, 0, &renderer->view->id_rtv)) ||
	   FAILED(device->CreateShaderResourceView(renderer->view->id_texture, 0, &renderer->view->id_srv)))
	{
		return false;
	}
	
	// Depth buffers that shaders also read (the outline): a "typeless" texture, seen as a depth buffer when drawing
	// and as a float image when reading. 32 bit float, no stencil (nothing uses it).
	D3D11_TEXTURE2D_DESC readable_depth_desc = id_desc;
	readable_depth_desc.Format = DXGI_FORMAT_R32_TYPELESS;
	readable_depth_desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
	D3D11_DEPTH_STENCIL_VIEW_DESC readable_dsv = {};
	readable_dsv.Format = DXGI_FORMAT_D32_FLOAT;
	readable_dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
	D3D11_SHADER_RESOURCE_VIEW_DESC readable_srv = {};
	readable_srv.Format = DXGI_FORMAT_R32_FLOAT;
	readable_srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
	readable_srv.Texture2D.MipLevels = 1;

	if(FAILED(device->CreateTexture2D(&readable_depth_desc, 0, &renderer->view->id_depth_buffer)) ||
	   FAILED(device->CreateDepthStencilView(renderer->view->id_depth_buffer, &readable_dsv, &renderer->view->id_depth_view)) ||
	   FAILED(device->CreateShaderResourceView(renderer->view->id_depth_buffer, &readable_srv, &renderer->view->id_depth_srv)))
	{
		return false;
	}

	// 6. Selection depth (see renderer_t::selection_depth_buffer).
	if(FAILED(device->CreateTexture2D(&readable_depth_desc, 0, &renderer->view->selection_depth_buffer)) ||
	   FAILED(device->CreateDepthStencilView(renderer->view->selection_depth_buffer, &readable_dsv, &renderer->view->selection_depth_view)) ||
	   FAILED(device->CreateShaderResourceView(renderer->view->selection_depth_buffer, &readable_srv, &renderer->view->selection_depth_srv)))
	{
		return false;
	}
	
	renderer->view->backbuffer_width = width;
	renderer->view->backbuffer_height = height;
	
	return true;
}

/** Picks the MSAA sample count once at init: 4 if the GPU supports it for our format, otherwise no MSAA. */
internal_f u32
RendererChooseMSAASamples(ID3D11Device *device)
{
	UINT quality_levels = 0;
	HRESULT hr = device->CheckMultisampleQualityLevels(RENDERER_HDR_FORMAT, RENDERER_MSAA_SAMPLES, &quality_levels);
	if(SUCCEEDED(hr) && quality_levels > 0)
	{
		hr = device->CheckMultisampleQualityLevels(DXGI_FORMAT_D24_UNORM_S8_UINT, RENDERER_MSAA_SAMPLES, &quality_levels);
		if(SUCCEEDED(hr) && quality_levels > 0)
		{
			return RENDERER_MSAA_SAMPLES;
		}
	}
	
	LOG(LogRenderer, Warning, "MSAA x%u not supported, rendering without anti aliasing", RENDERER_MSAA_SAMPLES);
	return 1;
}

/** Render thread, after the scene of this frame is resolved: copies it to the CPU and hands it to the callback. */
internal_f void
RendererCaptureScreenshot(renderer_t *renderer)
{
	TRACE(RendererCaptureScreenshot);
	TRACE_GPU(Screenshot);
	renderer->screenshot_pending = false;
	
	// The pixels only live during the callback, so they come from scratch memory of the renderer arena
	// (owned by the render thread, which is the one running this).
	SCRATCH_ARENA(renderer->memory);
	
	image_t image = {};
	image.width = renderer->view->backbuffer_width;
	image.height = renderer->view->backbuffer_height;
	u64 pixels_size = (u64)image.width * image.height * 4;
	
	// push_size asserts when the arena is full, check first to fail softly.
	if(temp_arena->used + pixels_size > temp_arena->size)
	{
		LOG(LogRenderer, Error, "RendererCaptureScreenshot: not enough renderer memory for a %ux%u screenshot", image.width, image.height);
		return;
	}
	image.pixels = (u8*)push_size(temp_arena, pixels_size);
	
	ID3D11DeviceContext *context = renderer->context;
	context->CopyResource(renderer->view->screenshot_staging, renderer->view->scene_resolved);
	
	// Map waits until the GPU has finished the frame and the copy. It stalls the render thread for a moment,
	// acceptable for a screenshot, never do this every frame.
	D3D11_MAPPED_SUBRESOURCE mapped = {};
	if(FAILED(context->Map(renderer->view->screenshot_staging, 0, D3D11_MAP_READ, 0, &mapped)))
	{
		LOG(LogRenderer, Error, "RendererCaptureScreenshot: could not map the staging texture");
		return;
	}
	
	/* The GPU may add padding at the end of every row (RowPitch >= width * 4), so the rows are copied
	 * one by one into our tightly packed buffer. */
	u32 row_size = image.width * 4;
	u8 *source = (u8*)mapped.pData;
	u8 *dest = image.pixels;
	for(u32 row = 0;
		row < image.height;
		++row)
	{
		bytes_copy(dest, source, row_size);
		source += mapped.RowPitch;
		dest += row_size;
	}
	
	context->Unmap(renderer->view->screenshot_staging, 0);
	
	/* The window ignores alpha, but blended draws (the grid) leave alpha < 255 in the scene image.
	 * A PNG viewer would then mix those pixels with its own background, so the screenshot is made
	 * opaque: exactly what is seen on screen. */
	u64 pixel_num = (u64)image.width * image.height;
	for(u64 pixel = 0;
		pixel < pixel_num;
		++pixel)
	{
		image.pixels[pixel * 4 + 3] = 255;
	}
	
	if(renderer->screenshot_callback)
	{
		renderer->screenshot_callback(&image, renderer->screenshot_user_data);
	}
}

/** Compiles a shader of ShadersDir() by its file name ("blit_vs.hlsl"), logging the compiler errors. Returns 0 on failure. */
internal_f ID3DBlob*
RendererCompileShader(char *file_name, char *target)
{
	char path[PLATFORM_MAX_PATH];
	SCRATCH_ARENA(RendererGetMemory());
	if(!PathsJoin(path, sizeof(path), ShadersDir(), file_name) ||
	   (temp_arena->used + RENDERER_SHADER_SOURCE_MAX > temp_arena->size))
	{
		LOG(LogRenderer, Error, "Shader %s: its path or its text does not fit", file_name);
		return 0;
	}

	// Its text with its includes in place.
	char *source = (char*)push_size(temp_arena, RENDERER_SHADER_SOURCE_MAX);
	u32 length = RendererShaderExpand(temp_arena, file_name, source, RENDERER_SHADER_SOURCE_MAX, 0);
	if(length == 0)
	{
		return 0; // it says why
	}

	ID3DBlob *blob = 0;
	ID3DBlob *errors = 0;
	HRESULT hr = D3DCompile(source, length, path, 0, 0, "main", target, 0, 0, &blob, &errors);
	if(errors)
	{
		// With text but compiled: only warnings.
		u32 verbosity = FAILED(hr) ? LogVerbosity_Error : LogVerbosity_Warning;
		LogWrite(LogRenderer, verbosity, "Shader %s: %s", path, (char*)errors->GetBufferPointer());
		errors->Release();
	}

	if(FAILED(hr))
	{
		LOG(LogRenderer, Error, "Shader %s failed to compile (0x%08lx)", path, (unsigned long)hr);
		if(blob)
		{
			blob->Release();
		}
		return 0;
	}

	return blob;
}

/** Shaders + sampler used to copy the internal image to the back buffer. */
internal_f bool
RendererCreateBlitResources(renderer_t *renderer)
{
	ID3DBlob *vs_blob = RendererCompileShader("blit_vs.hlsl", "vs_5_0");
	ID3DBlob *ps_blob = RendererCompileShader("blit_ps.hlsl", "ps_5_0");

	bool b_ok = vs_blob && ps_blob;
	if(b_ok)
	{
		b_ok = SUCCEEDED(renderer->device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), 0, &renderer->blit_vs)) &&
			SUCCEEDED(renderer->device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), 0, &renderer->blit_ps));
	}

	if(vs_blob)
	{
		vs_blob->Release();
	}

	if(ps_blob)
	{
		ps_blob->Release();
	}

	if(!b_ok)
	{
		return false;
	}

	// POINT: no blending between neighbour pixels. CLAMP: the borders never pick pixels from the opposite side.
	D3D11_SAMPLER_DESC samp = {};
	samp.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
	samp.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
	samp.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
	samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	samp.ComparisonFunc = D3D11_COMPARISON_NEVER;
	samp.MaxLOD = D3D11_FLOAT32_MAX;

	return SUCCEEDED(renderer->device->CreateSamplerState(&samp, &renderer->sampler_point_clamp));
}

/** Shaders, buffer and states of the glow and of the pass that makes the finished image. */
internal_f bool
RendererCreateBloomResources(renderer_t *renderer)
{
	ID3DBlob *bloom_blob = RendererCompileShader("bloom_ps.hlsl", "ps_5_0");
	ID3DBlob *compose_blob = RendererCompileShader("compose_ps.hlsl", "ps_5_0");
	bool b_ok = bloom_blob && compose_blob;
	if(b_ok)
	{
		b_ok = SUCCEEDED(renderer->device->CreatePixelShader(bloom_blob->GetBufferPointer(), bloom_blob->GetBufferSize(), 0, &renderer->bloom_ps)) &&
			SUCCEEDED(renderer->device->CreatePixelShader(compose_blob->GetBufferPointer(), compose_blob->GetBufferSize(), 0, &renderer->compose_ps));
	}
	if(bloom_blob)
	{
		bloom_blob->Release();
	}
	if(compose_blob)
	{
		compose_blob->Release();
	}
	if(!b_ok)
	{
		return false;
	}

	D3D11_BUFFER_DESC cb = {};
	cb.Usage          = D3D11_USAGE_DYNAMIC;
	cb.ByteWidth      = sizeof(constant_buffer_bloom);
	cb.BindFlags      = D3D11_BIND_CONSTANT_BUFFER;
	cb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

	// What is drawn is added to what is there.
	D3D11_BLEND_DESC blend = {};
	blend.RenderTarget[0].BlendEnable           = TRUE;
	blend.RenderTarget[0].SrcBlend              = D3D11_BLEND_ONE;
	blend.RenderTarget[0].DestBlend             = D3D11_BLEND_ONE;
	blend.RenderTarget[0].BlendOp               = D3D11_BLEND_OP_ADD;
	blend.RenderTarget[0].SrcBlendAlpha         = D3D11_BLEND_ONE;
	blend.RenderTarget[0].DestBlendAlpha        = D3D11_BLEND_ZERO;
	blend.RenderTarget[0].BlendOpAlpha          = D3D11_BLEND_OP_ADD;
	blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

	D3D11_SAMPLER_DESC samp = {};
	samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	samp.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
	samp.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
	samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	samp.ComparisonFunc = D3D11_COMPARISON_NEVER;
	samp.MaxLOD = D3D11_FLOAT32_MAX;

	return SUCCEEDED(renderer->device->CreateBuffer(&cb, 0, &renderer->cb_bloom)) &&
		SUCCEEDED(renderer->device->CreateBlendState(&blend, &renderer->bs_add)) &&
		SUCCEEDED(renderer->device->CreateSamplerState(&samp, &renderer->sampler_linear_clamp));
}

/** The images of the shadows. On failure no light casts them. */
internal_f void
RendererCreateShadowResources(renderer_t *renderer)
{
	ID3D11Device *device = renderer->device;
	D3D11_TEXTURE2D_DESC desc = {};
	desc.Width = RENDERER_SHADOW_SIZE;
	desc.Height = RENDERER_SHADOW_SIZE;
	desc.MipLevels = 1;
	desc.ArraySize = MAX_SHADOW_LIGHTS * LIGHT_SHADOW_FACES;
	desc.Format = DXGI_FORMAT_R16_TYPELESS; // written as depth, read as a number: 16 bits are enough for a few meters
	desc.SampleDesc.Count = 1;
	desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
	desc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;

	D3D11_SHADER_RESOURCE_VIEW_DESC srv = {};
	srv.Format = DXGI_FORMAT_R16_UNORM;
	srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBEARRAY;
	srv.TextureCubeArray.MipLevels = 1;
	srv.TextureCubeArray.NumCubes = MAX_SHADOW_LIGHTS;

	D3D11_SAMPLER_DESC samp = {};
	samp.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
	samp.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
	samp.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
	samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	samp.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL; // lit: not further than the first thing the light sees

	b32 b_ok = SUCCEEDED(device->CreateTexture2D(&desc, 0, &renderer->shadow_maps)) &&
		SUCCEEDED(device->CreateSamplerState(&samp, &renderer->sampler_shadow));
	for(u32 idx = 0;
		b_ok && (idx < (ArrayCount(renderer->shadow_dsv)));
		++idx)
	{
		D3D11_DEPTH_STENCIL_VIEW_DESC dsv = {};
		dsv.Format = DXGI_FORMAT_D16_UNORM;
		dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
		dsv.Texture2DArray.FirstArraySlice = idx;
		dsv.Texture2DArray.ArraySize = 1;
		b_ok = SUCCEEDED(device->CreateDepthStencilView(renderer->shadow_maps, &dsv, &renderer->shadow_dsv[idx]));
	}
	// Last: without it there are no shadows (RendererChooseShadowLights).
	if(!b_ok || FAILED(device->CreateShaderResourceView(renderer->shadow_maps, &srv, &renderer->shadow_srv)))
	{
		LOG(LogRenderer, Error, "The images of the shadows could not be created: no light casts them");
	}
}

/** The images of what is painted on the level. On failure it is not drawn. */
internal_f void
RendererCreateAddonResources(renderer_t *renderer)
{
	D3D11_TEXTURE2D_DESC desc = {};
	desc.Width = ADDON_MASK_SIZE;
	desc.Height = ADDON_MASK_SIZE;
	desc.MipLevels = 1; // seen from this camera a texel is never smaller than a pixel by much
	desc.ArraySize = ADDON_SHAPES_MAX;
	desc.Format = DXGI_FORMAT_R8_UNORM;
	desc.SampleDesc.Count = 1;
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	D3D11_BUFFER_DESC cb = {};
	cb.Usage = D3D11_USAGE_DYNAMIC;
	cb.ByteWidth = sizeof(constant_buffer_addons);
	cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	cb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	// The view goes last: without it there are no masks (RendererSetAddonMask), and nothing is drawn.
	if(FAILED(renderer->device->CreateBuffer(&cb, 0, &renderer->cb_addons)) ||
	   FAILED(renderer->device->CreateTexture2D(&desc, 0, &renderer->addon_masks)) ||
	   FAILED(renderer->device->CreateShaderResourceView(renderer->addon_masks, 0, &renderer->addon_masks_srv)))
	{
		LOG(LogRenderer, Error, "The images of the addons could not be created: what is painted is not drawn");
	}
}

#define SPRITE_DEPTH_BIAS 0.05f // world units towards the camera, so the feet win against the floor

internal_f ID3D11ShaderResourceView*
RendererCreateTextureFromPNG(renderer_t *r, arena_t *scratch, char *path, u32 *out_width, u32 *out_height);

/** Shaders and constant buffer for billboard sprites. On failure sprites are just not drawn. */
internal_f void
RendererCreateSpriteResources(renderer_t *renderer)
{
	ID3DBlob *vs_blob = RendererCompileShader("sprite_vs.hlsl", "vs_5_0");
	ID3DBlob *ps_blob = RendererCompileShader("sprite_ps.hlsl", "ps_5_0");

	if(vs_blob)
	{
		renderer->device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), 0, &renderer->sprite_vs);
		vs_blob->Release();
	}

	if(ps_blob)
	{
		renderer->device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), 0, &renderer->sprite_ps);
		ps_blob->Release();
	}

	D3D11_BUFFER_DESC desc = {};
	desc.Usage          = D3D11_USAGE_DYNAMIC;
	desc.ByteWidth      = sizeof(constant_buffer_sprite);
	desc.BindFlags      = D3D11_BIND_CONSTANT_BUFFER;
	desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	renderer->device->CreateBuffer(&desc, 0, &renderer->cb_sprite);
}

/** Shaders, vertex buffer and states for debug shapes (debug_draw.h). On failure they are just not drawn. */
internal_f void
RendererCreateDebugDrawResources(renderer_t *renderer)
{
	ID3DBlob *vs_blob = RendererCompileShader("debug_vs.hlsl", "vs_5_0");
	ID3DBlob *ps_blob = RendererCompileShader("debug_ps.hlsl", "ps_5_0");

	if(vs_blob)
	{
		renderer->device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), 0, &renderer->debug_vs);

		// Has to match debug_vertex_t: position, colour as 4 bytes (0..255 -> 0..1), pick id.
		D3D11_INPUT_ELEMENT_DESC layout[] =
		{
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, OFFSET_OF(debug_vertex_t, x),       D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "COLOR",    0, DXGI_FORMAT_R8G8B8A8_UNORM,  0, OFFSET_OF(debug_vertex_t, color),   D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "PICK_ID",  0, DXGI_FORMAT_R32_UINT,        0, OFFSET_OF(debug_vertex_t, pick_id), D3D11_INPUT_PER_VERTEX_DATA, 0 },
		};
		renderer->device->CreateInputLayout(layout, ArrayCount(layout), vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), &renderer->debug_input_layout);
		vs_blob->Release();
	}

	if(ps_blob)
	{
		renderer->device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), 0, &renderer->debug_ps);
		ps_blob->Release();
	}

	// DYNAMIC + WRITE_DISCARD: the CPU rewrites it every frame and the GPU hands over a fresh piece of memory each
	// time, so the CPU never waits for the GPU to finish drawing the previous frame's shapes.
	D3D11_BUFFER_DESC vb = {};
	vb.Usage          = D3D11_USAGE_DYNAMIC;
	vb.ByteWidth      = sizeof(debug_vertex_t) * DEBUG_DRAW_MAX_VERTICES;
	vb.BindFlags      = D3D11_BIND_VERTEX_BUFFER;
	vb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	renderer->device->CreateBuffer(&vb, 0, &renderer->debug_vertex_buffer);

	D3D11_BUFFER_DESC cb = {};
	cb.Usage          = D3D11_USAGE_DYNAMIC;
	cb.ByteWidth      = sizeof(constant_buffer_debug_draw);
	cb.BindFlags      = D3D11_BIND_CONSTANT_BUFFER;
	cb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	renderer->device->CreateBuffer(&cb, 0, &renderer->cb_debug_draw);

	D3D11_DEPTH_STENCIL_DESC ds = {};
	ds.DepthEnable = FALSE;
	ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
	ds.DepthFunc = D3D11_COMPARISON_ALWAYS;
	renderer->device->CreateDepthStencilState(&ds, &renderer->ds_no_depth);

	// The world overlay (frame_data_t::world_overlay): behind what is nearer, and it never hides what comes after it.
	D3D11_DEPTH_STENCIL_DESC overlay = {};
	overlay.DepthEnable = TRUE;
	overlay.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
	overlay.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
	renderer->device->CreateDepthStencilState(&overlay, &renderer->ds_overlay);
}

/** Shaders, buffers, atlas texture and states of the UI (ui_draw.h). On failure the UI is just not drawn. */
internal_f void
RendererCreateUIResources(renderer_t *renderer)
{
	ID3DBlob *vs_blob = RendererCompileShader("ui_vs.hlsl", "vs_5_0");
	ID3DBlob *ps_blob = RendererCompileShader("ui_ps.hlsl", "ps_5_0");

	if(vs_blob)
	{
		renderer->device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), 0, &renderer->ui_vs);

		// Has to match ui_vertex_t: position in pixels, atlas uv, colour as 4 bytes (0..255 -> 0..1).
		D3D11_INPUT_ELEMENT_DESC layout[] =
		{
			{ "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,   0, OFFSET_OF(ui_vertex_t, x),     D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,   0, OFFSET_OF(ui_vertex_t, u),     D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "COLOR",    0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, OFFSET_OF(ui_vertex_t, color), D3D11_INPUT_PER_VERTEX_DATA, 0 },
		};
		renderer->device->CreateInputLayout(layout, ArrayCount(layout), vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), &renderer->ui_input_layout);
		vs_blob->Release();
	}

	if(ps_blob)
	{
		renderer->device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), 0, &renderer->ui_ps);
		ps_blob->Release();
	}

	// DYNAMIC + WRITE_DISCARD, like the debug shapes: rewritten every frame without waiting for the GPU.
	D3D11_BUFFER_DESC vb = {};
	vb.Usage          = D3D11_USAGE_DYNAMIC;
	vb.ByteWidth      = sizeof(ui_vertex_t) * UI_DRAW_MAX_VERTICES;
	vb.BindFlags      = D3D11_BIND_VERTEX_BUFFER;
	vb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	renderer->device->CreateBuffer(&vb, 0, &renderer->ui_vertex_buffer);

	D3D11_BUFFER_DESC cb = {};
	cb.Usage          = D3D11_USAGE_DYNAMIC;
	cb.ByteWidth      = sizeof(constant_buffer_ui);
	cb.BindFlags      = D3D11_BIND_CONSTANT_BUFFER;
	cb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	renderer->device->CreateBuffer(&cb, 0, &renderer->cb_ui);

	// Scissor: every batch is cut to its clip rectangle. No culling: quads are never seen from behind anyway.
	D3D11_RASTERIZER_DESC rs = {};
	rs.FillMode = D3D11_FILL_SOLID;
	rs.CullMode = D3D11_CULL_NONE;
	rs.DepthClipEnable = TRUE;
	rs.ScissorEnable = TRUE;
	renderer->device->CreateRasterizerState(&rs, &renderer->rs_ui);
}

/** Shaders, constant buffer and readback textures of the ID buffer. On failure picking just never answers. */
internal_f void
RendererCreateIdResources(renderer_t *renderer)
{
	ID3DBlob *vs_blob = RendererCompileShader("id_vs.hlsl", "vs_5_0");
	if(vs_blob)
	{
		renderer->device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), 0, &renderer->id_vs);
		vs_blob->Release();
	}

	struct id_pixel_shader_t
	{
		char *file_name;
		ID3D11PixelShader **shader;
	};
	id_pixel_shader_t pixel_shaders[] =
	{
		{ "id_ps.hlsl",        &renderer->id_ps        },
		{ "sprite_id_ps.hlsl", &renderer->sprite_id_ps },
		{ "debug_id_ps.hlsl",  &renderer->debug_id_ps  },
		{ "outline_ps.hlsl",   &renderer->outline_ps   },
		{ "id_view_ps.hlsl",   &renderer->id_view_ps   },
	};
	for(u32 idx = 0;
		idx < ArrayCount(pixel_shaders);
		++idx)
	{
		ID3DBlob *ps_blob = RendererCompileShader(pixel_shaders[idx].file_name, "ps_5_0");
		if(ps_blob)
		{
			renderer->device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), 0, pixel_shaders[idx].shader);
			ps_blob->Release();
		}
	}

	D3D11_BUFFER_DESC cb = {};
	cb.Usage          = D3D11_USAGE_DYNAMIC;
	cb.ByteWidth      = sizeof(constant_buffer_id);
	cb.BindFlags      = D3D11_BIND_CONSTANT_BUFFER;
	cb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	renderer->device->CreateBuffer(&cb, 0, &renderer->cb_id);

	cb.ByteWidth = sizeof(constant_buffer_outline);
	renderer->device->CreateBuffer(&cb, 0, &renderer->cb_outline);

	D3D11_TEXTURE2D_DESC staging = {};
	staging.Width = 1;
	staging.Height = 1;
	staging.MipLevels = 1;
	staging.ArraySize = 1;
	staging.Format = DXGI_FORMAT_R32_UINT;
	staging.SampleDesc.Count = 1;
	staging.Usage = D3D11_USAGE_STAGING;
	staging.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	for(u32 idx = 0;
		idx < RENDERER_PICK_SLOTS;
		++idx)
	{
		renderer_pick_slot_t *slot = &renderer->pick_slots[idx];
		slot->staging = 0;
		slot->frame_number = 0;
		slot->b_pending = false;
		renderer->device->CreateTexture2D(&staging, 0, &slot->staging);
	}
	renderer->pick_next_slot = 0;
	renderer->pick_last_frame = 0;
	renderer->pick_result = 0;
}

/////////////////////
//// GPU times

/** All the queries at once: making them in the first frame recorded would be seen in it. */
internal_f void
RendererGPUTimerInit(renderer_t *renderer)
{
	renderer_gpu_timer_t *timer = &renderer->gpu_timer;
	*timer = {};
	D3D11_QUERY_DESC disjoint = {};
	disjoint.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
	D3D11_QUERY_DESC timestamp = {};
	timestamp.Query = D3D11_QUERY_TIMESTAMP;
	b32 b_ok = true;
	for(u32 idx = 0;
		idx < RENDERER_GPU_TIMER_FRAMES;
		++idx)
	{
		renderer_gpu_frame_t *frame = &timer->frames[idx];
		b_ok = b_ok && SUCCEEDED(renderer->device->CreateQuery(&disjoint, &frame->disjoint));
		for(u32 time = 0;
			b_ok && (time < (ArrayCount(frame->times)));
			++time)
		{
			b_ok = SUCCEEDED(renderer->device->CreateQuery(&timestamp, &frame->times[time]));
		}
	}
	timer->b_ready = b_ok;
	if(!b_ok)
	{
		LOG(LogRenderer, Warning, "This GPU cannot measure its times: the telemetry goes without them");
	}

	renderer_gpu_whole_timer_t *whole = &renderer->gpu_whole_timer;
	*whole = {};
	b32 b_whole_ok = true;
	for(u32 idx = 0;
		b_whole_ok && (idx < RENDERER_GPU_WHOLE_FRAMES);
		++idx)
	{
		renderer_gpu_whole_frame_t *frame = &whole->frames[idx];
		b_whole_ok = SUCCEEDED(renderer->device->CreateQuery(&disjoint, &frame->disjoint)) &&
			SUCCEEDED(renderer->device->CreateQuery(&timestamp, &frame->begin)) &&
			SUCCEEDED(renderer->device->CreateQuery(&timestamp, &frame->end));
	}
	whole->b_ready = b_whole_ok;
}

/** The GPU's time of a whole frame, for the overlay (RendererGPUFrameMs). */
internal_f void
RendererGPUPublishFrame(renderer_t *renderer, f64 ms)
{
	PlatformStoreRelease(&renderer->gpu_frame_us, (u32)(((ms > 0.0) ? ms : 0.0) * 1000.0) + 1);
}

/** At the start of a frame the overlay wants measured (and nobody records: then the telemetry measures it). */
internal_f void
RendererGPUWholeFrameBegin(renderer_t *renderer, b32 b_wanted)
{
	renderer_gpu_whole_timer_t *timer = &renderer->gpu_whole_timer;
	timer->current = 0;
	renderer_gpu_whole_frame_t *frame = &timer->frames[timer->next];
	if(!b_wanted || g_trace.recording || !timer->b_ready || frame->b_pending)
	{
		return;
	}
	renderer->context->Begin(frame->disjoint);
	// As RendererGPUFrameBegin: the wait for the window to give back an image stays out of the measure.
	float black[4] = {};
	renderer->context->ClearRenderTargetView(renderer->view->target_view, black);
	renderer->context->End(frame->begin); // a timestamp has no Begin
	timer->current = frame;
	timer->next = (timer->next + 1) % RENDERER_GPU_WHOLE_FRAMES;
}

/** Before Present: what goes after is waiting for the screen. */
internal_f void
RendererGPUWholeFrameEnd(renderer_t *renderer)
{
	renderer_gpu_whole_frame_t *frame = renderer->gpu_whole_timer.current;
	if(!frame)
	{
		return;
	}
	renderer->context->End(frame->end);
	renderer->context->End(frame->disjoint);
	frame->b_pending = true;
	renderer->gpu_whole_timer.current = 0;
}

/** Render thread, every frame: the whole frames the GPU has finished, the oldest first. Never waits. */
internal_f void
RendererGPUWholeTimerRead(renderer_t *renderer)
{
	renderer_gpu_whole_timer_t *timer = &renderer->gpu_whole_timer;
	for(u32 step = 0;
		step < RENDERER_GPU_WHOLE_FRAMES;
		++step)
	{
		renderer_gpu_whole_frame_t *frame = &timer->frames[(timer->next + step) % RENDERER_GPU_WHOLE_FRAMES];
		if(!frame->b_pending)
		{
			continue;
		}
		D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint = {};
		u64 begin = 0;
		u64 end = 0;
		HRESULT hr = renderer->context->GetData(frame->disjoint, &disjoint, sizeof(disjoint), D3D11_ASYNC_GETDATA_DONOTFLUSH);
		if(hr == S_OK)
		{
			hr = renderer->context->GetData(frame->begin, &begin, sizeof(begin), D3D11_ASYNC_GETDATA_DONOTFLUSH);
		}
		if(hr == S_OK)
		{
			hr = renderer->context->GetData(frame->end, &end, sizeof(end), D3D11_ASYNC_GETDATA_DONOTFLUSH);
		}
		if(hr == S_FALSE)
		{
			return; // not yet, and the newer ones neither: the GPU works in order
		}
		frame->b_pending = false;
		if((hr == S_OK) && !disjoint.Disjoint && (disjoint.Frequency > 0) && (end >= begin))
		{
			RendererGPUPublishFrame(renderer, (f64)(end - begin) * 1000.0 / (f64)disjoint.Frequency);
		}
	}
}

/** Notes the GPU's clock here. Which of the frame's times it is. */
internal_f u32
RendererGPUTimestamp(renderer_t *renderer, renderer_gpu_frame_t *frame)
{
	u32 result = frame->time_count++;
	renderer->context->End(frame->times[result]); // a timestamp has no Begin
	return result;
}

global_f void
RendererGPUScopeBegin(u32 name, char *text)
{
	renderer_gpu_timer_t *timer = &g_renderer.gpu_timer;
	renderer_gpu_frame_t *frame = timer->current;
	if(!frame)
	{
		return;
	}
	u32 depth = timer->open_count++;
	if(depth >= RENDERER_GPU_TIMER_DEPTH)
	{
		return;
	}
	// Room for its two times and for the ends of the ones that are open, the frame's too.
	renderer_gpu_scope_times_t *scope = &timer->open[depth];
	*scope = {};
	if(frame->time_count + 2 + depth + 1 <= (ArrayCount(frame->times)))
	{
		scope->name = name;
		scope->text = text;
		scope->depth = depth + 1; // inside the frame
		scope->begin = RendererGPUTimestamp(&g_renderer, frame);
	}
}

global_f void
RendererGPUScopeEnd()
{
	renderer_gpu_timer_t *timer = &g_renderer.gpu_timer;
	renderer_gpu_frame_t *frame = timer->current;
	if(!frame || (timer->open_count == 0))
	{
		return;
	}
	u32 depth = --timer->open_count;
	if((depth >= RENDERER_GPU_TIMER_DEPTH) || !timer->open[depth].text)
	{
		return; // it did not fit
	}
	renderer_gpu_scope_times_t *scope = &frame->scopes[frame->scope_count++];
	*scope = timer->open[depth];
	scope->end = RendererGPUTimestamp(&g_renderer, frame);
}

internal_f void
RendererGPUFrameBegin(renderer_t *renderer, u32 frame_number)
{
	renderer_gpu_timer_t *timer = &renderer->gpu_timer;
	timer->current = 0;
	timer->open_count = 0;
	u32 session = g_trace.recording;
	renderer_gpu_frame_t *frame = &timer->frames[timer->next];
	if((session == 0) || !timer->b_ready || frame->b_pending)
	{
		return;
	}
	frame->time_count = 0;
	frame->scope_count = 0;
	frame->frame_number = frame_number;
	frame->session = session;
	frame->cpu_begin = PlatformCPUTimer();
	renderer->context->Begin(frame->disjoint);
	// The GPU waits for the window to give back an image the first time something is drawn in it. Done here, the wait stays
	// out of the measure: without this it went to the first thing of the frame (7 ms of shadows, seen on 2026-12-18 with the
	// GPU ahead of the screen). What is cleared does not matter, the copy at the end covers all of it.
	float black[4] = {};
	renderer->context->ClearRenderTargetView(renderer->view->target_view, black);
	RendererGPUTimestamp(renderer, frame); // times[0]
	timer->current = frame;
	timer->next = (timer->next + 1) % RENDERER_GPU_TIMER_FRAMES;
}

/** Before Present: what goes after is waiting for the screen. */
internal_f void
RendererGPUFrameEnd(renderer_t *renderer)
{
	renderer_gpu_frame_t *frame = renderer->gpu_timer.current;
	if(!frame)
	{
		return;
	}
	RendererGPUTimestamp(renderer, frame); // the last one
	renderer->context->End(frame->disjoint);
	frame->b_pending = true;
	renderer->gpu_timer.current = 0;
}

/** A frame the GPU has measured goes to the trace, in the clock of the CPU. How long things took is what the GPU says (with
 * what other programs took from it in between); when they began is not: D3D11 does not say how one clock goes with the other. The frame is put where the CPU began to send it,
 * or after the one before it if the GPU was still at that. */
internal_f void
RendererGPUFrameToTrace(renderer_gpu_timer_t *timer, renderer_gpu_frame_t *frame, u64 *times, u64 gpu_frequency)
{
	f64 scale = TraceCPUFrequencySoFar() / (f64)gpu_frequency;
	if(timer->last_session != frame->session)
	{
		timer->last_session = frame->session;
		timer->last_end = 0;
	}
	u64 begin = (frame->cpu_begin > timer->last_end) ? frame->cpu_begin : timer->last_end;
	u64 first = times[0];
	for(u32 idx = 0;
		idx < frame->time_count;
		++idx)
	{
		times[idx] = (times[idx] > first) ? (times[idx] - first) : 0;
	}
	for(u32 idx = 0;
		idx < frame->scope_count;
		++idx)
	{
		renderer_gpu_scope_times_t *scope = &frame->scopes[idx];
		trace_event_t event = {};
		event.begin = begin + (u64)((f64)times[scope->begin] * scale);
		event.end = begin + (u64)((f64)times[scope->end] * scale);
		event.depth = (u8)scope->depth;
		event.kind = TraceKind_Work;
		TraceAddEvent(TRACE_THREAD_GPU_ID, (char*)TRACE_THREAD_GPU, frame->session, scope->name, scope->text, event);
	}
	trace_event_t whole = {};
	whole.begin = begin;
	whole.end = begin + (u64)((f64)times[frame->time_count - 1] * scale);
	RendererGPUPublishFrame(&g_renderer, (f64)times[frame->time_count - 1] * 1000.0 / (f64)gpu_frequency); // the overlay's too
	whole.value = frame->frame_number;
	whole.kind = TraceKind_Frame;
	TraceAddEvent(TRACE_THREAD_GPU_ID, (char*)TRACE_THREAD_GPU, frame->session, TRACE_NAME("Frame"), whole);
	timer->last_end = whole.end;
}

/** Render thread, every frame: the frames the GPU has finished, the oldest first. Never waits. */
internal_f void
RendererGPUTimerRead(renderer_t *renderer)
{
	renderer_gpu_timer_t *timer = &renderer->gpu_timer;
	for(u32 step = 0;
		step < RENDERER_GPU_TIMER_FRAMES;
		++step)
	{
		renderer_gpu_frame_t *frame = &timer->frames[(timer->next + step) % RENDERER_GPU_TIMER_FRAMES];
		if(!frame->b_pending)
		{
			continue;
		}
		if(frame->session != g_trace.recording)
		{
			frame->b_pending = false; // of a recording that is over: nobody wants it
			continue;
		}

		D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint = {};
		u64 times[ArrayCount(frame->times)] = {};
		HRESULT hr = renderer->context->GetData(frame->disjoint, &disjoint, sizeof(disjoint), D3D11_ASYNC_GETDATA_DONOTFLUSH);
		for(u32 idx = 0;
			(hr == S_OK) && (idx < frame->time_count);
			++idx)
		{
			hr = renderer->context->GetData(frame->times[idx], &times[idx], sizeof(times[idx]), D3D11_ASYNC_GETDATA_DONOTFLUSH);
		}
		if(hr == S_FALSE)
		{
			return; // not yet, and the newer ones neither: the GPU works in order
		}
		frame->b_pending = false;
		if((hr == S_OK) && !disjoint.Disjoint && (disjoint.Frequency > 0))
		{
			RendererGPUFrameToTrace(timer, frame, times, disjoint.Frequency);
		}
	}
}

global_f void
RendererSetUIAtlas(u32 *pixels)
{
	struct set_ui_atlas_t
	{
		u32 *pixels; // frozen by UIAtlasUpload: alive and unchanged, safe to read from the render thread
	};

	command_t command = [](void *data)
	{
		set_ui_atlas_t *args = (set_ui_atlas_t*)data;
		renderer_t *renderer = &g_renderer;

		D3D11_TEXTURE2D_DESC desc = {};
		desc.Width = UI_ATLAS_WIDTH;
		desc.Height = UI_ATLAS_HEIGHT;
		desc.MipLevels = 1; // drawn 1:1 (glyphs) or as flat colour (white block): no mipmaps
		desc.ArraySize = 1;
		// _SRGB like every colour texture: the shader reads linear values. White stays white; alpha (the glyph
		// coverage) is never converted.
		desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		desc.SampleDesc.Count = 1;
		desc.Usage = D3D11_USAGE_IMMUTABLE;
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

		D3D11_SUBRESOURCE_DATA initial = {};
		initial.pSysMem = args->pixels;
		initial.SysMemPitch = UI_ATLAS_WIDTH * sizeof(u32);

		ID3D11Texture2D *texture = 0;
		ID3D11ShaderResourceView *srv = 0;
		if(SUCCEEDED(renderer->device->CreateTexture2D(&desc, &initial, &texture)))
		{
			renderer->device->CreateShaderResourceView(texture, 0, &srv);
			texture->Release(); // the view keeps it alive
		}
		if(!srv)
		{
			LOG(LogRenderer, Error, "RendererSetUIAtlas: could not make the texture, the UI will not be drawn");
			return;
		}

		RendererReleaseResource((IUnknown**)&renderer->ui_atlas_srv);
		renderer->ui_atlas_srv = srv;
	};

	set_ui_atlas_t args = {};
	args.pixels = pixels;
	RendererSendCommand(command, &args, sizeof(args));
}

global_f b32
RendererSetAddonMask(u32 shape, u8 *pixels, f32 half_size, volatile s32 *in_flight)
{
	struct set_addon_mask_t
	{
		u32 shape;
		f32 half_size;
		u8 *pixels;
		volatile s32 *in_flight;
	};

	command_t command = [](void *data)
	{
		set_addon_mask_t *args = (set_addon_mask_t*)data;
		renderer_t *renderer = &g_renderer;
		if(renderer->addon_masks_srv)
		{
			renderer->context->UpdateSubresource(renderer->addon_masks, args->shape - 1, 0, args->pixels, ADDON_MASK_SIZE, 0);
			renderer->addon_half_size[args->shape] = args->half_size;
		}
		PlatformAtomicExchange(args->in_flight, 0);
	};

	set_addon_mask_t args = {};
	args.shape = shape;
	args.half_size = half_size;
	args.pixels = pixels;
	args.in_flight = in_flight;
	return RendererSendCommand(command, &args, sizeof(args));
}

/** Render thread: rebuilds the back buffer for a new window client size. */
internal_f void
RendererResize(renderer_t *renderer, u32 width, u32 height)
{
	TRACE(RendererResize);
	// Minimized windows report 0x0, there is nothing to draw into, keep the old buffers.
	if(width == 0 || height == 0)
	{
		return;
	}
	
	if(width == renderer->view->backbuffer_width && height == renderer->view->backbuffer_height)
	{
		return;
	}
	
	RendererReleaseSizeDependentResources(renderer);
	
	// 0 buffers + UNKNOWN format = keep the ones the swap chain was created with.
	HRESULT hr = renderer->view->swap_chain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
	if(FAILED(hr))
	{
		LOG(LogRenderer, Error, "RendererResize: ResizeBuffers failed (0x%08lx)", (unsigned long)hr);
		return;
	}
	
	if(!RendererCreateSizeDependentResources(renderer, width, height))
	{
		LOG(LogRenderer, Error, "RendererResize: could not recreate the back buffer views");
	}
}

internal_f
struct renderer_device_desc_t
{
	char *name; // --device value
	D3D_DRIVER_TYPE driver_type;
};

/* WARP: Microsoft's D3D11 implemented in software (CPU). Slow, but the same image on every PC and driver, so the render
 * tests can compare against golden images. Keep the names in sync with the "device" choices in k_command_line_options. */
static const renderer_device_desc_t k_renderer_devices[] =
{
	{ "hardware", D3D_DRIVER_TYPE_HARDWARE },
	{ "warp",     D3D_DRIVER_TYPE_WARP     },
};

internal_f D3D_DRIVER_TYPE
RendererChooseDriverType()
{
	char *device = CommandLineGet("device");
	for(u32 idx = 0;
		idx < ArrayCount(k_renderer_devices);
		++idx)
	{
		if(cstr_compare(k_renderer_devices[idx].name, device))
		{
			return k_renderer_devices[idx].driver_type;
		}
	}
	LOG(LogRenderer, Warning, "Unknown device %s, using the GPU", device);
	return D3D_DRIVER_TYPE_HARDWARE;
}

/** Flip model swap chain (the modern one, Windows 10+): 2 buffers, while the GPU shows one we draw
 * into the other. The compositor uses our buffer directly instead of copying it, which is
 * faster and gives less latency. The old DISCARD (blit) model is deprecated. */
internal_f DXGI_SWAP_CHAIN_DESC
RendererSwapChainDesc(HWND window_handle, u32 width, u32 height)
{
	DXGI_SWAP_CHAIN_DESC desc = {};
	desc.BufferCount = 2;
	desc.BufferDesc.Width = width;
	desc.BufferDesc.Height = height;
	desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	desc.OutputWindow = window_handle;
	desc.SampleDesc.Count = 1; // flip model does not allow MSAA back buffers
	desc.Windowed = 1;
	desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
	return desc;
}

/** The window of the view is closing: its swap chain and its images go. */
internal_f void
RendererCloseView(renderer_t *renderer)
{
	RendererReleaseSizeDependentResources(renderer);
	RendererReleaseResource((IUnknown**)&renderer->view->swap_chain);
	*renderer->view = {};
	renderer->context->Flush(); // D3D11 releases later: the window is given back to the system in a few frames
}

/** From here the view shows this child window: its swap chain, made by whoever made the device, and the images of its size. */
internal_f b32
RendererOpenView(renderer_t *renderer, window_t *window, u32 width, u32 height)
{
	renderer->view->window = window;
	DXGI_SWAP_CHAIN_DESC desc = RendererSwapChainDesc(window->handle, width, height);
	IDXGIDevice *dxgi_device = 0;
	IDXGIAdapter *adapter = 0;
	IDXGIFactory *factory = 0;
	HRESULT hr = renderer->device->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgi_device);
	if(SUCCEEDED(hr))
	{
		hr = dxgi_device->GetAdapter(&adapter);
	}
	if(SUCCEEDED(hr))
	{
		hr = adapter->GetParent(__uuidof(IDXGIFactory), (void**)&factory);
	}
	if(SUCCEEDED(hr))
	{
		hr = factory->CreateSwapChain(renderer->device, &desc, &renderer->view->swap_chain);
	}
	RendererReleaseResource((IUnknown**)&factory);
	RendererReleaseResource((IUnknown**)&adapter);
	RendererReleaseResource((IUnknown**)&dxgi_device);
	if(FAILED(hr) || !RendererCreateSizeDependentResources(renderer, width, height))
	{
		LOG(LogRenderer, Error, "RendererOpenView: the window has nothing to be drawn into (0x%08lx)", (unsigned long)hr);
		return false;
	}
	return true;
}

bool RenderInitWindows(renderer_t *_renderer, renderer_init_params _params)
{
	DXGI_SWAP_CHAIN_DESC swap_chain_description = RendererSwapChainDesc(_params.window_handle, _params.width, _params.height);
	D3D_DRIVER_TYPE driver_type = RendererChooseDriverType();
	HRESULT hr = D3D11CreateDeviceAndSwapChain(
											   0, 
											   driver_type,
											   0,
											   0,
											   0,
											   0,
											   D3D11_SDK_VERSION,
											   &swap_chain_description,
											   &_renderer->view->swap_chain,
											   &_renderer->device,
											   0,
											   &_renderer->context
											   );
	
	// A PC without a GPU that knows D3D11 (a virtual machine, a remote desktop, no driver): in software, slow but it runs.
	if(FAILED(hr) && (driver_type != D3D_DRIVER_TYPE_WARP))
	{
		LOG(LogRenderer, Warning, "No GPU with D3D11 (0x%08lx): rendering in software (WARP)", (unsigned long)hr);
		hr = D3D11CreateDeviceAndSwapChain(0, D3D_DRIVER_TYPE_WARP, 0, 0, 0, 0, D3D11_SDK_VERSION, &swap_chain_description,
		                                   &_renderer->view->swap_chain, &_renderer->device, 0, &_renderer->context);
	}
	
	if(FAILED(hr))
	{
		LOG(LogRenderer, Error, "RenderInitWindows: no D3D11 device (0x%08lx)", (unsigned long)hr);
		return false;
	}
	
	// Rasterizer state for debugging faces.
	// Solid(normal)
	{
		D3D11_RASTERIZER_DESC rs = {};
		rs.FillMode = D3D11_FILL_SOLID;
		rs.CullMode = D3D11_CULL_NONE; 
		rs.DepthClipEnable = TRUE;
		
		_renderer->device->CreateRasterizerState(&rs, &_renderer->rs_solid);
	}
	
	// Wireframe (debug)
	{
		
		D3D11_RASTERIZER_DESC rs = {};
		rs.FillMode = D3D11_FILL_WIREFRAME;
		rs.CullMode = D3D11_CULL_NONE;
		rs.DepthClipEnable = TRUE;
		
		_renderer->device->CreateRasterizerState(&rs, &_renderer->rs_wireframe);
        
	}
	
	// Depth stencil for wireframe overlay
	{
		D3D11_DEPTH_STENCIL_DESC ds = {};
		ds.DepthEnable = TRUE;
		ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
		ds.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
		
		_renderer->device->CreateDepthStencilState(&ds, &_renderer->ds_wireframe_overlay);
	}
	
	
	// Back buffer view, scene image (MSAA + resolved), depth buffer and screenshot staging, all window sized.
	_renderer->msaa_samples = RendererChooseMSAASamples(_renderer->device);
	_renderer->screenshot_pending = false;
	if(!RendererCreateSizeDependentResources(_renderer, _params.width, _params.height))
	{
		LOG(LogRenderer, Error, "RenderInitWindows: could not create the window sized resources");
		return false;
	}

	if(!RendererCreateBlitResources(_renderer))
	{
		LOG(LogRenderer, Error, "RenderInitWindows: could not create the blit resources");
		return false;
	}

	if(!RendererCreateBloomResources(_renderer))
	{
		LOG(LogRenderer, Error, "RenderInitWindows: could not create the bloom resources");
		return false;
	}
	
	// Model-View-Projection
	D3D11_BUFFER_DESC constant_buffer_desc = {};
	constant_buffer_desc.Usage = D3D11_USAGE_DYNAMIC;
	constant_buffer_desc.ByteWidth = sizeof(constant_buffer_mvp);
	constant_buffer_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	constant_buffer_desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	
	_renderer->device->CreateBuffer(&constant_buffer_desc, 0, &_renderer->cb_mvp);	
	
	
	// Debug constant buffer for wireframe
	D3D11_BUFFER_DESC debug_desc = {};
	debug_desc.Usage = D3D11_USAGE_DYNAMIC;
	debug_desc.ByteWidth = sizeof(constant_buffer_debug);
	debug_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	debug_desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    
	_renderer->device->CreateBuffer(&debug_desc, 0, &_renderer->cb_debug);

	debug_desc.ByteWidth = sizeof(constant_buffer_lighting);
	_renderer->device->CreateBuffer(&debug_desc, 0, &_renderer->cb_lighting);
	
	
	
	ID3DBlob *vs_blob = RendererCompileShader("triangle_vs.hlsl", "vs_5_0");
	ID3DBlob *ps_blob = RendererCompileShader("triangle_ps.hlsl", "ps_5_0");
	if(!vs_blob || !ps_blob)
	{
		return false; // it says why; without them there is no world to draw
	}
	
	_renderer->device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), 0, &_renderer->vertex_shader);	
	_renderer->device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), 0, &_renderer->pixel_shader);
    
	// we use a input description to create an input layout
	// TODO: cache every input layout description and cache it???
	D3D11_INPUT_ELEMENT_DESC layout[] =
	{
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD",    0, DXGI_FORMAT_R32G32_FLOAT, 0, 28, D3D11_INPUT_PER_VERTEX_DATA, 0 },
	};
    
	_renderer->device->CreateInputLayout(
										 layout, 
										 3, 
										 vs_blob->GetBufferPointer(),
										 vs_blob->GetBufferSize(),
										 &_renderer->input_layout
										 );
	
	vs_blob->Release();
	ps_blob->Release();
	
	
	/* Samplers: how a shader reads a texture between its texels.
	 *
	 * World: linear filtering + mipmaps, the normal look of a 3D game. ANISOTROPIC is that same linear + mipmap
	 * filtering, but it takes extra samples along the direction a surface is tilted. The isometric camera
	 * sees the floor at a grazing angle, and plain linear would blur it a lot; x8 keeps it sharp.
	 * WRAP: uv outside 0..1 repeats the texture, so a floor can tile one texture many times.
	 *
	 * Sprites: POINT, every screen pixel takes exactly one texel, so pixel art stays crisp, no mipmaps.
	 * CLAMP: the border of a sprite never picks texels from the opposite side of the atlas. */
	{
		D3D11_SAMPLER_DESC samp = {};
		samp.Filter = D3D11_FILTER_ANISOTROPIC;
		samp.MaxAnisotropy = 8;
		samp.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
		samp.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
		samp.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
		samp.ComparisonFunc = D3D11_COMPARISON_NEVER;
		samp.MinLOD = 0;
		samp.MaxLOD = D3D11_FLOAT32_MAX;

		_renderer->device->CreateSamplerState(&samp, &_renderer->sampler_world);
	}

	{
		D3D11_SAMPLER_DESC samp = {};
		samp.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
		samp.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
		samp.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
		samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
		samp.ComparisonFunc = D3D11_COMPARISON_NEVER;
		samp.MinLOD = 0;
		samp.MaxLOD = 0; // always the full size one: the mipmaps (for the meshes) would blur pixel art

		_renderer->device->CreateSamplerState(&samp, &_renderer->sampler_sprite);
	}
	


	// Grid shaders
	{
		ID3DBlob *vs_blob = RendererCompileShader("grid_vs.hlsl", "vs_5_0");
		ID3DBlob *ps_blob = RendererCompileShader("grid_ps.hlsl", "ps_5_0");

		if(vs_blob)
		{
			_renderer->device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), 0, &_renderer->grid_vs);
			vs_blob->Release();
		}
		if(ps_blob)
		{
			_renderer->device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), 0, &_renderer->grid_ps);
			ps_blob->Release();
		}
	}

	// Alpha blend state for transparent grid
	{
		D3D11_BLEND_DESC blend = {};
		blend.RenderTarget[0].BlendEnable           = TRUE;
		blend.RenderTarget[0].SrcBlend              = D3D11_BLEND_SRC_ALPHA;
		blend.RenderTarget[0].DestBlend             = D3D11_BLEND_INV_SRC_ALPHA;
		blend.RenderTarget[0].BlendOp               = D3D11_BLEND_OP_ADD;
		blend.RenderTarget[0].SrcBlendAlpha         = D3D11_BLEND_ONE;
		blend.RenderTarget[0].DestBlendAlpha        = D3D11_BLEND_ZERO;
		blend.RenderTarget[0].BlendOpAlpha          = D3D11_BLEND_OP_ADD;
		blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		_renderer->device->CreateBlendState(&blend, &_renderer->bs_alpha);
	}

	// Grid constant buffer
	{
		D3D11_BUFFER_DESC desc = {};
		desc.Usage          = D3D11_USAGE_DYNAMIC;
		desc.ByteWidth      = sizeof(constant_buffer_grid);
		desc.BindFlags      = D3D11_BIND_CONSTANT_BUFFER;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
		_renderer->device->CreateBuffer(&desc, 0, &_renderer->cb_grid);
	}
	
	RendererCreateShadowResources(_renderer);
	RendererCreateAddonResources(_renderer);
	RendererCreateSpriteResources(_renderer);
	RendererCreateDebugDrawResources(_renderer);
	RendererCreateIdResources(_renderer);
	RendererGPUTimerInit(_renderer);
	RendererCreateUIResources(_renderer);

	return true;
}

global_f bool
RendererInitInternal(arena_t *render_arena)
{
	renderer_init_params params;
	params.window_handle = g_engine->main_window.handle;
	// The swap chain covers the client area (window minus title bar and borders), not the whole window,
	// otherwise Windows stretches the image to fit and pixels get blurry.
	WindowGetClientSize(&g_engine->main_window, &params.width, &params.height);
	
	g_renderer.memory = render_arena;
	g_renderer.view = &g_renderer.views[WINDOW_MAIN];
	g_renderer.view->window = &g_engine->main_window;
		
	return RenderInitWindows(&g_renderer, params);
}

/** Loads a PNG into a GPU texture. Render thread only (uses the immediate context to build the mipmaps).
 *
 * Mipmaps: smaller copies of the texture (1/2, 1/4, 1/8... down to 1x1). When a surface is far away or seen at
 * a grazing angle, many texels fall inside one screen pixel; without mipmaps the GPU picks one of them almost
 * at random and the texture shimmers and looks noisy. With mipmaps it reads the already averaged smaller copy.
 * World textures want them; pixel art sprites must stay sharp, so their sampler only reads the full size one.
 *
 * Returns 0 if the file cannot be loaded, the mesh is then drawn without texture. */
internal_f ID3D11ShaderResourceView*
RendererCreateTextureFromPNG(renderer_t *r, arena_t *scratch, char *path, u32 *out_width, u32 *out_height)
{
	TRACE(RendererCreateTextureFromPNG);
	image_t image = {};
	char *error = ImageReadPNG(scratch, path, &image);
	if(error)
	{
		LOG(LogRenderer, Error, "Texture %s: %s", path, error);
		return 0;
	}
	u32 width = image.width;
	u32 height = image.height;
	*out_width = width;
	*out_height = height;

	D3D11_TEXTURE2D_DESC desc = {};
	desc.Width = width;
	desc.Height = height;
	desc.ArraySize = 1;
	// PNGs are painted in sRGB: with an _SRGB format the GPU turns them into linear colour when sampling.
	desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	desc.SampleDesc.Count = 1;

	/* MipLevels 0 = the whole chain down to 1x1. The GPU builds the smaller levels itself (GenerateMips),
	 * which needs the texture to be a render target and DEFAULT usage. Only level 0 is uploaded. */
	desc.MipLevels = 0;
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
	desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;

	ID3D11Texture2D *texture = 0;
	if(FAILED(r->device->CreateTexture2D(&desc, 0, &texture)))
	{
		LOG(LogRenderer, Error, "Texture %s: could not create the GPU texture", path);
		return 0;
	}
	r->context->UpdateSubresource(texture, 0, 0, image.pixels, width * 4, 0); // RGBA8 = 4 bytes per pixel

	ID3D11ShaderResourceView *srv = 0;
	HRESULT hr = r->device->CreateShaderResourceView(texture, 0, &srv);
	texture->Release(); // the view keeps its own reference
	if(FAILED(hr))
	{
		LOG(LogRenderer, Error, "Texture %s: could not create the shader view", path);
		return 0;
	}

	r->context->GenerateMips(srv);

	return srv;
}

internal_f gpu_mesh_t
RendererCreateMeshFromasset(renderer_t *renderer, mesh_importer_data_t *importer_data)
{
	TRACE(RendererCreateMeshFromasset);
	SCRATCH_ARENA(renderer->memory);
	mesh_vertices_t mesh = MeshBuildVertices(temp_arena, importer_data);
	gpu_mesh_t result = {};
	if(mesh.index_count == 0)
	{
		return result;
	}

	D3D11_BUFFER_DESC desc = {};
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.ByteWidth = mesh.vertex_count * sizeof(gpu_vertex_t);
	desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	D3D11_SUBRESOURCE_DATA data = {};
	data.pSysMem = mesh.vertices;
	renderer->device->CreateBuffer(&desc, &data, &result.vertex_buffer);

	desc.ByteWidth = mesh.index_count * sizeof(u32);
	desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
	data.pSysMem = mesh.indexes;
	renderer->device->CreateBuffer(&desc, &data, &result.index_buffer);

	result.indexes_count = mesh.index_count;
	result.centre = mesh.centre;
	result.radius = mesh.radius;
	return result;
}

global_f void
RendererUnloadMesh(u32 mesh)
{
	// Release: D3D11 frees the memory once the GPU has finished the frames that still read it.
	command_t command = [](void *data)
	{
		gpu_mesh_t *gpu_mesh = &g_renderer.meshes[*(u32*)data];
		if(gpu_mesh->vertex_buffer)
		{
			gpu_mesh->vertex_buffer->Release();
		}
		if(gpu_mesh->index_buffer)
		{
			gpu_mesh->index_buffer->Release();
		}
		*gpu_mesh = {};
	};
	RendererSendCommand(command, &mesh, sizeof(mesh));
}

global_f void
RendererUnloadTexture(u32 texture)
{
	command_t command = [](void *data)
	{
		gpu_texture_t *gpu_texture = &g_renderer.textures[*(u32*)data];
		if(gpu_texture->srv)
		{
			gpu_texture->srv->Release();
		}
		*gpu_texture = {};
	};
	RendererSendCommand(command, &texture, sizeof(texture));
}

global_f void
RendererCreateTexture(u32 texture, name_t file)
{
	struct create_texture_t
	{
		u32 texture;
		name_t file; // string table: stays alive and unchanged, safe to read from the render thread
	};

	command_t command = [](void *data)
	{
		create_texture_t *args = (create_texture_t*)data;
		gpu_texture_t *gpu_texture = &g_renderer.textures[args->texture];
		SCRATCH_ARENA(g_renderer.memory);
		gpu_texture->srv = RendererCreateTextureFromPNG(&g_renderer, temp_arena, NameText(args->file),
		                                                &gpu_texture->width, &gpu_texture->height);
	};

	create_texture_t args = {};
	args.texture = texture;
	args.file = file;
	RendererSendCommand(command, &args, sizeof(args));
}

internal_f void
SetDebugColor(renderer_t* renderer, f32 r, f32 g, f32 b, f32 a, int use, f32 emissive, f32 wetness, u32 addon_count)
{
    D3D11_MAPPED_SUBRESOURCE mapped = {};
    renderer->context->Map(renderer->cb_debug, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
	
    constant_buffer_debug* cb = (constant_buffer_debug*)mapped.pData;
    cb->debugColor[0] = r;
    cb->debugColor[1] = g;
    cb->debugColor[2] = b;
    cb->debugColor[3] = a;
    cb->useDebugColor = use;
    cb->emissive = emissive;
    cb->wetness = wetness;
    cb->addon_count = addon_count;
	
    renderer->context->Unmap(renderer->cb_debug, 0);
}

internal_f void
RenderGPUMesh(renderer_t *renderer, gpu_mesh_t* mesh, gpu_texture_t *texture, transform_t *transform, mat4_t* projTview,
              b32 b_clip_under_ground)
{
	UINT stride = sizeof(gpu_vertex_t);
	UINT offset = 0;
	
	// Bind geometry
    renderer->context->IASetVertexBuffers(0, 1, &mesh->vertex_buffer, &stride, &offset);
    renderer->context->IASetIndexBuffer(mesh->index_buffer, DXGI_FORMAT_R32_UINT, 0);
	
    // Build world matrix from transform
    mat4_t world_matrix, vp, mvp;
    
	// Getting the transform matrix from local space to world space - 
	// (Column major) World = Transform * Rotation * Scale
    TransformToMatrix(&world_matrix, *transform);
	
    //(Column major) world_matrix(mvp) = (proj * view * world)
    Mat4Mul(&mvp, projTview, &world_matrix);
	
	//////////////////////
	/// Whenever we use the Map function, we basically get the GPU memory and do stuff with it, in this case we are passing the 
	/// model - view - projection matrix to the vertex shader, so in the vertex shader, we can use it in parallel for every vertex.
	/////////////////////
	
    // Upload constant buffer
    D3D11_MAPPED_SUBRESOURCE mapped = {};
    renderer->context->Map(renderer->cb_mvp, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
	
    constant_buffer_mvp* cb = (constant_buffer_mvp*)mapped.pData;
    bytes_copy(cb->mvp, mvp.d, sizeof(mvp.d));
    bytes_copy(cb->world, world_matrix.d, sizeof(world_matrix.d));
    cb->clip_under_ground = b_clip_under_ground ? 1.0f : 0.0f;
	
    renderer->context->Unmap(renderer->cb_mvp, 0);
	
	// Basically setting the params to the registers passed to the shader
    renderer->context->VSSetConstantBuffers(0, 1, &renderer->cb_mvp);
	renderer->context->PSSetConstantBuffers(1, 1, &renderer->cb_debug);
	renderer->context->PSSetShaderResources(0, 1, &texture->srv);
	renderer->context->PSSetSamplers(0, 1, &renderer->sampler_world);
	
    // Draw
	renderer->context->DrawIndexed(mesh->indexes_count, 0, 0);
	RendererCountDraw(renderer, mesh->indexes_count / 3);
}

internal_f void
BeginFrame(renderer_t *_renderer)
{	
	TRACE(BeginFrame);
	// The scene is drawn into our multisampled scene image, the back buffer is only touched by the blit.
	_renderer->context->OMSetRenderTargets(1, &_renderer->view->scene_msaa_rtv, _renderer->view->depth_view);

	D3D11_VIEWPORT vp = { };
	vp.Width = (FLOAT)_renderer->view->backbuffer_width;
	vp.Height = (FLOAT)_renderer->view->backbuffer_height;
	vp.MinDepth = 0.0f;
	vp.MaxDepth = 1.0f;
	_renderer->context->RSSetViewports(1, &vp);

	float clear_color[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	_renderer->context->ClearRenderTargetView(_renderer->view->scene_msaa_rtv, clear_color);
	
	_renderer->context->ClearDepthStencilView(
											  _renderer->view->depth_view,
											  D3D11_CLEAR_DEPTH,
											  1.0f,
											  0
											  );
	
	_renderer->context->IASetInputLayout(_renderer->input_layout);	
	_renderer->context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); // Treat the input as triagles	
    
	
	// Vertex shader
	_renderer->context->VSSetShader(_renderer->vertex_shader, 0, 0);
	
	// Pixel shader
	_renderer->context->PSSetShader(_renderer->pixel_shader, 0, 0);	
}



/** Copies the finished image to the back buffer. Same size: a 1:1 copy. */
internal_f void
BlitSceneToBackBuffer(renderer_t *renderer)
{
	TRACE(BlitSceneToBackBuffer);
	TRACE_GPU(Copy to window);
	ID3D11DeviceContext *context = renderer->context;

	// With the flip model Present() unbinds the back buffer, so it is bound again every frame.
	// No depth buffer: the blit is a plain copy.
	context->OMSetRenderTargets(1, &renderer->view->target_view, 0);

	// The fullscreen triangle covers every pixel, no clear needed.
	D3D11_VIEWPORT vp = {};
	vp.Width = (FLOAT)renderer->view->backbuffer_width;
	vp.Height = (FLOAT)renderer->view->backbuffer_height;
	vp.MinDepth = 0.0f;
	vp.MaxDepth = 1.0f;
	context->RSSetViewports(1, &vp);

	float blend_factor[4] = {};
	context->OMSetBlendState(0, blend_factor, 0xFFFFFFFF);
	context->OMSetDepthStencilState(0, 0);
	context->RSSetState(renderer->rs_solid);

	// No vertex buffer: the vertex shader builds the triangle from SV_VertexID.
	context->IASetInputLayout(0);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(renderer->blit_vs, 0, 0);
	context->PSSetShader(renderer->blit_ps, 0, 0);
	context->PSSetShaderResources(0, 1, &renderer->view->scene_resolved_srv);
	context->PSSetSamplers(0, 1, &renderer->sampler_point_clamp);

	context->Draw(3, 0);
	RendererCountDraw(renderer, 1);

	// Unbind the scene image: D3D11 does not allow a texture to be read and written at the same time,
	// and the resolve of the next frame writes into it.
	ID3D11ShaderResourceView *null_srv = 0;
	context->PSSetShaderResources(0, 1, &null_srv);
}

/** A UI list (ui_draw.h) on top of the resolved scene image, batch by batch with its scissor. Called once per list: the buffer is
 * mapped with DISCARD, so the second one gets fresh memory while the GPU still reads the first. */
internal_f void
RenderUI(renderer_t *renderer, ui_draw_list_t *list)
{
	TRACE(RenderUI);
	if((list->vertex_count == 0) || !renderer->ui_vs || !renderer->ui_ps || !renderer->ui_input_layout ||
	   !renderer->ui_vertex_buffer || !renderer->cb_ui || !renderer->ui_atlas_srv || !renderer->rs_ui ||
	   !renderer->view->scene_resolved_rtv)
	{
		return;
	}
	TRACE_GPU(UI);

	ID3D11DeviceContext *context = renderer->context;

	D3D11_MAPPED_SUBRESOURCE mapped = {};
	if(FAILED(context->Map(renderer->ui_vertex_buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
	{
		return;
	}
	bytes_copy(mapped.pData, list->vertices, sizeof(ui_vertex_t) * list->vertex_count);
	context->Unmap(renderer->ui_vertex_buffer, 0);

	f32 width = (f32)renderer->view->backbuffer_width;
	f32 height = (f32)renderer->view->backbuffer_height;
	if(SUCCEEDED(context->Map(renderer->cb_ui, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
	{
		constant_buffer_ui *cb = (constant_buffer_ui*)mapped.pData;
		cb->screen_size[0] = width;
		cb->screen_size[1] = height;
		context->Unmap(renderer->cb_ui, 0);
	}

	D3D11_VIEWPORT viewport = {};
	viewport.Width = width;
	viewport.Height = height;
	viewport.MaxDepth = 1.0f;
	context->RSSetViewports(1, &viewport);
	context->OMSetRenderTargets(1, &renderer->view->scene_resolved_rtv, 0);

	float blend_factor[4] = {};
	context->OMSetBlendState(renderer->bs_alpha, blend_factor, 0xFFFFFFFF);
	context->OMSetDepthStencilState(renderer->ds_no_depth, 0);
	context->RSSetState(renderer->rs_ui);

	UINT stride = sizeof(ui_vertex_t);
	UINT offset = 0;
	context->IASetInputLayout(renderer->ui_input_layout);
	context->IASetVertexBuffers(0, 1, &renderer->ui_vertex_buffer, &stride, &offset);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(renderer->ui_vs, 0, 0);
	context->VSSetConstantBuffers(0, 1, &renderer->cb_ui);
	context->PSSetShader(renderer->ui_ps, 0, 0);
	context->PSSetSamplers(0, 1, &renderer->sampler_sprite); // point: pixel art font
	ID3D11ShaderResourceView *bound = 0;

	for(u32 batch_idx = 0;
		batch_idx < list->batch_count;
		++batch_idx)
	{
		ui_draw_batch_t *batch = &list->batches[batch_idx];
		if(batch->vertex_count == 0)
		{
			continue;
		}

		// Clip rectangle -> whole pixels inside the image. Fractions round outwards: never cut a pixel the UI
		// meant to show. Empty after clamping = nothing of it is on screen.
		f32 x0 = (batch->clip.x0 > 0.0f) ? batch->clip.x0 : 0.0f;
		f32 y0 = (batch->clip.y0 > 0.0f) ? batch->clip.y0 : 0.0f;
		f32 x1 = (batch->clip.x1 < width) ? batch->clip.x1 : width;
		f32 y1 = (batch->clip.y1 < height) ? batch->clip.y1 : height;
		if((x1 <= x0) || (y1 <= y0))
		{
			continue;
		}
		D3D11_RECT scissor = {};
		scissor.left   = (LONG)x0;
		scissor.top    = (LONG)y0;
		scissor.right  = (LONG)x1 + (((f32)(LONG)x1 < x1) ? 1 : 0);
		scissor.bottom = (LONG)y1 + (((f32)(LONG)y1 < y1) ? 1 : 0);
		context->RSSetScissorRects(1, &scissor);

		ID3D11ShaderResourceView *texture = renderer->ui_atlas_srv;
		if(batch->texture != 0)
		{
			texture = (batch->texture < ASSET_MANAGER_MAX_TEXTURES) ? renderer->textures[batch->texture].srv : 0;
		}
		if(!texture)
		{
			continue; // an image that could not be loaded (it is in the log)
		}
		if(texture != bound)
		{
			context->PSSetShaderResources(0, 1, &texture);
			bound = texture;
		}

		context->Draw(batch->vertex_count, batch->first_vertex);
		RendererCountDraw(renderer, batch->vertex_count / 3);
	}

	ID3D11ShaderResourceView *null_srv = 0;
	context->PSSetShaderResources(0, 1, &null_srv); // the blit reads scene_resolved: it cannot stay bound as target
	ID3D11RenderTargetView *null_rtv = 0;
	context->OMSetRenderTargets(1, &null_rtv, 0);
	context->OMSetBlendState(0, blend_factor, 0xFFFFFFFF);
	context->OMSetDepthStencilState(0, 0);
	context->RSSetState(0);
}

/** Render thread: a fullscreen triangle into `target` (width x height) with a shader of the glow (bloom_ps.hlsl,
 * compose_ps.hlsl), reading `source` (its size in source_width x source_height) and, if there is one, `bloom`. */
internal_f void
RenderBloomPass(renderer_t *renderer, ID3D11PixelShader *shader, u32 mode, ID3D11RenderTargetView *target, u32 width,
                u32 height, ID3D11ShaderResourceView *source, u32 source_width, u32 source_height,
                ID3D11ShaderResourceView *bloom)
{
	ID3D11DeviceContext *context = renderer->context;
	D3D11_MAPPED_SUBRESOURCE mapped = {};
	if(SUCCEEDED(context->Map(renderer->cb_bloom, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
	{
		constant_buffer_bloom *cb = (constant_buffer_bloom*)mapped.pData;
		cb->texel[0] = 1.0f / (f32)source_width;
		cb->texel[1] = 1.0f / (f32)source_height;
		cb->mode = (s32)mode;
		cb->strength = RENDERER_BLOOM_STRENGTH;
		context->Unmap(renderer->cb_bloom, 0);
	}

	// What was read by the pass before is written by this one: an image cannot be both at once.
	ID3D11ShaderResourceView *null_srvs[2] = {};
	context->PSSetShaderResources(0, 2, null_srvs);
	context->OMSetRenderTargets(1, &target, 0);

	D3D11_VIEWPORT viewport = {};
	viewport.Width = (FLOAT)width;
	viewport.Height = (FLOAT)height;
	viewport.MaxDepth = 1.0f;
	context->RSSetViewports(1, &viewport);

	ID3D11ShaderResourceView *srvs[2] = { source, bloom };
	context->PSSetShader(shader, 0, 0);
	context->PSSetShaderResources(0, 2, srvs);
	context->PSSetConstantBuffers(0, 1, &renderer->cb_bloom);
	context->Draw(3, 0);
	RendererCountDraw(renderer, 1);
}

/** Render thread: the HDR scene and its glow -> the finished image (scene_resolved). */
internal_f void
RenderBloomAndCompose(renderer_t *renderer)
{
	TRACE(RenderBloomAndCompose);
	TRACE_GPU(Bloom);
	ID3D11DeviceContext *context = renderer->context;
	float blend_factor[4] = {};
	context->OMSetBlendState(0, blend_factor, 0xFFFFFFFF);
	context->OMSetDepthStencilState(renderer->ds_no_depth, 0);
	context->RSSetState(renderer->rs_solid);
	context->IASetInputLayout(0);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(renderer->blit_vs, 0, 0);
	context->PSSetSamplers(0, 1, &renderer->sampler_linear_clamp);

	// Down: each level from the one before, the first from the scene.
	renderer_bloom_level_t *levels = renderer->view->bloom;
	RenderBloomPass(renderer, renderer->bloom_ps, BloomMode_Bright, levels[0].rtv, levels[0].width, levels[0].height,
	                renderer->view->scene_hdr_srv, renderer->view->backbuffer_width, renderer->view->backbuffer_height, 0);
	for(u32 idx = 1;
		idx < RENDERER_BLOOM_LEVELS;
		++idx)
	{
		RenderBloomPass(renderer, renderer->bloom_ps, BloomMode_Down, levels[idx].rtv, levels[idx].width, levels[idx].height,
		                levels[idx - 1].srv, levels[idx - 1].width, levels[idx - 1].height, 0);
	}

	// Up: each level added to the bigger one.
	context->OMSetBlendState(renderer->bs_add, blend_factor, 0xFFFFFFFF);
	for(u32 idx = RENDERER_BLOOM_LEVELS - 1;
		idx > 0;
		--idx)
	{
		RenderBloomPass(renderer, renderer->bloom_ps, BloomMode_Up, levels[idx - 1].rtv, levels[idx - 1].width,
		                levels[idx - 1].height, levels[idx].srv, levels[idx].width, levels[idx].height, 0);
	}
	context->OMSetBlendState(0, blend_factor, 0xFFFFFFFF);

	RenderBloomPass(renderer, renderer->compose_ps, 0, renderer->view->scene_resolved_rtv, renderer->view->backbuffer_width,
	                renderer->view->backbuffer_height, renderer->view->scene_hdr_srv, renderer->view->backbuffer_width,
	                renderer->view->backbuffer_height, levels[0].srv);

	ID3D11ShaderResourceView *null_srvs[2] = {};
	context->PSSetShaderResources(0, 2, null_srvs);
	ID3D11RenderTargetView *null_rtv = 0;
	context->OMSetRenderTargets(1, &null_rtv, 0);
	context->OMSetDepthStencilState(0, 0);
}

/** Render thread: what the scene of the view becomes. Resolve and glow. */
internal_f void
RenderFinishedScene(renderer_t *renderer)
{
	/* Resolve: average the 4 MSAA samples of every pixel into the 1 sample HDR image, the only one shaders can read.
	 * Then its glow, and all of it into the finished image (0..1). */
	{
		TRACE_GPU(Resolve MSAA);
		renderer->context->ResolveSubresource(renderer->view->scene_hdr, 0, renderer->view->scene_msaa, 0, RENDERER_HDR_FORMAT);
	}
	RenderBloomAndCompose(renderer);
}

/** Render thread, a view with no scene in it: black, for its UI. */
internal_f void
RenderNoScene(renderer_t *renderer)
{
	float clear_color[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	renderer->context->ClearRenderTargetView(renderer->view->scene_resolved_rtv, clear_color);
}

/** Render thread, the view's finished image: the UI on it, straight on the 1-sample image: no MSAA averaging on text, and the screenshot
 * has it. The game's first: the editor's panels and the engine's overlay go on top of it. */
internal_f void
RenderViewUI(renderer_t *renderer, frame_data_t *frame)
{
	RenderUI(renderer, &frame->game_ui_draw);
	RenderUI(renderer, &frame->ui_draw);
}

/** Render thread: the end of the frame, with every view drawn. The screenshot (of one of them), the copy of each one to its window, and all
 * of them shown. */
internal_f void
EndFrame(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(EndFrame);
	if(renderer->screenshot_pending)
	{
		renderer->view = RendererScreenshotView(renderer);
		RendererCaptureScreenshot(renderer);
		renderer->view = &renderer->views[WINDOW_MAIN];
	}

	for(u32 idx = 0;
		idx < WINDOWS_MAX;
		++idx)
	{
		if(renderer->views[idx].window)
		{
			renderer->view = &renderer->views[idx];
			BlitSceneToBackBuffer(renderer);
		}
	}
	renderer->view = &renderer->views[WINDOW_MAIN];
	RendererGPUFrameEnd(renderer);
	RendererGPUWholeFrameEnd(renderer);
	RendererTraceCounters(renderer);
	{
		// Until the screen is ready for another image: the GPU still drawing the last ones is in here too. Only the main one waits for it,
		// the last: the children are shown at once.
		TRACE_WAIT(Present);
		f64 wait_begin = PlatformNow();
		for(u32 idx = 1;
			idx < WINDOWS_MAX;
			++idx)
		{
			if(renderer->views[idx].window)
			{
				renderer->views[idx].swap_chain->Present(0, 0);
			}
		}
		renderer->view->swap_chain->Present(frame->b_vsync ? 1 : 0, 0);
		renderer->frame_wait_ms = (f32)(PlatformNow() - wait_begin);
	}
}


internal_f void
RenderGrid(renderer_t *renderer, camera_t *camera, mat4_t *vp)
{
	TRACE(RenderGrid);
	if (!renderer->grid_vs || !renderer->grid_ps) 
	{
		return;
	}

	TRACE_GPU(Grid);
	mat4_t inv_vp;
	Mat4Inverse(&inv_vp, vp);

	D3D11_MAPPED_SUBRESOURCE mapped = {};
	renderer->context->Map(renderer->cb_grid, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
	constant_buffer_grid *cb = (constant_buffer_grid*)mapped.pData;
	bytes_copy(cb->inv_vp, inv_vp.d, sizeof(inv_vp.d));
	bytes_copy(cb->vp,     vp->d,    sizeof(vp->d));
	cb->cam_pos[0] = camera->position.x;
	cb->cam_pos[1] = camera->position.y;
	cb->cam_pos[2] = camera->position.z;
	cb->cam_pos[3] = 0.0f;
	cb->cam_target[0] = camera->target.x;
	cb->cam_target[1] = camera->target.y;
	cb->cam_target[2] = camera->target.z;
	cb->cam_target[3] = 0.0f;
	renderer->context->Unmap(renderer->cb_grid, 0);

	float blend_factor[4] = {};
	renderer->context->OMSetBlendState(renderer->bs_alpha, blend_factor, 0xFFFFFFFF);
	renderer->context->RSSetState(renderer->rs_solid);
	renderer->context->OMSetDepthStencilState(nullptr, 0);
	renderer->context->IASetInputLayout(nullptr);
	renderer->context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
	renderer->context->VSSetShader(renderer->grid_vs, 0, 0);
	renderer->context->PSSetShader(renderer->grid_ps, 0, 0);
	renderer->context->PSSetConstantBuffers(0, 1, &renderer->cb_grid);

	renderer->context->Draw(4, 0);
	RendererCountDraw(renderer, 2);

	renderer->context->OMSetBlendState(nullptr, blend_factor, 0xFFFFFFFF);
}

/** ID buffer pass: the entity id the next draws write (pixel shaders read it from register b2). */
internal_f void
RendererSetDrawEntityId(renderer_t *renderer, u32 entity_id)
{
	D3D11_MAPPED_SUBRESOURCE mapped = {};
	if(SUCCEEDED(renderer->context->Map(renderer->cb_id, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
	{
		constant_buffer_id *cb = (constant_buffer_id*)mapped.pData;
		cb->entity_id = entity_id;
		renderer->context->Unmap(renderer->cb_id, 0);
	}
	renderer->context->PSSetConstantBuffers(2, 1, &renderer->cb_id);
}

/** One mesh in a face of a shadow map: only the depth, so no texture, light or anything else a pixel would read. */
internal_f void
RenderShadowCaster(renderer_t *renderer, renderer_shadow_caster_t *caster, mat4_t *view_projection)
{
	ID3D11DeviceContext *context = renderer->context;
	gpu_mesh_t *mesh = caster->mesh;
	mat4_t mvp;
	Mat4Mul(&mvp, view_projection, &caster->world);
	D3D11_MAPPED_SUBRESOURCE mapped = {};
	if(FAILED(context->Map(renderer->cb_mvp, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
	{
		return;
	}
	constant_buffer_mvp *cb = (constant_buffer_mvp*)mapped.pData;
	bytes_copy(cb->mvp, mvp.d, sizeof(mvp.d)); // the rest is not read (id_vs.hlsl)
	context->Unmap(renderer->cb_mvp, 0);

	UINT stride = sizeof(gpu_vertex_t);
	UINT offset = 0;
	context->IASetVertexBuffers(0, 1, &mesh->vertex_buffer, &stride, &offset);
	context->IASetIndexBuffer(mesh->index_buffer, DXGI_FORMAT_R32_UINT, 0);
	context->DrawIndexed(mesh->indexes_count, 0, 0);
	RendererCountDraw(renderer, mesh->indexes_count / 3);
}

/** Render thread, before the scene: what each light with shadows sees in each direction, only the depth. The isolated view
 * (editor) has no lights, so no shadows. */
internal_f void
RenderShadowMaps(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(RenderShadowMaps);
	TRACE_GPU(Shadow maps);
	ID3D11DeviceContext *context = renderer->context;
	renderer->shadow_light_count = 0;
	if((frame->isolated_entity_id == ENTITY_ID_NONE) && renderer->id_vs)
	{
		RendererChooseShadowLights(renderer, renderer->shadow_srv != 0);
	}

	// They were being read until the end of the last frame: an image cannot be read and written at once.
	ID3D11ShaderResourceView *null_srv = 0;
	context->PSSetShaderResources(3, 1, &null_srv);
	context->VSSetShaderResources(3, 1, &null_srv);

	if(renderer->shadow_light_count > 0)
	{
		D3D11_VIEWPORT viewport = {};
		viewport.Width = (FLOAT)RENDERER_SHADOW_SIZE;
		viewport.Height = (FLOAT)RENDERER_SHADOW_SIZE;
		viewport.MaxDepth = 1.0f;
		context->RSSetViewports(1, &viewport);
		context->RSSetState(renderer->rs_solid);
		context->OMSetDepthStencilState(0, 0);
		context->IASetInputLayout(renderer->input_layout);
		context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		context->VSSetShader(renderer->id_vs, 0, 0); // only the position
		context->PSSetShader(0, 0, 0);
		context->VSSetConstantBuffers(0, 1, &renderer->cb_mvp);
	}

	SCRATCH_ARENA(renderer->memory);
	u32 caster_count = 0;
	renderer_shadow_caster_t *casters = (renderer->shadow_light_count > 0) ? RendererFindShadowCasters(temp_arena, renderer, &caster_count) : 0;
	for(u32 shadow = 0;
		shadow < renderer->shadow_light_count;
		++shadow)
	{
		light_proxy_t *light = renderer->shadow_lights[shadow];
		f32 radius = light->light.radius;
		mat4_t projection;
		Mat4PerspectiveLH(&projection, 3.14159265f * 0.5f, 1.0f, radius * LIGHT_SHADOW_NEAR_SHARE, radius);

		for(u32 face = 0;
			face < LIGHT_SHADOW_FACES;
			++face)
		{
			ID3D11DepthStencilView *dsv = renderer->shadow_dsv[shadow * LIGHT_SHADOW_FACES + face];
			context->OMSetRenderTargets(0, 0, dsv);
			context->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);

			vec3_t at = {};
			vec3_t up = {};
			LightShadowFace(face, &at, &up);
			Vec3Add(light->position, at, &at);
			mat4_t view;
			mat4_t view_projection;
			Mat4LookAtLH(&view, light->position, at, up);
			Mat4Mul(&view_projection, &projection, &view);

			for(u32 idx = 0;
				idx < caster_count;
				++idx)
			{
				renderer_shadow_caster_t *caster = &casters[idx];
				if(LightShadowFaceSees(face, light->position, radius, caster->centre, caster->radius))
				{
					RenderShadowCaster(renderer, caster, &view_projection);
				}
			}
		}
	}

	context->OMSetRenderTargets(0, 0, 0);
	context->PSSetShaderResources(3, 1, &renderer->shadow_srv);
	context->VSSetShaderResources(3, 1, &renderer->shadow_srv);
	context->PSSetSamplers(3, 1, &renderer->sampler_shadow);
	context->VSSetSamplers(3, 1, &renderer->sampler_shadow);
}

/** Render thread: the light of this frame, for the meshes (RendererFillLighting). */
internal_f void
RendererSetLighting(renderer_t *renderer, frame_data_t *frame, camera_t *camera)
{
	TRACE(RendererSetLighting);
	D3D11_MAPPED_SUBRESOURCE mapped = {};
	if(FAILED(renderer->context->Map(renderer->cb_lighting, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
	{
		return;
	}
	RendererFillLighting(renderer, frame, camera, (constant_buffer_lighting*)mapped.pData);
	renderer->context->Unmap(renderer->cb_lighting, 0);
	renderer->context->PSSetConstantBuffers(3, 1, &renderer->cb_lighting);
}

/** Render thread: what is painted on this entity, for its next draws (register b4). Returns how many addons. */
internal_f u32
RendererSetAddons(renderer_t *renderer, u32 entity_id)
{
	constant_buffer_addons addons = {};
	u32 count = 0;
	for(u32 idx = 0;
		(entity_id != ENTITY_ID_NONE) && (idx < g_scene->current_addon_proxies) && (count < ADDONS_PER_ACTOR);
		++idx)
	{
		addon_proxy_t *proxy = &g_scene->addon_proxies[idx];
		if(!proxy->b_in_use || (proxy->entity_id != entity_id) || !(renderer->addon_half_size[proxy->shape] > 0.0f))
		{
			continue;
		}
		constant_buffer_addon *addon = &addons.addons[count++];
		bytes_copy(addon->row_x, proxy->row_x, sizeof(addon->row_x));
		bytes_copy(addon->row_z, proxy->row_z, sizeof(addon->row_z));
		addon->half_size = renderer->addon_half_size[proxy->shape];
		addon->strength = proxy->strength;
		addon->effect = proxy->effect;
		addon->mask = proxy->shape - 1;
	}
	if(count == 0)
	{
		return 0;
	}

	D3D11_MAPPED_SUBRESOURCE mapped = {};
	if(FAILED(renderer->context->Map(renderer->cb_addons, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
	{
		return 0;
	}
	bytes_copy(mapped.pData, &addons, sizeof(addons));
	renderer->context->Unmap(renderer->cb_addons, 0);
	renderer->context->PSSetConstantBuffers(4, 1, &renderer->cb_addons);
	renderer->context->PSSetShaderResources(4, 1, &renderer->addon_masks_srv);
	renderer->context->PSSetSamplers(1, 1, &renderer->sampler_linear_clamp);
	return count;
}

/** Draws the scene seen from camera (the copy of this frame, never the live engine camera).
 * pass: DrawPass_Ids, the caller has set the id shaders: every mesh writes its entity id instead of its colour, and the
 * wireframe overlay (a look, not a shape) is skipped. Same geometry and matrices as on the screen.
 * DrawPass_Reflection: upside down, only what is over the ground.
 * only_entity_id: ENTITY_ID_NONE = every mesh; otherwise only that entity's (the selection pass, with the ids). */
internal_f void
RenderMeshes(renderer_t *renderer, camera_t *camera, enum_draw_pass pass, u32 only_entity_id)
{
	TRACE(RenderMeshes);
	TRACE_GPU(Meshes);
	f32 aspect = (f32)renderer->view->backbuffer_width / (f32)renderer->view->backbuffer_height;
	
	mat4_t projTview;
	b32 b_reflection = (pass == DrawPass_Reflection);
	if(b_reflection)
	{
		CameraComputeReflectedViewProjection(camera, aspect, &projTview);
	}
	else
	{
		CameraComputeViewProjection(camera, aspect, &projTview);
	}

	// In slot order (creation order while nothing is destroyed); free slots are skipped.
	for(u32 slot = 0;
		slot < g_scene->current_scene_proxies;
		++slot)
	{
		scene_proxy_t *proxy = &g_scene->scene_proxies[slot];
		if(!proxy->b_in_use)
		{
			continue;
		}
		gpu_mesh_t *mesh = &renderer->meshes[proxy->mesh];
		gpu_texture_t *texture = &renderer->textures[proxy->texture];
		transform_t transform = proxy->transform;
		u32 mesh_flags = proxy->render_flags;
		if(!RendererIsEntityInView(proxy->entity_id, only_entity_id))
		{
			continue;
		}

		if(pass == DrawPass_Ids)
		{
			// A mesh without an entity still writes depth (and 0): it hides what is behind it, it just cannot be picked.
			RendererSetDrawEntityId(renderer, proxy->entity_id);
			renderer->context->RSSetState(renderer->rs_solid);
			renderer->context->OMSetDepthStencilState(nullptr, 0);
			RenderGPUMesh(renderer, mesh, texture, &transform, &projTview, b_reflection);
			continue;
		}

		// SOLID PASS
		renderer->context->RSSetState(renderer->rs_solid);
		renderer->context->OMSetDepthStencilState(nullptr, 0);
		u32 addon_count = RendererSetAddons(renderer, proxy->entity_id);
		SetDebugColor(renderer, 0, 0, 0, 0, 0, proxy->emissive, renderer->b_reflection ? proxy->wetness : 0.0f, addon_count); // its texture, lit
		RenderGPUMesh(renderer, mesh, texture, &transform, &projTview, b_reflection);

		// WIREFRAME PASS
		if(HasFlag(mesh_flags, RendererFlag_WireFrame) && !b_reflection)
		{
			renderer->context->RSSetState(renderer->rs_wireframe);
			renderer->context->OMSetDepthStencilState(renderer->ds_wireframe_overlay, 0);
			SetDebugColor(renderer, 0, 0, 0, 1, 1, 0, 0, 0); // white
			RenderGPUMesh(renderer, mesh, texture, &transform, &projTview, b_reflection);
		}

		renderer->context->OMSetDepthStencilState(nullptr, 0);
	}
}


/** Draws the sprites (sprite_component_t). After the meshes, with depth test and depth write on like a solid object:
 * the alpha cut in the pixel shader means there is nothing half transparent to sort.
 * pass, only_entity_id: as in RenderMeshes. With the ids each sprite writes its own (same quad, same alpha cut). */
internal_f void
RenderSprites(renderer_t *renderer, frame_data_t *frame, enum_draw_pass pass, u32 only_entity_id)
{
	TRACE(RenderSprites);
	b32 b_ids = (pass == DrawPass_Ids);
	b32 b_reflection = (pass == DrawPass_Reflection);
	if(!renderer->sprite_vs || !renderer->sprite_ps || !renderer->cb_sprite || (g_scene->current_sprite_proxies == 0))
	{
		return;
	}
	TRACE_GPU(Sprites);

	f32 aspect = (f32)renderer->view->backbuffer_width / (f32)renderer->view->backbuffer_height;
	mat4_t view_projection;
	camera_t camera = frame->camera; // the one they are moved towards (SPRITE_DEPTH_BIAS)
	if(b_reflection)
	{
		CameraComputeReflectedViewProjection(&frame->camera, aspect, &view_projection);
		camera = CameraReflected(&frame->camera);
	}
	else
	{
		CameraComputeViewProjection(&frame->camera, aspect, &view_projection);
	}

	renderer->context->RSSetState(renderer->rs_solid); // no culling, the quad can be seen from both sides
	renderer->context->OMSetDepthStencilState(nullptr, 0); // default: depth test + depth write
	renderer->context->IASetInputLayout(nullptr);
	renderer->context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
	renderer->context->VSSetShader(renderer->sprite_vs, 0, 0);
	renderer->context->PSSetShader(b_ids ? renderer->sprite_id_ps : renderer->sprite_ps, 0, 0);
	renderer->context->VSSetConstantBuffers(0, 1, &renderer->cb_sprite);
	renderer->context->PSSetSamplers(0, 1, &renderer->sampler_sprite);

	for(u32 idx = 0;
		idx < g_scene->current_sprite_proxies;
		++idx)
	{
		sprite_proxy_t *sprite = &g_scene->sprite_proxies[idx];
		if(!sprite->b_in_use)
		{
			continue;
		}
		gpu_texture_t *texture = &renderer->textures[sprite->texture];
		if(!texture->srv)
		{
			continue;
		}
		if(!RendererIsEntityInView(sprite->entity_id, only_entity_id))
		{
			continue;
		}

		renderer->context->PSSetShaderResources(0, 1, &texture->srv);
		if(b_ids)
		{
			RendererSetDrawEntityId(renderer, sprite->entity_id);
		}
		// One drawing of a sheet, or the whole picture. The width comes from the drawing: a sheet is as wide as all of them.
		animation_cell_t cell = sprite->cell;
		if(cell.width == 0)
		{
			cell = { 0, 0, texture->width, texture->height };
		}
		f32 width = CameraBillboardWidth(&camera, sprite->height, cell.width, cell.height);
		billboard_quad_t quad = CameraComputeBillboard(&camera, sprite->feet, width, sprite->height, SPRITE_DEPTH_BIAS);

		D3D11_MAPPED_SUBRESOURCE mapped = {};
		renderer->context->Map(renderer->cb_sprite, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
		constant_buffer_sprite *cb = (constant_buffer_sprite*)mapped.pData;
		bytes_copy(cb->view_projection, view_projection.d, sizeof(view_projection.d));
		for(u32 corner = 0;
			corner < enum_billboard_corner_num;
			++corner)
		{
			cb->corners[corner][0] = quad.corners[corner].x;
			cb->corners[corner][1] = quad.corners[corner].y;
			cb->corners[corner][2] = quad.corners[corner].z;
			cb->corners[corner][3] = 1.0f;
		}
		vec3_t light = RendererSpriteLight(renderer, frame, sprite, cb);
		cb->light[0] = light.x;
		cb->light[1] = light.y;
		cb->light[2] = light.z;
		cb->light[3] = 1.0f;
		cb->clip_under_ground = b_reflection ? 1.0f : 0.0f;
		f32 texel_u = 1.0f / (f32)texture->width;
		f32 texel_v = 1.0f / (f32)texture->height;
		cb->uv[0] = (f32)cell.x * texel_u;
		cb->uv[1] = (f32)cell.y * texel_v;
		cb->uv[2] = (f32)(cell.x + cell.width) * texel_u;
		cb->uv[3] = (f32)(cell.y + cell.height) * texel_v;
		cb->uv_limits[0] = cb->uv[0] + texel_u * 0.5f;
		cb->uv_limits[1] = cb->uv[1] + texel_v * 0.5f;
		cb->uv_limits[2] = cb->uv[2] - texel_u * 0.5f;
		cb->uv_limits[3] = cb->uv[3] - texel_v * 0.5f;
		if(sprite->b_mirrored)
		{
			// The quad's left reads the right of the drawing. uv_limits stays: it is where it may read, not in which order.
			f32 left = cb->uv[0];
			cb->uv[0] = cb->uv[2];
			cb->uv[2] = left;
		}
		renderer->context->Unmap(renderer->cb_sprite, 0);

		renderer->context->Draw(enum_billboard_corner_num, 0);
		RendererCountDraw(renderer, enum_billboard_corner_num - 2);
	}
}

/** A list of debug shapes (debug_draw.h) into the image bound now, with that depth state. b_ids: ID buffer pass, shapes write
 * their pick id (0 = not pickable, discarded), no blending. */
internal_f void
RenderDebugList(renderer_t *renderer, frame_data_t *frame, debug_draw_list_t *list, b32 b_ids, ID3D11DepthStencilState *depth_state)
{
	if((list->vertex_count == 0) || !renderer->debug_vs || !renderer->debug_ps || !renderer->debug_input_layout ||
	   !renderer->debug_vertex_buffer || !renderer->cb_debug_draw || !depth_state)
	{
		return;
	}

	ID3D11DeviceContext *context = renderer->context;

	D3D11_MAPPED_SUBRESOURCE mapped = {};
	if(FAILED(context->Map(renderer->debug_vertex_buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
	{
		return;
	}
	bytes_copy(mapped.pData, list->vertices, sizeof(debug_vertex_t) * list->vertex_count);
	context->Unmap(renderer->debug_vertex_buffer, 0);

	f32 aspect = (f32)renderer->view->backbuffer_width / (f32)renderer->view->backbuffer_height;
	mat4_t view_projection;
	CameraComputeViewProjection(&frame->camera, aspect, &view_projection);
	if(SUCCEEDED(context->Map(renderer->cb_debug_draw, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
	{
		constant_buffer_debug_draw *cb = (constant_buffer_debug_draw*)mapped.pData;
		bytes_copy(cb->view_projection, view_projection.d, sizeof(view_projection.d));
		context->Unmap(renderer->cb_debug_draw, 0);
	}

	float blend_factor[4] = {};
	context->OMSetBlendState(b_ids ? 0 : renderer->bs_alpha, blend_factor, 0xFFFFFFFF); // integers cannot be blended
	context->OMSetDepthStencilState(depth_state, 0);
	context->RSSetState(renderer->rs_solid); // no culling: the triangles face either way

	UINT stride = sizeof(debug_vertex_t);
	UINT offset = 0;
	context->IASetInputLayout(renderer->debug_input_layout);
	context->IASetVertexBuffers(0, 1, &renderer->debug_vertex_buffer, &stride, &offset);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(renderer->debug_vs, 0, 0);
	context->VSSetConstantBuffers(0, 1, &renderer->cb_debug_draw);
	context->PSSetShader(b_ids ? renderer->debug_id_ps : renderer->debug_ps, 0, 0);

	context->Draw(list->vertex_count, 0);
	RendererCountDraw(renderer, list->vertex_count / 3);

	context->OMSetBlendState(0, blend_factor, 0xFFFFFFFF);
	context->OMSetDepthStencilState(0, 0);
}

/** Debug shapes of this frame (debug_draw.h), last, on top of everything: no depth test, so a gizmo is never hidden
 * behind a crate. Inside the MSAA image, so their edges are smoothed like the rest of the scene.
 * b_ids: ID buffer pass, shapes write their pick id (0 = not pickable, discarded), no blending. */
internal_f void
RenderDebugDraw(renderer_t *renderer, frame_data_t *frame, b32 b_ids)
{
	TRACE(RenderDebugDraw);
	if(frame->debug_draw.vertex_count == 0)
	{
		return;
	}
	TRACE_GPU(Debug shapes);
	RenderDebugList(renderer, frame, &frame->debug_draw, b_ids, renderer->ds_no_depth);
}

/** What the game painted on the world this frame (frame_data_t::world_overlay): the debug shapes' shaders, in the scene image with
 * its depth, tested and not written. Drawn after the meshes and sprites, so whoever stands on a tile is in front of it (a sprite's
 * depth is pulled toward the camera) and a crate hides what is behind it; with alpha, the floor shows through. Not in the ID image:
 * it is not pickable. */
internal_f void
RenderWorldOverlay(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(RenderWorldOverlay);
	if(frame->world_overlay.vertex_count == 0)
	{
		return;
	}
	TRACE_GPU(World overlay);
	RenderDebugList(renderer, frame, &frame->world_overlay, false, renderer->ds_overlay);
}

/** Render thread, every frame: reads the requests the GPU has finished, oldest first, without ever waiting. */
internal_f void
RendererReadPicks(renderer_t *renderer)
{
	TRACE(RendererReadPicks);
	for(u32 step = 0;
		step < RENDERER_PICK_SLOTS;
		++step)
	{
		renderer_pick_slot_t *slot = &renderer->pick_slots[(renderer->pick_next_slot + step) % RENDERER_PICK_SLOTS];
		if(!slot->b_pending)
		{
			continue;
		}

		D3D11_MAPPED_SUBRESOURCE mapped = {};
		HRESULT hr = renderer->context->Map(slot->staging, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
		if(hr == DXGI_ERROR_WAS_STILL_DRAWING)
		{
			// Not ready, and the newer ones are not either (the GPU works in order).
			return;
		}

		slot->b_pending = false;
		if(FAILED(hr))
		{
			continue;
		}

		u32 entity_id = *(u32*)mapped.pData;
		renderer->context->Unmap(slot->staging, 0);
		RendererPublishPick(renderer, slot->frame_number, entity_id);
	}
}

/** The ID image is drawn only when something uses it this frame: a pick, the selection outline or the ID view. */
internal_f b32
RendererFrameNeedsIds(renderer_t *renderer, frame_data_t *frame)
{
	if(!renderer->view->id_rtv || !renderer->view->id_depth_view || !renderer->id_vs || !renderer->id_ps || !renderer->cb_id)
	{
		return false;
	}
	return frame->pick.b_enabled || (frame->selected_entity_id != ENTITY_ID_NONE) || (frame->view == RenderView_Ids);
}

/** Render thread: the scene into the ID image (meshes and sprites, the debug shapes come later on their own). */
internal_f void
RenderIdScene(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(RenderIdScene);
	TRACE_GPU(Entity ids);
	ID3D11DeviceContext *context = renderer->context;
	context->OMSetRenderTargets(1, &renderer->view->id_rtv, renderer->view->id_depth_view);

	// 0 everywhere = nothing. (For an integer image the clear values are converted to integers.)
	float clear_ids[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	context->ClearRenderTargetView(renderer->view->id_rtv, clear_ids);
	context->ClearDepthStencilView(renderer->view->id_depth_view, D3D11_CLEAR_DEPTH, 1.0f, 0);

	float blend_factor[4] = {};
	context->OMSetBlendState(0, blend_factor, 0xFFFFFFFF);

	// Meshes: same input layout and matrices as BeginFrame + RenderMeshes, id shaders.
	context->IASetInputLayout(renderer->input_layout);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(renderer->id_vs, 0, 0);
	context->PSSetShader(renderer->id_ps, 0, 0);
	RenderMeshes(renderer, &frame->camera, DrawPass_Ids, frame->isolated_entity_id);

	if(renderer->sprite_id_ps)
	{
		RenderSprites(renderer, frame, DrawPass_Ids, frame->isolated_entity_id);
	}
	context->OMSetDepthStencilState(0, 0);
}

/** Render thread: the selected entity alone into the selection depth buffer, depth only (no image: the pixel shaders
 * run just for the sprites' alpha cut, their output goes nowhere). */
internal_f void
RenderSelectionDepth(renderer_t *renderer, frame_data_t *frame)
{
	ID3D11DeviceContext *context = renderer->context;
	context->OMSetRenderTargets(0, 0, renderer->view->selection_depth_view);
	context->ClearDepthStencilView(renderer->view->selection_depth_view, D3D11_CLEAR_DEPTH, 1.0f, 0);

	context->IASetInputLayout(renderer->input_layout);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(renderer->id_vs, 0, 0);
	context->PSSetShader(0, 0, 0);
	RenderMeshes(renderer, &frame->camera, DrawPass_Ids, frame->selected_entity_id);

	if(renderer->sprite_id_ps)
	{
		RenderSprites(renderer, frame, DrawPass_Ids, frame->selected_entity_id);
	}
	context->OMSetDepthStencilState(0, 0);
}

/** Render thread: the pickable debug shapes (gizmo) on top of the ID image, then the requested pixel is copied to the
 * next free staging slot. */
internal_f void
RenderIdShapesAndPick(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(RenderIdShapesAndPick);
	TRACE_GPU(Entity ids of shapes);
	ID3D11DeviceContext *context = renderer->context;
	context->OMSetRenderTargets(1, &renderer->view->id_rtv, renderer->view->id_depth_view);
	if(renderer->debug_id_ps)
	{
		RenderDebugDraw(renderer, frame, true);
	}

	pick_request_t *pick = &frame->pick;
	if(!pick->b_enabled)
	{
		return;
	}

	b32 b_inside = (pick->x >= 0) && (pick->y >= 0) &&
		((u32)pick->x < renderer->view->backbuffer_width) && ((u32)pick->y < renderer->view->backbuffer_height);
	if(!b_inside)
	{
		// Outside the window there is nothing: answered at once, no GPU work.
		RendererPublishPick(renderer, frame->frame_number, ENTITY_ID_NONE);
		return;
	}

	// Every slot still waiting for the GPU: this request is skipped (the engine keeps the previous answer).
	renderer_pick_slot_t *slot = &renderer->pick_slots[renderer->pick_next_slot];
	if(!slot->staging || slot->b_pending)
	{
		return;
	}

	// The requested pixel only: 4 bytes to bring back to the CPU, not the whole image.
	D3D11_BOX box = {};
	box.left = (UINT)pick->x;
	box.top = (UINT)pick->y;
	box.front = 0;
	box.right = box.left + 1;
	box.bottom = box.top + 1;
	box.back = 1;
	context->CopySubresourceRegion(slot->staging, 0, 0, 0, 0, renderer->view->id_texture, 0, &box);

	slot->frame_number = frame->frame_number;
	slot->b_pending = true;
	renderer->pick_next_slot = (renderer->pick_next_slot + 1) % RENDERER_PICK_SLOTS;
}

/** Render thread: a fullscreen triangle into the scene image (MSAA) that reads `srvs` (t0, t1...). No depth, no
 * blending: the pixel shader writes or discards. */
internal_f void
RenderFullscreenOverScene(renderer_t *renderer, ID3D11PixelShader *pixel_shader, ID3D11Buffer *constants,
						  ID3D11ShaderResourceView **srvs, u32 srv_count)
{
	ID3D11DeviceContext *context = renderer->context;
	context->OMSetRenderTargets(1, &renderer->view->scene_msaa_rtv, 0);

	float blend_factor[4] = {};
	context->OMSetBlendState(0, blend_factor, 0xFFFFFFFF);
	context->OMSetDepthStencilState(renderer->ds_no_depth, 0);
	context->RSSetState(renderer->rs_solid);
	context->IASetInputLayout(0);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(renderer->blit_vs, 0, 0);
	context->PSSetShader(pixel_shader, 0, 0);
	context->PSSetShaderResources(0, srv_count, srvs);
	context->PSSetConstantBuffers(0, 1, &constants);

	context->Draw(3, 0);
	RendererCountDraw(renderer, 1);

	// These images are drawn into again (later this frame or the next): they cannot stay bound for reading.
	ID3D11ShaderResourceView *null_srvs[2] = {};
	context->PSSetShaderResources(0, srv_count, null_srvs);
	context->OMSetDepthStencilState(0, 0);
}

/** Render thread: orange line around the outside of the selected entity, where it is not behind something else
 * (outline_ps.hlsl). Needs the ID pass drawn (its depth = what is visible). */
internal_f void
RenderSelectionOutline(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(RenderSelectionOutline);
	if((frame->selected_entity_id == ENTITY_ID_NONE) || !renderer->outline_ps || !renderer->cb_outline ||
	   !renderer->view->id_depth_srv || !renderer->view->selection_depth_srv)
	{
		return;
	}
	TRACE_GPU(Selection outline);

	RenderSelectionDepth(renderer, frame);

	// Tolerance from pixels to depth units: the orthographic depth is (distance - near) / (far - near).
	camera_t *camera = &frame->camera;
	f32 tolerance_world = RENDERER_SELECTION_OUTLINE_DEPTH_TOLERANCE_PIXELS *
		CameraWorldUnitsPerPixel(camera, renderer->view->backbuffer_height);

	D3D11_MAPPED_SUBRESOURCE mapped = {};
	if(FAILED(renderer->context->Map(renderer->cb_outline, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
	{
		return;
	}
	constant_buffer_outline *cb = (constant_buffer_outline*)mapped.pData;
	debug_color_t color = RENDERER_SELECTION_OUTLINE_COLOR;
	cb->radius = RENDERER_SELECTION_OUTLINE_RADIUS;
	cb->depth_tolerance = tolerance_world / (camera->far_z - camera->near_z);
	cb->width = renderer->view->backbuffer_width;
	cb->height = renderer->view->backbuffer_height;
	for(u32 channel = 0;
		channel < 4;
		++channel)
	{
		cb->color[channel] = (f32)((color >> (channel * 8)) & 0xFF) / 255.0f;
	}
	renderer->context->Unmap(renderer->cb_outline, 0);

	ID3D11ShaderResourceView *srvs[2] = { renderer->view->selection_depth_srv, renderer->view->id_depth_srv };
	RenderFullscreenOverScene(renderer, renderer->outline_ps, renderer->cb_outline, srvs, 2);
}

/** Render thread, before the scene: what the wet ground reflects, if there is any (not in the isolated view: it is dry). */
internal_f void
RenderReflection(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(RenderReflection);
	renderer->b_reflection = false; // while it is drawn nothing in it is wet: it cannot read itself
	b32 b_wet = false;
	for(u32 slot = 0;
		(slot < g_scene->current_scene_proxies) && !b_wet;
		++slot)
	{
		scene_proxy_t *proxy = &g_scene->scene_proxies[slot];
		b_wet = proxy->b_in_use && (proxy->wetness > 0.0f) && RendererIsEntityInView(proxy->entity_id, ENTITY_ID_NONE);
	}
	for(u32 idx = 0;
		(idx < g_scene->current_addon_proxies) && !b_wet;
		++idx)
	{
		addon_proxy_t *addon = &g_scene->addon_proxies[idx];
		b_wet = addon->b_in_use && AddonEffectDesc(addon->effect)->b_reflects && RendererIsEntityInView(addon->entity_id, ENTITY_ID_NONE);
	}
	if(!b_wet || (frame->isolated_entity_id != ENTITY_ID_NONE))
	{
		return;
	}

	TRACE_GPU(Reflection);
	ID3D11DeviceContext *context = renderer->context;
	// It was being read until the end of the last frame: an image cannot be read and written at once.
	ID3D11ShaderResourceView *null_srv = 0;
	context->PSSetShaderResources(1, 1, &null_srv);
	context->OMSetRenderTargets(1, &renderer->view->reflection_rtv, renderer->view->reflection_dsv);

	D3D11_VIEWPORT viewport = {};
	viewport.Width = (FLOAT)renderer->view->reflection_width;
	viewport.Height = (FLOAT)renderer->view->reflection_height;
	viewport.MaxDepth = 1.0f;
	context->RSSetViewports(1, &viewport);

	float clear_color[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	context->ClearRenderTargetView(renderer->view->reflection_rtv, clear_color);
	context->ClearDepthStencilView(renderer->view->reflection_dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);

	// As BeginFrame: the same shaders and the same lights, seen from under the ground.
	context->IASetInputLayout(renderer->input_layout);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(renderer->vertex_shader, 0, 0);
	context->PSSetShader(renderer->pixel_shader, 0, 0);
	camera_t reflected = CameraReflected(&frame->camera);
	RendererSetLighting(renderer, frame, &reflected);
	RenderMeshes(renderer, &frame->camera, DrawPass_Reflection, ENTITY_ID_NONE);
	RenderSprites(renderer, frame, DrawPass_Reflection, ENTITY_ID_NONE);

	context->OMSetRenderTargets(0, 0, 0);
	context->GenerateMips(renderer->view->reflection_srv);
	renderer->b_reflection = true;
}

/** Render thread: the level (or the only thing in it that is seen) as the frame says, in the view's finished image. */
internal_f void
RenderScene(renderer_t *renderer, frame_data_t *frame)
{
	RenderShadowMaps(renderer, frame);
	RenderReflection(renderer, frame);
	BeginFrame(renderer);
	RendererSetLighting(renderer, frame, &frame->camera);
	if(renderer->b_reflection)
	{
		renderer->context->PSSetShaderResources(1, 1, &renderer->view->reflection_srv);
		renderer->context->PSSetSamplers(1, 1, &renderer->sampler_linear_clamp);
	}

	// The isolated view (editor): only that entity, and the grid to see it against.
	RenderMeshes(renderer, &frame->camera, DrawPass_Screen, frame->isolated_entity_id);
	RenderSprites(renderer, frame, DrawPass_Screen, frame->isolated_entity_id);
	RenderWorldOverlay(renderer, frame); // after them: it uses their depth
	
	// Debug overlay, drawn on top of everything (no depth test).
	if(frame->b_debug_grid || (frame->isolated_entity_id != ENTITY_ID_NONE))
	{
		f32 aspect = (f32)renderer->view->backbuffer_width / (f32)renderer->view->backbuffer_height;
		mat4_t view_projection;
		CameraComputeViewProjection(&frame->camera, aspect, &view_projection);
		RenderGrid(renderer, &frame->camera, &view_projection);
	}

	b32 b_ids = RendererFrameNeedsIds(renderer, frame);
	if(b_ids)
	{
		RenderIdScene(renderer, frame);
		RenderSelectionOutline(renderer, frame);
	}

	// The ID passes leave their own image bound: back to the scene image for the debug shapes.
	renderer->context->OMSetRenderTargets(1, &renderer->view->scene_msaa_rtv, renderer->view->depth_view);
	RenderDebugDraw(renderer, frame, false);

	if(b_ids)
	{
		RenderIdShapesAndPick(renderer, frame);

		// ID view: the scene image is replaced by the ID image in colours (before the resolve: screenshots show it).
		if((frame->view == RenderView_Ids) && renderer->id_view_ps && renderer->view->id_srv)
		{
			RenderFullscreenOverScene(renderer, renderer->id_view_ps, 0, &renderer->view->id_srv, 1);
		}
	}
	RenderFinishedScene(renderer);
}

/** Render thread: one window, whole, in its view's finished image. A child's view is opened the first time. */
internal_f void
RenderView(renderer_t *renderer, frame_data_t *frame, window_t *window)
{
	u32 width = 0;
	u32 height = 0;
	WindowGetClientSize(window, &width, &height);
	if(!renderer->view->window && ((width == 0) || (height == 0) || !RendererOpenView(renderer, window, width, height)))
	{
		RendererCloseView(renderer);
		return;
	}
	RendererResize(renderer, width, height); // nothing unless it changed

	if(frame->b_scene)
	{
		RenderScene(renderer, frame);
	}
	else
	{
		RenderNoScene(renderer);
	}
	RenderViewUI(renderer, frame);
}

global_f void
RendererUpdate(engine_shared_data_t *engine_data)
{
	renderer_t *renderer = &g_renderer;

	// The frame the engine thread handed over: its data stays untouched while we draw it.
	frame_pipeline_t *pipeline = g_engine->frame_pipeline;
	frame_data_t *frame = &pipeline->buffers[pipeline->render_index];

	renderer->draw_calls = 0;
	renderer->triangles = 0;
	RendererGPUTimerRead(renderer);
	RendererGPUWholeTimerRead(renderer);
	RendererGPUFrameBegin(renderer, frame->frame_number);
	RendererGPUWholeFrameBegin(renderer, frame->b_measure_gpu);

	// Answers the GPU already finished: first, so their slots are free for this frame's request.
	RendererReadPicks(renderer);

	renderer->view = &renderer->views[WINDOW_MAIN];
	RenderView(renderer, frame, &g_engine->main_window);
	for(u32 idx = 0;
		idx < WINDOW_CHILDREN_MAX;
		++idx)
	{
		frame_data_t *child = &pipeline->child_buffers[pipeline->render_index][idx];
		renderer->view = &renderer->views[idx + 1];
		if(child->b_shown)
		{
			RenderView(renderer, child, &g_engine->window_manager.children[idx].window);
		}
		else if(renderer->view->window)
		{
			RendererCloseView(renderer);
		}
	}
	renderer->view = &renderer->views[WINDOW_MAIN];

	EndFrame(renderer, frame);
}
