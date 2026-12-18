/* date = January 23rd 2026 1:35 pm */


#include "d3d11.h"
#include "d3dcompiler.h"


//////// This the windows platform renderer, for now I have a list of gpu_mesh_t that will be the real GPU data that we will put to the GPU for it to render.
///  The idea in the future is to have a real pipeline, where we can remov and add meshes at runtime( mark them as stale or something ), and a proper memory
///  managment for the CPU side( right now I have a list_t for the gpu_mesh_t, but this is not optimal, since we intend to have contiguous memory on this, maybe array? or index hash map to a preallocated array or something... )
///////

// TODO: move this to another .h

struct vertex_t
{
	f32 x, y, z;
	f32 r, g, b, a;
};

struct gpu_mesh_t
{
	scene_proxy_t *scene_proxy;
	ID3D11Buffer* vertex_buffer;
	ID3D11Buffer* index_buffer;	
	
	// TODO: this is the texture, should be here?
	ID3D11ShaderResourceView *texture_srv;
	
	u32 vertex_count;	
	u32 indexes_count;	
};

global gpu_mesh_t g_test_gpu_mesh;

struct gpu_vertex_t
{
	f32 x, y, z;
	f32 r, g, b, a;
	f32 u, v;
};

#define MAX_SPRITE_TEXTURES 32

struct sprite_texture_t
{
	string_t *name;                // the key: a string table pointer
	ID3D11ShaderResourceView *srv; // 0 if the file could not be loaded: those sprites are not drawn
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

struct renderer_t
{
	arena_t *memory;	
	
	ID3D11Device* device;
	ID3D11DeviceContext *context;
	IDXGISwapChain *swap_chain;
	ID3D11RenderTargetView *target_view;
	ID3D11InputLayout* input_layout;
	
	ID3D11VertexShader* vertex_shader;
	ID3D11PixelShader* pixel_shader;

	ID3D11VertexShader* grid_vs;
	ID3D11PixelShader*  grid_ps;
	ID3D11Buffer*       cb_grid;
	ID3D11BlendState*   bs_alpha;
	
	/* The 3D scene is not drawn straight into the window: it goes into our own image (same size as the window),
	 * which is then copied to the back buffer. That copy is where post processing (bloom, tonemapping) will go.
	 *
	 * MSAA (anti aliasing): the scene image stores 4 samples per pixel, so the edges of the geometry get
	 * smoothed instead of showing stair steps. A multisampled image cannot be read like a normal texture,
	 * so at the end of the frame it is "resolved" (the 4 samples averaged) into scene_resolved. */
	u32                       msaa_samples;      // 4, or 1 if the GPU does not support it
	ID3D11Texture2D          *scene_msaa;        // multisampled, the scene is drawn here
	ID3D11RenderTargetView   *scene_msaa_rtv;
	ID3D11Texture2D          *depth_buffer;      // multisampled too, it has to match the scene image
	ID3D11DepthStencilView   *depth_view;
	ID3D11Texture2D          *scene_resolved;    // 1 sample per pixel, read by the blit and the screenshot
	ID3D11ShaderResourceView *scene_resolved_srv;
	ID3D11RenderTargetView   *scene_resolved_rtv; // the UI is drawn here, after the resolve (no MSAA: sharp text)
	
	ID3D11VertexShader *blit_vs;
	ID3D11PixelShader  *blit_ps;
	ID3D11SamplerState *sampler_point_clamp;
	
	/* Screenshot. The GPU keeps the scene image in memory the CPU cannot read, so it is first copied
	 * into a "staging" texture (a GPU -> CPU transfer texture) and then read from there into pixels. */
	ID3D11Texture2D       *screenshot_staging;  // window size, recreated on resize
	b32                    screenshot_pending;  // render thread only (set by the mailbox command)
	screenshot_callback_t  screenshot_callback;
	void                  *screenshot_user_data;
	
	// Size of the swap chain back buffer (= window client area). Only the render thread touches it after init.
	u32 backbuffer_width;
	u32 backbuffer_height;
	ID3D11DepthStencilState* ds_wireframe_overlay;
	
	// mvp -> model/view/projection
	ID3D11Buffer *cb_mvp;	
	ID3D11Buffer *cb_debug;
	
	ID3D11RasterizerState *rs_wireframe;
	ID3D11RasterizerState *rs_solid;	
	
	gpu_mesh_t gpu_meshes[MAX_ACTORS]; // slot i = the mesh of g_scene->scene_proxies[i] (same max, same index)
	
	
	ID3D11SamplerState *sampler_world;  // anisotropic + mipmaps, wrap: 3D world textures
	ID3D11SamplerState *sampler_sprite; // point, clamp: pixel art sprites
	
	// Billboard sprites (data/sprite_vs.hlsl, data/sprite_ps.hlsl).
	ID3D11VertexShader       *sprite_vs;
	ID3D11PixelShader        *sprite_ps;
	ID3D11Buffer             *cb_sprite;

	// Sprite textures, loaded once each: sprites with the same texture file (the same string_t*, the string table gives
	// one per text) share it.
	sprite_texture_t sprite_textures[MAX_SPRITE_TEXTURES];
	u32 sprite_texture_count;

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

	/* ID buffer (picking): a second, hidden image of the scene where every pixel stores the entity id drawn there.
	 * R32_UINT and NO MSAA: anti aliasing blends neighbour samples, and the blend of ids 3 and 5 would be 4, another
	 * entity. Own depth buffer (1 sample) so it hides things exactly like the screen does.
	 * Only drawn when somebody asks (EngineRequestPick): it costs a second pass over the scene. */
	ID3D11Texture2D         *id_texture;          // window size, recreated on resize
	ID3D11RenderTargetView  *id_rtv;
	ID3D11ShaderResourceView *id_srv;             // read by the outline and the ID view
	ID3D11Texture2D         *id_depth_buffer;     // R32_TYPELESS: written as D32_FLOAT, read as R32_FLOAT
	ID3D11DepthStencilView  *id_depth_view;
	ID3D11ShaderResourceView *id_depth_srv;       // the outline reads what is visible at each pixel

	/* Selection: depth of the selected entity drawn ALONE (nothing in front hides it), 1 sample, window size.
	 * Where it is < 1 there is the selected entity, whole: the outline goes round all of it, so what stands on it
	 * (crates on the floor) does not cut lines inside. Only drawn while something is selected. */
	ID3D11Texture2D         *selection_depth_buffer;
	ID3D11DepthStencilView  *selection_depth_view;
	ID3D11ShaderResourceView *selection_depth_srv;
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
};

// TODO move this elsewhere
global u32 g_mesh_num;

// buffer model - view - projection
struct constant_buffer_mvp
{
	float mvp[16];
};

struct constant_buffer_debug
{
	f32 debugColor[4];
	int useDebugColor;
	f32 padding[3]; // 16-byte alingment TODO:WHY
};

struct constant_buffer_sprite
{
	float view_projection[16];
	float corners[enum_billboard_corner_num][4]; // xyz + padding, a float4 per corner in HLSL
};

struct constant_buffer_debug_draw
{
	float view_projection[16];
};

struct constant_buffer_ui
{
	float screen_size[2];
	float padding[2];
};

struct constant_buffer_id
{
	u32 entity_id;
	u32 padding[3]; // constant buffers are made of 16 byte registers
};

struct constant_buffer_outline
{
	f32 radius;          // pixels
	f32 depth_tolerance; // in depth buffer units (0..1 between near and far)
	u32 width;           // size of the images, to not read outside them
	u32 height;
	f32 color[4];        // sRGB 0..1, the shader converts it
};

struct constant_buffer_grid
{
	float inv_vp[16];
	float vp[16];
	float cam_pos[4];    // xyz + padding
	float cam_target[4]; // xyz + padding
};


global renderer_t g_renderer;

struct renderer_init_params
{
	HWND window_handle;
	u32 width;
	u32 height;
};

#define RENDERER_MSAA_SAMPLES 4

// Every texture that follows the window size uses this colour format.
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
	
	RendererReleaseResource((IUnknown**)&renderer->target_view);
	RendererReleaseResource((IUnknown**)&renderer->scene_msaa_rtv);
	RendererReleaseResource((IUnknown**)&renderer->scene_msaa);
	RendererReleaseResource((IUnknown**)&renderer->depth_view);
	RendererReleaseResource((IUnknown**)&renderer->depth_buffer);
	RendererReleaseResource((IUnknown**)&renderer->scene_resolved_srv);
	RendererReleaseResource((IUnknown**)&renderer->scene_resolved_rtv);
	RendererReleaseResource((IUnknown**)&renderer->scene_resolved);
	RendererReleaseResource((IUnknown**)&renderer->screenshot_staging);
	RendererReleaseResource((IUnknown**)&renderer->id_rtv);
	RendererReleaseResource((IUnknown**)&renderer->id_srv);
	RendererReleaseResource((IUnknown**)&renderer->id_texture);
	RendererReleaseResource((IUnknown**)&renderer->id_depth_view);
	RendererReleaseResource((IUnknown**)&renderer->id_depth_srv);
	RendererReleaseResource((IUnknown**)&renderer->id_depth_buffer);
	RendererReleaseResource((IUnknown**)&renderer->selection_depth_view);
	RendererReleaseResource((IUnknown**)&renderer->selection_depth_srv);
	RendererReleaseResource((IUnknown**)&renderer->selection_depth_buffer);
}

/** Creates everything that has the size of the window: back buffer view, scene image (MSAA + resolved),
 * depth buffer and the screenshot staging texture. */
internal_f bool
RendererCreateSizeDependentResources(renderer_t *renderer, u32 width, u32 height)
{
	ID3D11Device *device = renderer->device;
	
	// 1. Back buffer view.
	ID3D11Texture2D* backbuffer = 0;
	HRESULT hr = renderer->swap_chain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&backbuffer);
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
	hr = device->CreateRenderTargetView(backbuffer, &rtv_desc, &renderer->target_view);
	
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
	desc.Format = RENDERER_SCENE_FORMAT;
	desc.SampleDesc.Count = renderer->msaa_samples;
	desc.BindFlags = D3D11_BIND_RENDER_TARGET;
	if(FAILED(device->CreateTexture2D(&desc, 0, &renderer->scene_msaa)) ||
	   FAILED(device->CreateRenderTargetView(renderer->scene_msaa, 0, &renderer->scene_msaa_rtv)))
	{
		return false;
	}
	
	D3D11_TEXTURE2D_DESC depth_desc = desc;
	depth_desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	depth_desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
	if(FAILED(device->CreateTexture2D(&depth_desc, 0, &renderer->depth_buffer)) ||
	   FAILED(device->CreateDepthStencilView(renderer->depth_buffer, 0, &renderer->depth_view)))
	{
		return false;
	}
	
	// 3. Resolved scene image: 1 sample per pixel, readable by shaders (blit), copyable to staging (screenshot) and
	//    drawable (the UI goes on top of it after the resolve).
	D3D11_TEXTURE2D_DESC resolved_desc = desc;
	resolved_desc.SampleDesc.Count = 1;
	resolved_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
	if(FAILED(device->CreateTexture2D(&resolved_desc, 0, &renderer->scene_resolved)) ||
	   FAILED(device->CreateShaderResourceView(renderer->scene_resolved, 0, &renderer->scene_resolved_srv)) ||
	   FAILED(device->CreateRenderTargetView(renderer->scene_resolved, 0, &renderer->scene_resolved_rtv)))
	{
		return false;
	}
	
	// 4. Screenshot staging texture: same size and format as the resolved image, CopyResource requires it.
	D3D11_TEXTURE2D_DESC staging_desc = resolved_desc;
	staging_desc.BindFlags = 0;
	staging_desc.Usage = D3D11_USAGE_STAGING;
	staging_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	if(FAILED(device->CreateTexture2D(&staging_desc, 0, &renderer->screenshot_staging)))
	{
		return false;
	}
	
	// 5. ID buffer for picking + its depth buffer: one sample per pixel (an id cannot be averaged).
	D3D11_TEXTURE2D_DESC id_desc = resolved_desc;
	id_desc.Format = DXGI_FORMAT_R32_UINT;
	id_desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	if(FAILED(device->CreateTexture2D(&id_desc, 0, &renderer->id_texture)) ||
	   FAILED(device->CreateRenderTargetView(renderer->id_texture, 0, &renderer->id_rtv)) ||
	   FAILED(device->CreateShaderResourceView(renderer->id_texture, 0, &renderer->id_srv)))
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

	if(FAILED(device->CreateTexture2D(&readable_depth_desc, 0, &renderer->id_depth_buffer)) ||
	   FAILED(device->CreateDepthStencilView(renderer->id_depth_buffer, &readable_dsv, &renderer->id_depth_view)) ||
	   FAILED(device->CreateShaderResourceView(renderer->id_depth_buffer, &readable_srv, &renderer->id_depth_srv)))
	{
		return false;
	}

	// 6. Selection depth (see renderer_t::selection_depth_buffer).
	if(FAILED(device->CreateTexture2D(&readable_depth_desc, 0, &renderer->selection_depth_buffer)) ||
	   FAILED(device->CreateDepthStencilView(renderer->selection_depth_buffer, &readable_dsv, &renderer->selection_depth_view)) ||
	   FAILED(device->CreateShaderResourceView(renderer->selection_depth_buffer, &readable_srv, &renderer->selection_depth_srv)))
	{
		return false;
	}
	
	renderer->backbuffer_width = width;
	renderer->backbuffer_height = height;
	
	return true;
}

/** Picks the MSAA sample count once at init: 4 if the GPU supports it for our format, otherwise no MSAA. */
internal_f u32
RendererChooseMSAASamples(ID3D11Device *device)
{
	UINT quality_levels = 0;
	HRESULT hr = device->CheckMultisampleQualityLevels(RENDERER_SCENE_FORMAT, RENDERER_MSAA_SAMPLES, &quality_levels);
	if(SUCCEEDED(hr) && quality_levels > 0)
	{
		hr = device->CheckMultisampleQualityLevels(DXGI_FORMAT_D24_UNORM_S8_UINT, RENDERER_MSAA_SAMPLES, &quality_levels);
		if(SUCCEEDED(hr) && quality_levels > 0)
		{
			return RENDERER_MSAA_SAMPLES;
		}
	}
	
	MAYORANA_LOG("Renderer: MSAA x%u not supported, rendering without anti aliasing", RENDERER_MSAA_SAMPLES);
	return 1;
}

/** Render thread, after the scene of this frame is resolved: copies it to the CPU and hands it to the callback. */
internal_f void
RendererCaptureScreenshot(renderer_t *renderer)
{
	renderer->screenshot_pending = false;
	
	// The pixels only live during the callback, so they come from scratch memory of the renderer arena
	// (owned by the render thread, which is the one running this).
	SCRATCH_ARENA(renderer->memory);
	
	image_t image = {};
	image.width = renderer->backbuffer_width;
	image.height = renderer->backbuffer_height;
	u64 pixels_size = (u64)image.width * image.height * 4;
	
	// push_size asserts when the arena is full, check first to fail softly.
	if(temp_arena->used + pixels_size > temp_arena->size)
	{
		MAYORANA_LOG("RendererCaptureScreenshot: not enough renderer memory for a %ux%u screenshot", image.width, image.height);
		return;
	}
	image.pixels = (u8*)push_size(temp_arena, pixels_size);
	
	ID3D11DeviceContext *context = renderer->context;
	context->CopyResource(renderer->screenshot_staging, renderer->scene_resolved);
	
	// Map waits until the GPU has finished the frame and the copy. It stalls the render thread for a moment,
	// acceptable for a screenshot, never do this every frame.
	D3D11_MAPPED_SUBRESOURCE mapped = {};
	if(FAILED(context->Map(renderer->screenshot_staging, 0, D3D11_MAP_READ, 0, &mapped)))
	{
		MAYORANA_LOG("RendererCaptureScreenshot: could not map the staging texture");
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
	
	context->Unmap(renderer->screenshot_staging, 0);
	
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

global_f void
RendererRequestScreenshot(screenshot_callback_t callback, void *user_data)
{
	struct request_screenshot_t
	{
		screenshot_callback_t callback;
		void *user_data;
	};

	// Runs on the render thread before the frame is drawn, the capture itself happens at the end of the frame.
	command_t command = [](void *data)
	{
		request_screenshot_t *args = (request_screenshot_t*)data;
		g_renderer.screenshot_pending = true;
		g_renderer.screenshot_callback = args->callback;
		g_renderer.screenshot_user_data = args->user_data;
	};

	request_screenshot_t *args = (request_screenshot_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(request_screenshot_t));
	if(!args)
	{
		MAYORANA_LOG("RendererRequestScreenshot: no mailbox memory, screenshot ignored");
		return;
	}

	args->callback = callback;
	args->user_data = user_data;

	render_command_t render_command;
	render_command.command = command;
	render_command.user_data = args;

	RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
}

/** Compiles a shader from data/, logging the compiler errors. Returns 0 on failure. */
internal_f ID3DBlob*
RendererCompileShader(const wchar_t *path, const char *target)
{
	ID3DBlob *blob = 0;
	ID3DBlob *errors = 0;
	HRESULT hr = D3DCompileFromFile(path, 0, 0, "main", target, 0, 0, &blob, &errors);
	if(errors)
	{
		MAYORANA_LOG("Shader %ls: %s", path, (char*)errors->GetBufferPointer());
		errors->Release();
	}

	if(FAILED(hr))
	{
		MAYORANA_LOG("Shader %ls failed to compile (0x%08lx)", path, (unsigned long)hr);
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
	ID3DBlob *vs_blob = RendererCompileShader(L"../data/blit_vs.hlsl", "vs_5_0");
	ID3DBlob *ps_blob = RendererCompileShader(L"../data/blit_ps.hlsl", "ps_5_0");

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

#define SPRITE_DEPTH_BIAS 0.05f // world units towards the camera, so the feet win against the floor

internal_f ID3D11ShaderResourceView*
RendererCreateTextureFromPNG(renderer_t *r, arena_t *scratch, const char *path, b32 b_mipmaps);

/** Shaders and constant buffer for billboard sprites. On failure sprites are just not drawn. */
internal_f void
RendererCreateSpriteResources(renderer_t *renderer)
{
	ID3DBlob *vs_blob = RendererCompileShader(L"../data/sprite_vs.hlsl", "vs_5_0");
	ID3DBlob *ps_blob = RendererCompileShader(L"../data/sprite_ps.hlsl", "ps_5_0");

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

	renderer->sprite_texture_count = 0;
}

/** Shaders, vertex buffer and states for debug shapes (debug_draw.h). On failure they are just not drawn. */
internal_f void
RendererCreateDebugDrawResources(renderer_t *renderer)
{
	ID3DBlob *vs_blob = RendererCompileShader(L"../data/debug_vs.hlsl", "vs_5_0");
	ID3DBlob *ps_blob = RendererCompileShader(L"../data/debug_ps.hlsl", "ps_5_0");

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
}

/** Shaders, buffers, atlas texture and states of the UI (ui_draw.h). On failure the UI is just not drawn. */
internal_f void
RendererCreateUIResources(renderer_t *renderer)
{
	ID3DBlob *vs_blob = RendererCompileShader(L"../data/ui_vs.hlsl", "vs_5_0");
	ID3DBlob *ps_blob = RendererCompileShader(L"../data/ui_ps.hlsl", "ps_5_0");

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
	ID3DBlob *vs_blob = RendererCompileShader(L"../data/id_vs.hlsl", "vs_5_0");
	if(vs_blob)
	{
		renderer->device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), 0, &renderer->id_vs);
		vs_blob->Release();
	}

	struct id_pixel_shader_t
	{
		wchar_t *path;
		ID3D11PixelShader **shader;
	};
	id_pixel_shader_t pixel_shaders[] =
	{
		{ L"../data/id_ps.hlsl",        &renderer->id_ps        },
		{ L"../data/sprite_id_ps.hlsl", &renderer->sprite_id_ps },
		{ L"../data/debug_id_ps.hlsl",  &renderer->debug_id_ps  },
		{ L"../data/outline_ps.hlsl",   &renderer->outline_ps   },
		{ L"../data/id_view_ps.hlsl",   &renderer->id_view_ps   },
	};
	for(u32 idx = 0;
		idx < ArrayCount(pixel_shaders);
		++idx)
	{
		ID3DBlob *ps_blob = RendererCompileShader(pixel_shaders[idx].path, "ps_5_0");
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

/** Render thread: the cached texture for name, loading it the first time. Returns its index, or -1 if the cache is
 * full. A file that cannot be loaded is cached too (srv 0), so it is not tried again every time. */
internal_f s32
RendererFindSpriteTexture(renderer_t *renderer, string_t *name)
{
	for(u32 idx = 0;
		idx < renderer->sprite_texture_count;
		++idx)
	{
		if(renderer->sprite_textures[idx].name == name)
		{
			return (s32)idx;
		}
	}

	if(renderer->sprite_texture_count >= MAX_SPRITE_TEXTURES)
	{
		MAYORANA_LOG("Sprites: more than MAX_SPRITE_TEXTURES (%u) textures, %s not loaded", MAX_SPRITE_TEXTURES, name->to_cstr());
		return -1;
	}

	sprite_texture_t *texture = &renderer->sprite_textures[renderer->sprite_texture_count];
	texture->name = name;
	texture->width = 0;
	texture->height = 0;

	// No mipmaps: pixel art is always read texel by texel (point sampler).
	SCRATCH_ARENA(renderer->memory);
	texture->srv = RendererCreateTextureFromPNG(renderer, temp_arena, name->to_cstr(), false);
	if(texture->srv)
	{
		ID3D11Resource *resource = 0;
		texture->srv->GetResource(&resource);
		D3D11_TEXTURE2D_DESC texture_desc = {};
		((ID3D11Texture2D*)resource)->GetDesc(&texture_desc);
		resource->Release();

		texture->width = texture_desc.Width;
		texture->height = texture_desc.Height;
	}
	else
	{
		MAYORANA_LOG("Sprites: could not load %s, its sprites will not be drawn", name->to_cstr());
	}

	return (s32)(renderer->sprite_texture_count++);
}

global_f void
RendererSetSprite(sprite_component_t *component, string_t *texture_file, vec3_t feet, u32 entity_id)
{
	struct create_sprite_t
	{
		sprite_component_t *component;
		string_t *texture_file; // string table: stays alive and unchanged, safe to read from the render thread
		f32 height;
		vec3_t feet;
		u32 entity_id;
	};

	command_t command = [](void *data)
	{
		create_sprite_t *args = (create_sprite_t*)data;

		// Already has a proxy (the component was edited): the same proxy, with what the component says now. The
		// texture is only looked up when it is another one. component->proxy is written and read here only.
		sprite_proxy_t *existing = args->component->proxy;
		if(existing)
		{
			if(g_renderer.sprite_textures[existing->texture].name != args->texture_file)
			{
				s32 new_texture = RendererFindSpriteTexture(&g_renderer, args->texture_file);
				if(new_texture >= 0)
				{
					existing->texture = (u32)new_texture;
				}
			}
			existing->feet = args->feet;
			existing->height = args->height;
			existing->entity_id = args->entity_id;
			return;
		}

		// The first free slot (a destroyed sprite's), else a new one.
		sprite_proxy_t *proxy = 0;
		for(u32 idx = 0;
			idx < g_scene->current_sprite_proxies;
			++idx)
		{
			if(!g_scene->sprite_proxies[idx].b_in_use)
			{
				proxy = &g_scene->sprite_proxies[idx];
				break;
			}
		}
		if(!proxy && (g_scene->current_sprite_proxies >= g_scene->max_sprite_proxies))
		{
			MAYORANA_LOG("RendererSetSprite: out of sprite proxies (%u), a sprite will not be drawn", g_scene->max_sprite_proxies);
			return;
		}

		s32 texture = RendererFindSpriteTexture(&g_renderer, args->texture_file);
		if(texture < 0)
		{
			return;
		}

		if(!proxy)
		{
			proxy = &g_scene->sprite_proxies[g_scene->current_sprite_proxies++];
		}
		proxy->b_in_use = true;
		proxy->feet = args->feet;
		proxy->height = args->height;
		proxy->texture = (u32)texture;
		proxy->entity_id = args->entity_id;

		args->component->proxy = proxy;
	};

	if(create_sprite_t *args = (create_sprite_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(create_sprite_t)))
	{
		args->component = component;
		args->texture_file = texture_file;
		args->height = component->height;
		args->feet = feet;
		args->entity_id = entity_id;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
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
			MAYORANA_LOG("RendererSetUIAtlas: could not make the texture, the UI will not be drawn");
			return;
		}

		RendererReleaseResource((IUnknown**)&renderer->ui_atlas_srv);
		renderer->ui_atlas_srv = srv;
	};

	if(set_ui_atlas_t *args = (set_ui_atlas_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(set_ui_atlas_t)))
	{
		args->pixels = pixels;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
	else
	{
		MAYORANA_LOG("RendererSetUIAtlas: no mailbox (called outside init/update?), the UI will not be drawn");
	}
}

/** Render thread: rebuilds the back buffer for a new window client size. */
internal_f void
RendererResize(renderer_t *renderer, u32 width, u32 height)
{
	// Minimized windows report 0x0, there is nothing to draw into, keep the old buffers.
	if(width == 0 || height == 0)
	{
		return;
	}
	
	if(width == renderer->backbuffer_width && height == renderer->backbuffer_height)
	{
		return;
	}
	
	RendererReleaseSizeDependentResources(renderer);
	
	// 0 buffers + UNKNOWN format = keep the ones the swap chain was created with.
	HRESULT hr = renderer->swap_chain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
	if(FAILED(hr))
	{
		MAYORANA_LOG("RendererResize: ResizeBuffers failed (0x%08lx)", (unsigned long)hr);
		return;
	}
	
	if(!RendererCreateSizeDependentResources(renderer, width, height))
	{
		MAYORANA_LOG("RendererResize: could not recreate the back buffer views");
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
	MAYORANA_LOG("Renderer: unknown device %s, using the GPU", device);
	return D3D_DRIVER_TYPE_HARDWARE;
}

bool RenderInitWindows(renderer_t *_renderer, renderer_init_params _params)
{
	/* Flip model swap chain (the modern one, Windows 10+): 2 buffers, while the GPU shows one we draw
	 * into the other. The compositor uses our buffer directly instead of copying it, which is
	 * faster and gives less latency. The old DISCARD (blit) model is deprecated. */
	DXGI_SWAP_CHAIN_DESC swap_chain_description = {};
	swap_chain_description.BufferCount = 2;
	swap_chain_description.BufferDesc.Width = _params.width;
	swap_chain_description.BufferDesc.Height = _params.height;
	swap_chain_description.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;	
	swap_chain_description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	swap_chain_description.OutputWindow = _params.window_handle;
	swap_chain_description.SampleDesc.Count = 1; // flip model does not allow MSAA back buffers
	swap_chain_description.Windowed = 1;
	swap_chain_description.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
	
	
	HRESULT hr = D3D11CreateDeviceAndSwapChain(
											   0, 
											   RendererChooseDriverType(),
											   0,
											   0,
											   0,
											   0,
											   D3D11_SDK_VERSION,
											   &swap_chain_description,
											   &_renderer->swap_chain,
											   &_renderer->device,
											   0,
											   &_renderer->context
											   );
	
	
	
	
	if(FAILED(hr))
	{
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
		MAYORANA_LOG("RenderInitWindows: could not create the window sized resources");
		return false;
	}

	if(!RendererCreateBlitResources(_renderer))
	{
		MAYORANA_LOG("RenderInitWindows: could not create the blit resources");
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
	
	
	
	ID3DBlob *vs_blob = 0;
	ID3DBlob *ps_blob = 0;
	
	D3DCompileFromFile(L"../data/triangle_vs.hlsl", 0, 0, "main", "vs_5_0", 0, 0, &vs_blob, 0);
	D3DCompileFromFile(L"../data/triangle_ps.hlsl", 0, 0, "main", "ps_5_0", 0, 0, &ps_blob, 0);
    
	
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
		samp.MaxLOD = 0; // sprite textures have no mipmaps

		_renderer->device->CreateSamplerState(&samp, &_renderer->sampler_sprite);
	}
	


	// Grid shaders
	{
		ID3DBlob *vs_blob = 0, *ps_blob = 0, *err = 0;

		HRESULT hr_vs = D3DCompileFromFile(L"../data/grid_vs.hlsl", 0, 0, "main", "vs_5_0", 0, 0, &vs_blob, &err);
		if (FAILED(hr_vs)) printf("grid_vs failed hr=0x%08X\n", hr_vs);
		if (err) { printf("grid_vs error: %s\n", (char*)err->GetBufferPointer()); err->Release(); err = 0; }

		HRESULT hr_ps = D3DCompileFromFile(L"../data/grid_ps.hlsl", 0, 0, "main", "ps_5_0", 0, 0, &ps_blob, &err);
		if (FAILED(hr_ps)) printf("grid_ps failed hr=0x%08X\n", hr_ps);
		if (err) { printf("grid_ps error: %s\n", (char*)err->GetBufferPointer()); err->Release(); err = 0; }

		if (vs_blob) { _renderer->device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), 0, &_renderer->grid_vs); vs_blob->Release(); }
		if (ps_blob) { _renderer->device->CreatePixelShader( ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), 0, &_renderer->grid_ps); ps_blob->Release(); }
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
	
	RendererCreateSpriteResources(_renderer);
	RendererCreateDebugDrawResources(_renderer);
	RendererCreateIdResources(_renderer);
	RendererCreateUIResources(_renderer);

	return true;
}

global_f arena_t* 
RendererGetMemory()
{
	return g_renderer.memory;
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
		
	return RenderInitWindows(&g_renderer, params);
}

internal_f u32
hash_function_gpu_vertex(void *key, u32 key_size)
{
	gpu_vertex_t *vertex = (gpu_vertex_t*)key;	
	return vertex->u + vertex->v  + vertex->x + vertex->y + vertex->z;
}


global_f scene_proxy_t*
RendererCreateSceneProxy()
{
	// The first free slot (a destroyed mesh's), else a new one.
	scene_proxy_t *scene_proxy = 0;
	for(u32 idx = 0;
		idx < g_scene->current_scene_proxies;
		++idx)
	{
		if(!g_scene->scene_proxies[idx].b_in_use)
		{
			scene_proxy = &g_scene->scene_proxies[idx];
			break;
		}
	}
	if(!scene_proxy)
	{
		if(g_scene->current_scene_proxies >= g_scene->max_scene_proxies)
		{
			MAYORANA_LOG("RendererCreateSceneProxy: out of scene proxies (%u)", g_scene->max_scene_proxies);
			return 0;
		}
		scene_proxy = g_scene->scene_proxies + (g_scene->current_scene_proxies++);
	}

	// The proxy array comes from the renderer arena, which is used as scratch before: whatever was there must not
	// leak in (a garbage render_flags used to switch on the wireframe overlay on random meshes).
	scene_proxy->transform = TransformIdentity();
	scene_proxy->render_flags = 0;
	scene_proxy->entity_id = ENTITY_ID_NONE;
	scene_proxy->b_in_use = true;
	return scene_proxy;
}

/** Loads a PNG into a GPU texture. Render thread only (uses the immediate context to build the mipmaps).
 *
 * Mipmaps: smaller copies of the texture (1/2, 1/4, 1/8... down to 1x1). When a surface is far away or seen at
 * a grazing angle, many texels fall inside one screen pixel; without mipmaps the GPU picks one of them almost
 * at random and the texture shimmers and looks noisy. With mipmaps it reads the already averaged smaller copy.
 * World textures want them; pixel art sprites do not (they must stay sharp), so it is a parameter.
 *
 * Returns 0 if the file cannot be loaded, the mesh is then drawn without texture. */
internal_f ID3D11ShaderResourceView*
RendererCreateTextureFromPNG(renderer_t *r, arena_t *scratch, const char *path, b32 b_mipmaps)
{
	upng_t *png = upng_new_from_file(scratch, path);
	if(!png)
	{
		MAYORANA_LOG("Texture %s: file not found", path);
		return 0;
	}

	upng_decode(scratch, png);
	if(upng_get_error(png) != UPNG_EOK)
	{
		MAYORANA_LOG("Texture %s: PNG decode error %d", path, (s32)upng_get_error(png));
		return 0;
	}

	// The GPU texture is RGBA, 8 bits per channel. Other PNG layouts (RGB, grey...) would be read as garbage.
	if(upng_get_format(png) != UPNG_RGBA8)
	{
		MAYORANA_LOG("Texture %s: only RGBA 8 bit PNGs are supported (format %d)", path, (s32)upng_get_format(png));
		return 0;
	}

	u32 width = upng_get_width(png);
	u32 height = upng_get_height(png);
	const u8 *pixels = upng_get_buffer(png);

	D3D11_TEXTURE2D_DESC desc = {};
	desc.Width = width;
	desc.Height = height;
	desc.ArraySize = 1;
	// PNGs are painted in sRGB: with an _SRGB format the GPU turns them into linear colour when sampling.
	desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	desc.SampleDesc.Count = 1;

	ID3D11Texture2D *texture = 0;
	if(b_mipmaps)
	{
		/* MipLevels 0 = the whole chain down to 1x1. The GPU builds the smaller levels itself (GenerateMips),
		 * which needs the texture to be a render target and DEFAULT usage. Only level 0 is uploaded. */
		desc.MipLevels = 0;
		desc.Usage = D3D11_USAGE_DEFAULT;
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
		desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;

		if(FAILED(r->device->CreateTexture2D(&desc, 0, &texture)))
		{
			MAYORANA_LOG("Texture %s: could not create the GPU texture", path);
			return 0;
		}
		r->context->UpdateSubresource(texture, 0, 0, pixels, width * 4, 0);
	}
	else
	{
		desc.MipLevels = 1;
		desc.Usage = D3D11_USAGE_IMMUTABLE;
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

		D3D11_SUBRESOURCE_DATA data = {};
		data.pSysMem = pixels;
		data.SysMemPitch = width * 4; // RGBA8 = 4 bytes per pixel

		if(FAILED(r->device->CreateTexture2D(&desc, &data, &texture)))
		{
			MAYORANA_LOG("Texture %s: could not create the GPU texture", path);
			return 0;
		}
	}

	ID3D11ShaderResourceView *srv = 0;
	HRESULT hr = r->device->CreateShaderResourceView(texture, 0, &srv);
	texture->Release(); // the view keeps its own reference
	if(FAILED(hr))
	{
		MAYORANA_LOG("Texture %s: could not create the shader view", path);
		return 0;
	}

	if(b_mipmaps)
	{
		r->context->GenerateMips(srv);
	}

	return srv;
}

internal_f gpu_mesh_t
RendererCreateMeshFromasset(renderer_t *r, mesh_importer_data_t *importer_data, const char *_texture_name)
{	
	SCRATCH_ARENA(r->memory)
	
	u32 asset_max_verteces = importer_data->face_num * 3;
	gpu_mesh_t result = {};		
	
	
	scene_proxy_t *scene_proxy = RendererCreateSceneProxy();
	if(!scene_proxy)
	{
		// result.scene_proxy stays 0: the caller does not register the mesh.
		return result;
	}
	
	result.scene_proxy = scene_proxy;
	
	hash_map_t vertex_to_index_map /*gpu_vertex - u32*/ = HASH_MAP(temp_arena, asset_max_verteces, gpu_vertex_t, u32, hash_function_gpu_vertex);
	
	// Crating a buffer with the max verteces as the faces * 3, if none of the of the verteces are shared.
	gpu_vertex_t *temp_verteces = push_array(temp_arena, asset_max_verteces, gpu_vertex_t);
	u32 unique_verteces = 0;
	
	u32 *index_buffer = push_array(temp_arena, asset_max_verteces, u32);
	u32 indexes_num = 0;
	
	for(u32 face_idx = 0; face_idx < importer_data->face_num; ++face_idx)
	{
		face_t *face = &importer_data->faces[face_idx];
        
		{
			// VERTEX A
            vec3_t vertex = importer_data->verteces[face->a];
			gpu_vertex_t gpu_vertex_a = { };
			gpu_vertex_a.u = face->a_uv.u;
			gpu_vertex_a.v = face->a_uv.v;
			gpu_vertex_a.x = vertex.x;
			gpu_vertex_a.y = vertex.y;
			gpu_vertex_a.z = vertex.z;
			
			// TODO review this method in mayorana.
			// finding the vertex by uv only, if not found, then we fill the rest of the data.
			
			// we have found the vertex, that means we have already the vertex for it, find in the map and store in the index buffer,
			// if now found, add to the hash_map for later check and add the added index to the index buffer.
			u32 *found_idx = (u32*)hash_map_find(&vertex_to_index_map, &gpu_vertex_a, sizeof(gpu_vertex_t));
			if(!found_idx)
			{
				gpu_vertex_a.r = 1;
				gpu_vertex_a.g = 1;
				gpu_vertex_a.b = 1;
				gpu_vertex_a.a = 1;
                
				temp_verteces[unique_verteces] = gpu_vertex_a;
				HASH_MAP_ADD(vertex_to_index_map, gpu_vertex_t, u32, gpu_vertex_a, unique_verteces);
				
				// index buffer addition
				index_buffer[indexes_num++] = unique_verteces;
				
				unique_verteces++;
			}
			else
			{
				index_buffer[indexes_num++] = *found_idx;
			}
            
		}
		
		
		{
			// VERTEX B
            vec3_t vertex = importer_data->verteces[face->b];
			gpu_vertex_t gpu_vertex_b = { };
			gpu_vertex_b.u = face->b_uv.u;
			gpu_vertex_b.v = face->b_uv.v;
			gpu_vertex_b.x = vertex.x;
			gpu_vertex_b.y = vertex.y;
			gpu_vertex_b.z = vertex.z;
			
			// TODO review this method in mayorana.
			// finding the vertex by uv only, if not found, then we fill the rest of the data.
			u32 *found_idx = (u32*)hash_map_find(&vertex_to_index_map, &gpu_vertex_b, sizeof(gpu_vertex_t));
			if(!found_idx)
			{
				gpu_vertex_b.r = 1;
				gpu_vertex_b.g = 1;
				gpu_vertex_b.b = 1;
				gpu_vertex_b.a = 1;
				
				
				temp_verteces[unique_verteces] = gpu_vertex_b;
				HASH_MAP_ADD(vertex_to_index_map, gpu_vertex_t, u32, gpu_vertex_b, unique_verteces);
				
				index_buffer[indexes_num++] = unique_verteces;
				
				unique_verteces++;
			}
			else
			{
				index_buffer[indexes_num++] = *found_idx;
			}
			
		}
		
		
		{
			// VERTEX A
            vec3_t vertex = importer_data->verteces[face->c];			
			gpu_vertex_t gpu_vertex_c = { };
			gpu_vertex_c.u = face->c_uv.u;
			gpu_vertex_c.v = face->c_uv.v;
			gpu_vertex_c.x = vertex.x;
			gpu_vertex_c.y = vertex.y;
			gpu_vertex_c.z = vertex.z;
			
			// TODO review this method in mayorana.
			// finding the vertex by uv only, if not found, then we fill the rest of the data.
			u32 *found_idx = (u32*)hash_map_find(&vertex_to_index_map, &gpu_vertex_c, sizeof(gpu_vertex_t));
			if(!found_idx)
			{
				gpu_vertex_c.r = 1;
				gpu_vertex_c.g = 1;
				gpu_vertex_c.b = 1;
				gpu_vertex_c.a = 1;
				
				
				temp_verteces[unique_verteces] = gpu_vertex_c;
				HASH_MAP_ADD(vertex_to_index_map, gpu_vertex_t, u32, gpu_vertex_c, unique_verteces);
				
				index_buffer[indexes_num++] = unique_verteces;
				
				unique_verteces++;
			}
			else
			{
				index_buffer[indexes_num++] = *found_idx;
			}
			
		}
		
	}
	
    
	
	D3D11_BUFFER_DESC vb_desc = {};
	vb_desc.Usage = D3D11_USAGE_DEFAULT;
	vb_desc.ByteWidth = unique_verteces * sizeof(gpu_vertex_t);
	vb_desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	
	D3D11_SUBRESOURCE_DATA vb_data = {};
	vb_data.pSysMem = temp_verteces;
	
	r->device->CreateBuffer(&vb_desc, &vb_data, &result.vertex_buffer);
	
	
	// Build index buffer from faces	
	
	D3D11_BUFFER_DESC ib_desc = {};
	ib_desc.Usage = D3D11_USAGE_DEFAULT;
	ib_desc.ByteWidth = indexes_num * sizeof(u32);
	ib_desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
	
	
	D3D11_SUBRESOURCE_DATA ib_data = {};
	ib_data.pSysMem = index_buffer;
    
	r->device->CreateBuffer(&ib_desc, &ib_data, &result.index_buffer);
	
	result.vertex_count = unique_verteces;
	result.indexes_count = indexes_num;
	
	
	printf("verteces: %i, indexes: %i\n", unique_verteces, indexes_num);
    
	
	// TODO 
	result.texture_srv = RendererCreateTextureFromPNG(r, temp_arena, _texture_name, true);
	
	g_mesh_num++;
	

	return result;	
}

global_f void
RendererComputeImportedMesh(mesh_importer_data_t *importer_data, mesh_component_t *_mesh_component, transform_t *transform, const char* _texture_name, u32 entity_id, scene_proxy_set_t set_callback)
{
	renderer_t *renderer = &g_renderer;
				
	struct compute_imported_mesh_t
	{
		mesh_component_t *mesh_component;
		mesh_importer_data_t *importer_data;
		string_t texture_name;
		transform_t transform;
		u32 entity_id;
		scene_proxy_set_t set_callback;
	};
	
	command_t command = [](void *data)
	{
		compute_imported_mesh_t *args = (compute_imported_mesh_t*)data;
		
		gpu_mesh_t gpu_mesh = RendererCreateMeshFromasset(&g_renderer, args->importer_data, *args->texture_name);
		if(!gpu_mesh.scene_proxy)
		{
			// Out of proxies: the mesh is not drawn and the component keeps scene_proxy = 0. The import is over all
			// the same, so the engine must not keep waiting for it.
			MAYORANA_LOG("Mesh import: no scene proxy left, a mesh with texture %s will not be drawn", *args->texture_name);
			PlatformAtomicDecrement(&g_engine->shared_data.mesh_import_data.pending_importing_meshes);
			return;
		}
		
		gpu_mesh.scene_proxy->transform = args->transform;
		gpu_mesh.scene_proxy->entity_id = args->entity_id;
		u32 slot = (u32)(gpu_mesh.scene_proxy - g_scene->scene_proxies);
		g_renderer.gpu_meshes[slot] = gpu_mesh;
			
		args->mesh_component->scene_proxy = gpu_mesh.scene_proxy;
		PlatformAtomicDecrement(&g_engine->shared_data.mesh_import_data.pending_importing_meshes);
		
		args->set_callback(args->mesh_component);
	};
	
	
	if(compute_imported_mesh_t* args = 
	   (compute_imported_mesh_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(compute_imported_mesh_t)))
	{
		arena_t* buffer_arena = RenderMailBoxRequestMemoryArena(g_engine_reserver);				
		
		// TODO String Table
		string_t texture_name = STRING_V(buffer_arena, _texture_name);		
		
		args->mesh_component = _mesh_component;
		args->texture_name = texture_name;
		args->set_callback = set_callback;
		args->transform = *transform;
		args->entity_id = entity_id;
		
		args->importer_data = (mesh_importer_data_t*)push_size(buffer_arena, sizeof(mesh_importer_data_t));
		bytes_copy(args->importer_data, importer_data, sizeof(mesh_importer_data_t));
		
		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}				
}

global_f void
RendererDestroyMesh(mesh_component_t *component)
{
	struct destroy_mesh_t
	{
		mesh_component_t *component;
	};

	command_t command = [](void *data)
	{
		destroy_mesh_t *args = (destroy_mesh_t*)data;
		scene_proxy_t *proxy = args->component->scene_proxy;
		if(!proxy)
		{
			return; // never got a proxy (out of them): nothing was made
		}

		// The GPU memory goes back now: buffers and texture are this mesh's own (textures of meshes are not shared).
		u32 slot = (u32)(proxy - g_scene->scene_proxies);
		gpu_mesh_t *mesh = &g_renderer.gpu_meshes[slot];
		RendererReleaseResource((IUnknown**)&mesh->vertex_buffer);
		RendererReleaseResource((IUnknown**)&mesh->index_buffer);
		RendererReleaseResource((IUnknown**)&mesh->texture_srv);
		*mesh = {};
		proxy->b_in_use = false;
		args->component->scene_proxy = 0;
	};

	if(destroy_mesh_t *args = (destroy_mesh_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(destroy_mesh_t)))
	{
		args->component = component;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}

internal_f void
SetDebugColor(renderer_t* renderer, f32 r, f32 g, f32 b, f32 a, int use)
{
    D3D11_MAPPED_SUBRESOURCE mapped = {};
    renderer->context->Map(renderer->cb_debug, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
	
    constant_buffer_debug* cb = (constant_buffer_debug*)mapped.pData;
    cb->debugColor[0] = r;
    cb->debugColor[1] = g;
    cb->debugColor[2] = b;
    cb->debugColor[3] = a;
    cb->useDebugColor = use;
	
    renderer->context->Unmap(renderer->cb_debug, 0);
}

internal_f void
RenderGPUMesh(renderer_t *renderer, gpu_mesh_t* mesh, transform_t *transform, mat4_t* projTview)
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
	
    renderer->context->Unmap(renderer->cb_mvp, 0);
	
	// Basically setting the params to the registers passed to the shader
    renderer->context->VSSetConstantBuffers(0, 1, &renderer->cb_mvp);
	renderer->context->PSSetConstantBuffers(1, 1, &renderer->cb_debug);
	renderer->context->PSSetShaderResources(0, 1, &mesh->texture_srv);
	renderer->context->PSSetSamplers(0, 1, &renderer->sampler_world);
	
    // Draw
	renderer->context->DrawIndexed(mesh->indexes_count, 0, 0);
}

internal_f void
BeginFrame(renderer_t *_renderer)
{	
	// The scene is drawn into our multisampled scene image, the back buffer is only touched by the blit.
	_renderer->context->OMSetRenderTargets(1, &_renderer->scene_msaa_rtv, _renderer->depth_view);

	D3D11_VIEWPORT vp = { };
	vp.Width = (FLOAT)_renderer->backbuffer_width;
	vp.Height = (FLOAT)_renderer->backbuffer_height;
	vp.MinDepth = 0.0f;
	vp.MaxDepth = 1.0f;
	_renderer->context->RSSetViewports(1, &vp);

	float clear_color[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	_renderer->context->ClearRenderTargetView(_renderer->scene_msaa_rtv, clear_color);
	
	_renderer->context->ClearDepthStencilView(
											  _renderer->depth_view,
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



/** Copies the resolved scene image to the back buffer. Same size, so it is a 1:1 copy for now; this pass is
 * where post processing (bloom, tonemapping, colour grading) will be added. */
internal_f void
BlitSceneToBackBuffer(renderer_t *renderer)
{
	ID3D11DeviceContext *context = renderer->context;

	// With the flip model Present() unbinds the back buffer, so it is bound again every frame.
	// No depth buffer: the blit is a plain copy.
	context->OMSetRenderTargets(1, &renderer->target_view, 0);

	// The fullscreen triangle covers every pixel, no clear needed.
	D3D11_VIEWPORT vp = {};
	vp.Width = (FLOAT)renderer->backbuffer_width;
	vp.Height = (FLOAT)renderer->backbuffer_height;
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
	context->PSSetShaderResources(0, 1, &renderer->scene_resolved_srv);
	context->PSSetSamplers(0, 1, &renderer->sampler_point_clamp);

	context->Draw(3, 0);

	// Unbind the scene image: D3D11 does not allow a texture to be read and written at the same time,
	// and the resolve of the next frame writes into it.
	ID3D11ShaderResourceView *null_srv = 0;
	context->PSSetShaderResources(0, 1, &null_srv);
}

/** The UI of the frame (ui_draw.h) on top of the resolved scene image, batch by batch with its scissor. */
internal_f void
RenderUI(renderer_t *renderer, ui_draw_list_t *list)
{
	if((list->vertex_count == 0) || !renderer->ui_vs || !renderer->ui_ps || !renderer->ui_input_layout ||
	   !renderer->ui_vertex_buffer || !renderer->cb_ui || !renderer->ui_atlas_srv || !renderer->rs_ui ||
	   !renderer->scene_resolved_rtv)
	{
		return;
	}

	ID3D11DeviceContext *context = renderer->context;

	D3D11_MAPPED_SUBRESOURCE mapped = {};
	if(FAILED(context->Map(renderer->ui_vertex_buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
	{
		return;
	}
	bytes_copy(mapped.pData, list->vertices, sizeof(ui_vertex_t) * list->vertex_count);
	context->Unmap(renderer->ui_vertex_buffer, 0);

	f32 width = (f32)renderer->backbuffer_width;
	f32 height = (f32)renderer->backbuffer_height;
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
	context->OMSetRenderTargets(1, &renderer->scene_resolved_rtv, 0);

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
	context->PSSetShaderResources(0, 1, &renderer->ui_atlas_srv);
	context->PSSetSamplers(0, 1, &renderer->sampler_sprite); // point: pixel art font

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

		context->Draw(batch->vertex_count, batch->first_vertex);
	}

	ID3D11ShaderResourceView *null_srv = 0;
	context->PSSetShaderResources(0, 1, &null_srv); // the blit reads scene_resolved: it cannot stay bound as target
	ID3D11RenderTargetView *null_rtv = 0;
	context->OMSetRenderTargets(1, &null_rtv, 0);
	context->OMSetBlendState(0, blend_factor, 0xFFFFFFFF);
	context->OMSetDepthStencilState(0, 0);
	context->RSSetState(0);
}

internal_f void
EndFrame(renderer_t *_renderer, frame_data_t *frame)
{
	/* Resolve: average the 4 MSAA samples of every pixel into the normal (1 sample) scene image,
	 * the only one the blit and the screenshot can read. */
	_renderer->context->ResolveSubresource(_renderer->scene_resolved, 0, _renderer->scene_msaa, 0, RENDERER_SCENE_FORMAT);

	// UI after the resolve, straight on the 1-sample image: no MSAA averaging on text, and the screenshot has it.
	RenderUI(_renderer, &frame->ui_draw);
	
	if(_renderer->screenshot_pending)
	{
		RendererCaptureScreenshot(_renderer);
	}

	BlitSceneToBackBuffer(_renderer);
	_renderer->swap_chain->Present(1, 0);
}


internal_f void
RenderGrid(renderer_t *renderer, camera_t *camera, mat4_t *vp)
{
	if (!renderer->grid_vs || !renderer->grid_ps) 
	{
		return;
	}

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

/** Draws the scene seen from camera (the copy of this frame, never the live engine camera).
 * b_ids: ID buffer pass, the caller has set the id shaders: every mesh writes its entity id instead of its colour,
 * and the wireframe overlay (a look, not a shape) is skipped. Same geometry and matrices in both passes.
 * only_entity_id: ENTITY_ID_NONE = every mesh; otherwise only that entity's (the selection pass, with b_ids). */
internal_f void
RenderMeshes(renderer_t *renderer, camera_t *camera, b32 b_ids, u32 only_entity_id)
{
	f32 aspect = (f32)renderer->backbuffer_width / (f32)renderer->backbuffer_height;
	
	mat4_t projTview;
	CameraComputeViewProjection(camera, aspect, &projTview);

	// In slot order (creation order while nothing is destroyed); free slots are skipped.
	for(u32 slot = 0;
		slot < g_scene->current_scene_proxies;
		++slot)
	{
		gpu_mesh_t *mesh = &renderer->gpu_meshes[slot];
		if(!g_scene->scene_proxies[slot].b_in_use || !mesh->scene_proxy)
		{
			continue;
		}
		transform_t transform = mesh->scene_proxy->transform;
		u32 mesh_flags = mesh->scene_proxy->render_flags;
		if((only_entity_id != ENTITY_ID_NONE) && (mesh->scene_proxy->entity_id != only_entity_id))
		{
			continue;
		}

		if(b_ids)
		{
			// A mesh without an entity still writes depth (and 0): it hides what is behind it, it just cannot be picked.
			RendererSetDrawEntityId(renderer, mesh->scene_proxy->entity_id);
			renderer->context->RSSetState(renderer->rs_solid);
			renderer->context->OMSetDepthStencilState(nullptr, 0);
			RenderGPUMesh(renderer, mesh, &transform, &projTview);
			continue;
		}

		// SOLID PASS
		renderer->context->RSSetState(renderer->rs_solid);
		renderer->context->OMSetDepthStencilState(nullptr, 0);
		SetDebugColor(renderer, 0, 0, 0, 0, 0); // use vertex color
		RenderGPUMesh(renderer, mesh, &transform, &projTview);

		// WIREFRAME PASS
		if(HasFlag(mesh_flags, RendererFlag_WireFrame))
		{
			renderer->context->RSSetState(renderer->rs_wireframe);
			renderer->context->OMSetDepthStencilState(renderer->ds_wireframe_overlay, 0);
			SetDebugColor(renderer, 0, 0, 0, 1, 1); // white
			RenderGPUMesh(renderer, mesh, &transform, &projTview);
		}

		renderer->context->OMSetDepthStencilState(nullptr, 0);
	}
}


/** Draws the sprites (sprite_component_t). After the meshes, with depth test and depth write on like a solid object:
 * the alpha cut in the pixel shader means there is nothing half transparent to sort.
 * b_ids: ID buffer pass, each sprite writes its entity id (same quad, same alpha cut).
 * only_entity_id: as in RenderMeshes. */
internal_f void
RenderSprites(renderer_t *renderer, camera_t *camera, b32 b_ids, u32 only_entity_id)
{
	if(!renderer->sprite_vs || !renderer->sprite_ps || !renderer->cb_sprite || (g_scene->current_sprite_proxies == 0))
	{
		return;
	}

	f32 aspect = (f32)renderer->backbuffer_width / (f32)renderer->backbuffer_height;
	mat4_t view_projection;
	CameraComputeViewProjection(camera, aspect, &view_projection);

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
		sprite_texture_t *texture = &renderer->sprite_textures[sprite->texture];
		if(!texture->srv)
		{
			continue;
		}
		if((only_entity_id != ENTITY_ID_NONE) && (sprite->entity_id != only_entity_id))
		{
			continue;
		}

		renderer->context->PSSetShaderResources(0, 1, &texture->srv);
		if(b_ids)
		{
			RendererSetDrawEntityId(renderer, sprite->entity_id);
		}
		f32 width = CameraBillboardWidth(camera, sprite->height, texture->width, texture->height);
		billboard_quad_t quad = CameraComputeBillboard(camera, sprite->feet, width, sprite->height, SPRITE_DEPTH_BIAS);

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
		renderer->context->Unmap(renderer->cb_sprite, 0);

		renderer->context->Draw(enum_billboard_corner_num, 0);
	}
}

/** Debug shapes of this frame (debug_draw.h), last, on top of everything: no depth test, so a gizmo is never hidden
 * behind a crate. Inside the MSAA image, so their edges are smoothed like the rest of the scene.
 * b_ids: ID buffer pass, shapes write their pick id (0 = not pickable, discarded), no blending. */
internal_f void
RenderDebugDraw(renderer_t *renderer, frame_data_t *frame, b32 b_ids)
{
	debug_draw_list_t *list = &frame->debug_draw;
	if((list->vertex_count == 0) || !renderer->debug_vs || !renderer->debug_ps || !renderer->debug_input_layout ||
	   !renderer->debug_vertex_buffer || !renderer->cb_debug_draw)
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

	f32 aspect = (f32)renderer->backbuffer_width / (f32)renderer->backbuffer_height;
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
	context->OMSetDepthStencilState(renderer->ds_no_depth, 0);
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

	context->OMSetBlendState(0, blend_factor, 0xFFFFFFFF);
	context->OMSetDepthStencilState(0, 0);
}

/** Render thread: makes an answer visible to the engine. Older than the last one published = dropped. */
internal_f void
RendererPublishPick(renderer_t *renderer, u32 frame_number, u32 entity_id)
{
	if(frame_number <= renderer->pick_last_frame)
	{
		return;
	}
	renderer->pick_last_frame = frame_number;
	PlatformAtomicExchange64(&renderer->pick_result, (s64)(((u64)frame_number << 32) | (u64)entity_id));
}

global_f b32
RendererGetPickResult(u32 *entity_id, u32 *frame_number)
{
	u64 packed = (u64)PlatformAtomicLoad64(&g_renderer.pick_result);
	if(packed == 0)
	{
		return false; // frame numbers start at 1: a real answer is never 0
	}
	*entity_id = (u32)(packed & 0xFFFFFFFF);
	*frame_number = (u32)(packed >> 32);
	return true;
}

/** Render thread, every frame: reads the requests the GPU has finished, oldest first, without ever waiting. */
internal_f void
RendererReadPicks(renderer_t *renderer)
{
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
	if(!renderer->id_rtv || !renderer->id_depth_view || !renderer->id_vs || !renderer->id_ps || !renderer->cb_id)
	{
		return false;
	}
	return frame->pick.b_enabled || (frame->selected_entity_id != ENTITY_ID_NONE) || (frame->view == RenderView_Ids);
}

/** Render thread: the scene into the ID image (meshes and sprites, the debug shapes come later on their own). */
internal_f void
RenderIdScene(renderer_t *renderer, frame_data_t *frame)
{
	ID3D11DeviceContext *context = renderer->context;
	context->OMSetRenderTargets(1, &renderer->id_rtv, renderer->id_depth_view);

	// 0 everywhere = nothing. (For an integer image the clear values are converted to integers.)
	float clear_ids[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	context->ClearRenderTargetView(renderer->id_rtv, clear_ids);
	context->ClearDepthStencilView(renderer->id_depth_view, D3D11_CLEAR_DEPTH, 1.0f, 0);

	float blend_factor[4] = {};
	context->OMSetBlendState(0, blend_factor, 0xFFFFFFFF);

	// Meshes: same input layout and matrices as BeginFrame + RenderMeshes, id shaders.
	context->IASetInputLayout(renderer->input_layout);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(renderer->id_vs, 0, 0);
	context->PSSetShader(renderer->id_ps, 0, 0);
	RenderMeshes(renderer, &frame->camera, true, frame->isolated_entity_id);

	if(renderer->sprite_id_ps)
	{
		RenderSprites(renderer, &frame->camera, true, frame->isolated_entity_id);
	}
	context->OMSetDepthStencilState(0, 0);
}

/** Render thread: the selected entity alone into the selection depth buffer, depth only (no image: the pixel shaders
 * run just for the sprites' alpha cut, their output goes nowhere). */
internal_f void
RenderSelectionDepth(renderer_t *renderer, frame_data_t *frame)
{
	ID3D11DeviceContext *context = renderer->context;
	context->OMSetRenderTargets(0, 0, renderer->selection_depth_view);
	context->ClearDepthStencilView(renderer->selection_depth_view, D3D11_CLEAR_DEPTH, 1.0f, 0);

	context->IASetInputLayout(renderer->input_layout);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(renderer->id_vs, 0, 0);
	context->PSSetShader(0, 0, 0);
	RenderMeshes(renderer, &frame->camera, true, frame->selected_entity_id);

	if(renderer->sprite_id_ps)
	{
		RenderSprites(renderer, &frame->camera, true, frame->selected_entity_id);
	}
	context->OMSetDepthStencilState(0, 0);
}

/** Render thread: the pickable debug shapes (gizmo) on top of the ID image, then the requested pixel is copied to the
 * next free staging slot. */
internal_f void
RenderIdShapesAndPick(renderer_t *renderer, frame_data_t *frame)
{
	ID3D11DeviceContext *context = renderer->context;
	context->OMSetRenderTargets(1, &renderer->id_rtv, renderer->id_depth_view);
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
		((u32)pick->x < renderer->backbuffer_width) && ((u32)pick->y < renderer->backbuffer_height);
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
	context->CopySubresourceRegion(slot->staging, 0, 0, 0, 0, renderer->id_texture, 0, &box);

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
	context->OMSetRenderTargets(1, &renderer->scene_msaa_rtv, 0);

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
	if((frame->selected_entity_id == ENTITY_ID_NONE) || !renderer->outline_ps || !renderer->cb_outline ||
	   !renderer->id_depth_srv || !renderer->selection_depth_srv)
	{
		return;
	}

	RenderSelectionDepth(renderer, frame);

	// Tolerance from pixels to depth units: the orthographic depth is (distance - near) / (far - near).
	camera_t *camera = &frame->camera;
	f32 tolerance_world = RENDERER_SELECTION_OUTLINE_DEPTH_TOLERANCE_PIXELS *
		CameraWorldUnitsPerPixel(camera, renderer->backbuffer_height);

	D3D11_MAPPED_SUBRESOURCE mapped = {};
	if(FAILED(renderer->context->Map(renderer->cb_outline, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
	{
		return;
	}
	constant_buffer_outline *cb = (constant_buffer_outline*)mapped.pData;
	debug_color_t color = RENDERER_SELECTION_OUTLINE_COLOR;
	cb->radius = RENDERER_SELECTION_OUTLINE_RADIUS;
	cb->depth_tolerance = tolerance_world / (camera->far_z - camera->near_z);
	cb->width = renderer->backbuffer_width;
	cb->height = renderer->backbuffer_height;
	for(u32 channel = 0;
		channel < 4;
		++channel)
	{
		cb->color[channel] = (f32)((color >> (channel * 8)) & 0xFF) / 255.0f;
	}
	renderer->context->Unmap(renderer->cb_outline, 0);

	ID3D11ShaderResourceView *srvs[2] = { renderer->selection_depth_srv, renderer->id_depth_srv };
	RenderFullscreenOverScene(renderer, renderer->outline_ps, renderer->cb_outline, srvs, 2);
}

global_f void
RendererUpdate(engine_shared_data_t *engine_data)
{
	// Does nothing unless the window client size changed.
	u32 client_width, client_height;
	WindowGetClientSize(&g_engine->main_window, &client_width, &client_height);
	RendererResize(&g_renderer, client_width, client_height);
	
	// The frame the engine thread handed over: its data stays untouched while we draw it.
	frame_pipeline_t *pipeline = g_engine->frame_pipeline;
	frame_data_t *frame = &pipeline->buffers[pipeline->render_index];

	BeginFrame(&g_renderer);

	// The isolated view (editor): only that entity, and the grid to see it against.
	RenderMeshes(&g_renderer, &frame->camera, false, frame->isolated_entity_id);
	RenderSprites(&g_renderer, &frame->camera, false, frame->isolated_entity_id);
	
	// Debug overlay, drawn on top of everything (no depth test).
	if(frame->b_debug_grid || (frame->isolated_entity_id != ENTITY_ID_NONE))
	{
		f32 aspect = (f32)g_renderer.backbuffer_width / (f32)g_renderer.backbuffer_height;
		mat4_t view_projection;
		CameraComputeViewProjection(&frame->camera, aspect, &view_projection);
		RenderGrid(&g_renderer, &frame->camera, &view_projection);
	}

	// Answers the GPU already finished: first, so their slots are free for this frame's request.
	RendererReadPicks(&g_renderer);

	b32 b_ids = RendererFrameNeedsIds(&g_renderer, frame);
	if(b_ids)
	{
		RenderIdScene(&g_renderer, frame);
		RenderSelectionOutline(&g_renderer, frame);
	}

	// The ID passes leave their own image bound: back to the scene image for the debug shapes.
	g_renderer.context->OMSetRenderTargets(1, &g_renderer.scene_msaa_rtv, g_renderer.depth_view);
	RenderDebugDraw(&g_renderer, frame, false);

	if(b_ids)
	{
		RenderIdShapesAndPick(&g_renderer, frame);

		// ID view: the scene image is replaced by the ID image in colours (before the resolve: screenshots show it).
		if((frame->view == RenderView_Ids) && g_renderer.id_view_ps && g_renderer.id_srv)
		{
			RenderFullscreenOverScene(&g_renderer, g_renderer.id_view_ps, 0, &g_renderer.id_srv, 1);
		}
	}
	
	EndFrame(&g_renderer, frame);
}
