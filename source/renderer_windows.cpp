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
	
	ID3D11Texture2D *depth_buffer;
	ID3D11DepthStencilView *depth_view;
	
	// Size of the swap chain back buffer (= window client area). Only the render thread touches it after init.
	u32 backbuffer_width;
	u32 backbuffer_height;
	ID3D11DepthStencilState* ds_wireframe_overlay;
	
	// mvp -> model/view/projection
	ID3D11Buffer *cb_mvp;	
	ID3D11Buffer *cb_debug;
	
	ID3D11RasterizerState *rs_wireframe;
	ID3D11RasterizerState *rs_solid;	
	
	list_t gpu_meshes; // gpu_mesh_t
	
	
	/// TEST-> TODO: Add to the texture manager.
	ID3D11SamplerState *sampler;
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

/** Creates the views that depend on the back buffer size: render target view of the back buffer + depth buffer. */
internal_f bool
RendererCreateSizeDependentResources(renderer_t *renderer, u32 width, u32 height)
{
	// Get the memory for the entire screen.
	ID3D11Texture2D* backbuffer = 0;
	HRESULT hr = renderer->swap_chain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&backbuffer);
	if(FAILED(hr))
	{
		return false;
	}
	
	// create a render view target for this memory, so we can modify it.
	hr = renderer->device->CreateRenderTargetView(backbuffer, 0, &renderer->target_view);
	
	// Decrease the memory reference count, the view keeps its own reference.
	backbuffer->Release();
	if(FAILED(hr))
	{
		return false;
	}
	
	// The depth buffer has to match the back buffer size.
	D3D11_TEXTURE2D_DESC depth_desc = { };
	depth_desc.Width = width;
	depth_desc.Height = height;
	depth_desc.MipLevels = 1;
	depth_desc.ArraySize = 1;
	depth_desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	depth_desc.SampleDesc.Count = 1;
	depth_desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
	
	hr = renderer->device->CreateTexture2D(&depth_desc, 0, &renderer->depth_buffer);
	if(FAILED(hr))
	{
		return false;
	}
	
	hr = renderer->device->CreateDepthStencilView(renderer->depth_buffer, 0, &renderer->depth_view);
	if(FAILED(hr))
	{
		return false;
	}
	
	renderer->backbuffer_width = width;
	renderer->backbuffer_height = height;
	
	return true;
}

internal_f void
RendererReleaseSizeDependentResources(renderer_t *renderer)
{
	// Nothing can stay bound to the back buffer when the swap chain resizes it.
	renderer->context->OMSetRenderTargets(0, 0, 0);
	
	if(renderer->target_view)  { renderer->target_view->Release();  renderer->target_view = 0; }
	if(renderer->depth_view)   { renderer->depth_view->Release();   renderer->depth_view = 0; }
	if(renderer->depth_buffer) { renderer->depth_buffer->Release(); renderer->depth_buffer = 0; }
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
											   D3D_DRIVER_TYPE_HARDWARE,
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
	
	
	// Back buffer render target + depth buffer. They are bound every frame in BeginFrame.
	if(!RendererCreateSizeDependentResources(_renderer, _params.width, _params.height))
	{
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
	
	
	// Texture Sampler
	{
		D3D11_SAMPLER_DESC samp = {};
		samp.Filter =D3D11_FILTER_MIN_MAG_MIP_LINEAR;
		samp.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
		samp.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
		samp.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
		samp.ComparisonFunc = D3D11_COMPARISON_NEVER;
		samp.MinLOD = 0;
		samp.MaxLOD = D3D11_FLOAT32_MAX;
		
		_renderer->device->CreateSamplerState(&samp, &_renderer->sampler);
	}
	
	
	_renderer->gpu_meshes.size = 0;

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
	if(g_scene->current_scene_proxies + 1 >= g_scene->max_scene_proxies)
	{
		// TODO LOG
		return 0;
	}
	
	scene_proxy_t *scene_proxy = g_scene->scene_proxies + (g_scene->current_scene_proxies++);	
	return scene_proxy;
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
		printf(" Out of scene proxies... Take a look at the scene...\n");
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
	upng_t *png= upng_new_from_file(temp_arena, _texture_name);
	if(png)
	{
		upng_decode(temp_arena, png);
		u32 width = upng_get_width(png);
		u32 height = upng_get_height(png);
		u8* pixels = (u8*)upng_get_buffer(png);
		
		D3D11_TEXTURE2D_DESC tex_desc = { };
		tex_desc.Width = width;
		tex_desc.Height = height;
		tex_desc.MipLevels = 1;
		tex_desc.ArraySize = 1;
		tex_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		tex_desc.SampleDesc.Count = 1;
		tex_desc.Usage = D3D11_USAGE_IMMUTABLE;
		tex_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		
		D3D11_SUBRESOURCE_DATA tex_data = {};
		tex_data.pSysMem = pixels;
		tex_data.SysMemPitch = width * 4; // RGBA8 = 4 bytes per pixel;
		
		ID3D11Texture2D *texture = 0;
		r->device->CreateTexture2D(&tex_desc, &tex_data, &texture);
		r->device->CreateShaderResourceView(texture, 0, &result.texture_srv);
		
		texture->Release();
		
	}
	
	g_mesh_num++;
	

	return result;	
}

global_f void
RendererComputeImportedMesh(mesh_importer_data_t *importer_data, mesh_component_t *_mesh_component, transform_t *transform, const char* _texture_name, scene_proxy_set_t set_callback)
{
	renderer_t *renderer = &g_renderer;
				
	struct compute_imported_mesh_t
	{
		mesh_component_t *mesh_component;
		mesh_importer_data_t *importer_data;
		string_t texture_name;
		transform_t transform;
		scene_proxy_set_t set_callback;
	};
	
	command_t command = [](void *data)
	{
		compute_imported_mesh_t *args = (compute_imported_mesh_t*)data;
		
		gpu_mesh_t gpu_mesh = RendererCreateMeshFromasset(&g_renderer, args->importer_data, *args->texture_name);
		gpu_mesh.scene_proxy->transform = args->transform;
		LIST_ADD(g_renderer.memory, g_renderer.gpu_meshes, gpu_mesh, gpu_mesh_t);	
			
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
		
		args->importer_data = (mesh_importer_data_t*)push_size(buffer_arena, sizeof(mesh_importer_data_t));
		bytes_copy(args->importer_data, importer_data, sizeof(mesh_importer_data_t));
		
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
	renderer->context->PSSetSamplers(0, 1, &renderer->sampler);
	
    // Draw
	renderer->context->DrawIndexed(mesh->indexes_count, 0, 0);
}

internal_f void
BeginFrame(renderer_t *_renderer)
{	
	// With the flip model Present() unbinds the back buffer, so the render target and the viewport
	// are bound again at the start of every frame.
	_renderer->context->OMSetRenderTargets(1, &_renderer->target_view, _renderer->depth_view);
	
	D3D11_VIEWPORT vp = { };
	vp.Width = (FLOAT)_renderer->backbuffer_width;
	vp.Height = (FLOAT)_renderer->backbuffer_height;
	vp.MinDepth = 0.0f;
	vp.MaxDepth = 1.0f;
	_renderer->context->RSSetViewports(1, &vp);
	
	float clear_color[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	_renderer->context->ClearRenderTargetView(_renderer->target_view, clear_color);
	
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



internal_f void
EndFrame(renderer_t *_renderer)
{
	_renderer->swap_chain->Present(1, 0);
}


internal_f void
RenderGrid(renderer_t *renderer, mat4_t *vp)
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
	cb->cam_pos[0] = g_engine_camera->position.x;
	cb->cam_pos[1] = g_engine_camera->position.y;
	cb->cam_pos[2] = g_engine_camera->position.z;
	cb->cam_pos[3] = 0.0f;
	cb->cam_target[0] = g_engine_camera->target.x;
	cb->cam_target[1] = g_engine_camera->target.y;
	cb->cam_target[2] = g_engine_camera->target.z;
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

internal_f void
RenderMeshes(renderer_t *renderer)
{
	mat4_t view, proj;
	
	Mat4LookAtLH(&view,
                 g_engine_camera->position,
                 g_engine_camera->target,
                 g_engine_camera->up);
	
    f32 aspect = (f32)renderer->backbuffer_width / (f32)renderer->backbuffer_height;
	
	
	// Camera Zoom
	f32 cam_world_h = 30;
	f32 cam_world_w = cam_world_h * aspect;
	
    Mat4OrthographicLH(&proj,
					   cam_world_w,
					   cam_world_h,
					   g_engine_camera->near_z,
					   g_engine_camera->far_z);
	
	mat4_t projTview;
	Mat4Mul(&projTview, &proj, &view);

	// we will just render the list in this case.For now this is what I have, is not cache friendly neither optimal, but is fine for now.
	gpu_mesh_t *mesh = 0;
	LIST_FOREACH(gpu_mesh_t, mesh, renderer->gpu_meshes)
	{
		transform_t transform = mesh->scene_proxy->transform;
		u32 mesh_flags = mesh->scene_proxy->render_flags;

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

	RenderGrid(renderer, &projTview);
}


global_f void
RendererUpdate(engine_shared_data_t *engine_data)
{
	// Does nothing unless the window client size changed.
	u32 client_width, client_height;
	WindowGetClientSize(&g_engine->main_window, &client_width, &client_height);
	RendererResize(&g_renderer, client_width, client_height);
	
	BeginFrame(&g_renderer);
	
	RenderMeshes(&g_renderer);
	
	EndFrame(&g_renderer);
}
