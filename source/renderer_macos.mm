/* date = December 19th 2026 */

/* renderer.h for macOS: Metal. The same pipeline as renderer_windows.cpp, step by step (context/renderer.md, light.md):
 *   shadow maps -> reflection -> scene (MSAA 4x, HDR) -> ids / outline -> debug shapes -> resolve -> bloom + compose ->
 *   UI -> screenshot -> copy to the window.
 * The logic that is not of the graphics API (picking slots, which lights cast shadows, the sprites' numbers, the constants) is
 * a copy of the D3D11 one, decided like that for the port (ROADMAP: a common file later). A fix in one goes to the other.
 *
 * Why Metal looks so much like D3D11 here: depth goes 0..1, clip space y goes up, textures and the viewport start at the top
 * left. The matrices and every number the CPU computes are the same. What changes:
 *   - There are no loose states: a "pipeline state" is shaders + formats of the images + blending, made once at init
 *     (k_renderer_pipelines). The depth test is apart (depth stencil states).
 *   - Drawing happens inside a "render pass": the images it draws into, and whether they are cleared at its start and kept at
 *     its end. Changing images = a new pass (RendererBeginPass).
 *   - Small constants go with each draw (setVertexBytes / setFragmentBytes), copied when the draw is recorded: nothing to map.
 *   - The MSAA resolve is the end of a pass (MultisampleResolve), and a depth buffer can be read by a shader as it is.
 *   - The shaders are the .metal files of data/metal/, compiled when the engine starts like the HLSL ones (D3DCompileFromFile).
 *
 * Memory: Metal objects are the OS's (as D3D11's are), not from our arenas. Manual retain / release: what a new* method
 * returns is ours and is released when it goes. */

struct vertex_t
{
	f32 x, y, z;
	f32 r, g, b, a;
};

// The geometry of a mesh, once in GPU memory however many proxies draw it.
struct gpu_mesh_t
{
	id<MTLBuffer> vertex_buffer;
	id<MTLBuffer> index_buffer;

	u32 vertex_count;
	u32 indexes_count;

	// The sphere around it (its own units): what cannot be seen from a light is not drawn in its shadows.
	vec3_t centre;
	f32 radius;
};

struct gpu_vertex_t
{
	f32 x, y, z;
	f32 r, g, b, a;
	f32 u, v;
};

struct gpu_texture_t
{
	id<MTLTexture> texture; // 0 if the file could not be loaded: sprites are not drawn, meshes are black
	u32 width;
	u32 height;
};

// Frames the CPU may record while the GPU still draws older ones. The buffers rewritten every frame (UI, debug shapes) have
// one copy each: the GPU reads one while the CPU writes another (D3D11's WRITE_DISCARD does that by itself).
#define RENDERER_FRAMES_IN_FLIGHT 3

// The GPU runs some frames behind: one slot more than that keeps a request going every frame while the older ones finish.
#define RENDERER_PICK_SLOTS 4

struct renderer_pick_slot_t
{
	id<MTLBuffer> buffer; // 4 bytes the CPU can read: the id of the pixel
	u32 serial;           // renderer_t::frame_serial of the frame that copied it
	u32 frame_number;     // the request it holds
	b32 b_pending;        // copied, not read yet
};

struct renderer_bloom_level_t
{
	id<MTLTexture> texture;
	u32 width;
	u32 height;
};

#define RENDERER_REFLECTION_DIVISOR 1 // how much smaller than the window the reflection is. 2 = a third of its time, but far signs cannot be read in it

#define RENDERER_SHADOW_SIZE    512  // pixels of each side of a face

#define RENDERER_BLOOM_LEVELS   6    // the smallest is 1/64 of the window: how far the glow goes
#define RENDERER_BLOOM_STRENGTH 0.35f

#define RENDERER_MSAA_SAMPLES 4

// The scene while it is drawn: 16 bit floats, linear. A light or a neon can be brighter than white, and how much brighter is
// what makes the glow: in the 0..1 of a normal image it would be lost.
#define RENDERER_HDR_FORMAT MTLPixelFormatRGBA16Float

// The finished image. sRGB: writing linear colour stores it sRGB encoded, reading gives linear back.
#define RENDERER_SCENE_FORMAT MTLPixelFormatRGBA8Unorm_sRGB

// The window's (CAMetalLayer, window_macos.mm). Same colours as the scene image: only the order of the bytes changes.
#define RENDERER_DRAWABLE_FORMAT MTLPixelFormatBGRA8Unorm_sRGB

// Depth: 32 bit float (Apple GPUs have no 24 bit depth). The shadows: 16 bits are enough for a few meters.
#define RENDERER_DEPTH_FORMAT  MTLPixelFormatDepth32Float
#define RENDERER_SHADOW_FORMAT MTLPixelFormatDepth16Unorm

/** What the scene is being drawn for (RenderMeshes, RenderSprites). */
enum enum_draw_pass
{
	DrawPass_Screen,
	DrawPass_Ids,        // the hidden image of entity ids (or, with no image in the pass, the depth of the selection)
	DrawPass_Reflection  // upside down, for the wet ground
};

enum enum_bloom_mode // BLOOM_* in bloom_ps.metal
{
	BloomMode_Bright,
	BloomMode_Down,
	BloomMode_Up,
};

/////////////////////
//// Shaders and pipelines (tables: a new one is a row)

enum enum_renderer_shader
{
	RendererShader_None,
	RendererShader_TriangleVS,
	RendererShader_TrianglePS,
	RendererShader_IdVS,
	RendererShader_IdPS,
	RendererShader_SpriteVS,
	RendererShader_SpritePS,
	RendererShader_SpriteIdPS,
	RendererShader_DebugVS,
	RendererShader_DebugPS,
	RendererShader_DebugIdPS,
	RendererShader_BlitVS,
	RendererShader_BlitPS,
	RendererShader_BloomPS,
	RendererShader_ComposePS,
	RendererShader_GridVS,
	RendererShader_GridPS,
	RendererShader_OutlinePS,
	RendererShader_IdViewPS,
	RendererShader_UIVS,
	RendererShader_UIPS,

	RendererShader_Num
};

struct renderer_shader_desc_t
{
	u32 shader; // enum_renderer_shader
	char *name; // data/metal/<name>.metal, and its function is called the same
};

static const renderer_shader_desc_t k_renderer_shaders[] =
{
	{ RendererShader_None,       0              },
	{ RendererShader_TriangleVS, "triangle_vs"  },
	{ RendererShader_TrianglePS, "triangle_ps"  },
	{ RendererShader_IdVS,       "id_vs"        },
	{ RendererShader_IdPS,       "id_ps"        },
	{ RendererShader_SpriteVS,   "sprite_vs"    },
	{ RendererShader_SpritePS,   "sprite_ps"    },
	{ RendererShader_SpriteIdPS, "sprite_id_ps" },
	{ RendererShader_DebugVS,    "debug_vs"     },
	{ RendererShader_DebugPS,    "debug_ps"     },
	{ RendererShader_DebugIdPS,  "debug_id_ps"  },
	{ RendererShader_BlitVS,     "blit_vs"      },
	{ RendererShader_BlitPS,     "blit_ps"      },
	{ RendererShader_BloomPS,    "bloom_ps"     },
	{ RendererShader_ComposePS,  "compose_ps"   },
	{ RendererShader_GridVS,     "grid_vs"      },
	{ RendererShader_GridPS,     "grid_ps"      },
	{ RendererShader_OutlinePS,  "outline_ps"   },
	{ RendererShader_IdViewPS,   "id_view_ps"   },
	{ RendererShader_UIVS,       "ui_vs"        },
	{ RendererShader_UIPS,       "ui_ps"        },
};
static_assert((ArrayCount(k_renderer_shaders)) == RendererShader_Num, "One row per shader, in enum order");

#define RENDERER_SHADER_SOURCE_MAX Kilobyte(256) // a shader with its includes

enum enum_renderer_vertex_layout
{
	RendererVertexLayout_None,  // the vertex shader makes its vertices from their number
	RendererVertexLayout_Mesh,  // gpu_vertex_t
	RendererVertexLayout_Debug, // debug_vertex_t
	RendererVertexLayout_UI,    // ui_vertex_t
};

enum enum_renderer_color
{
	RendererColor_None,     // depth only
	RendererColor_HDR,      // the scene, the reflection, the glow
	RendererColor_Ids,      // R32Uint
	RendererColor_Scene,    // the finished image
	RendererColor_Drawable, // the window
};

enum enum_renderer_depth
{
	RendererDepth_None,
	RendererDepth_Depth,  // RENDERER_DEPTH_FORMAT
	RendererDepth_Shadow, // RENDERER_SHADOW_FORMAT
};

enum enum_renderer_blend
{
	RendererBlend_None,
	RendererBlend_Alpha, // what is drawn over what is there, by its alpha
	RendererBlend_Add,   // what is drawn added to what is there
};

enum enum_renderer_pipeline
{
	RendererPipeline_MeshScreen,
	RendererPipeline_MeshReflection,
	RendererPipeline_MeshIds,
	RendererPipeline_MeshDepth,         // the selection's depth
	RendererPipeline_MeshShadow,
	RendererPipeline_SpriteScreen,
	RendererPipeline_SpriteReflection,
	RendererPipeline_SpriteIds,
	RendererPipeline_SpriteDepth,       // the selection's depth: the shader only cuts by alpha
	RendererPipeline_Grid,
	RendererPipeline_DebugScreen,
	RendererPipeline_DebugIds,
	RendererPipeline_WorldOverlay,      // debug shapes with the scene's depth (frame_data_t::world_overlay)
	RendererPipeline_OutlineOverScene,
	RendererPipeline_IdViewOverScene,
	RendererPipeline_Bloom,
	RendererPipeline_BloomAdd,
	RendererPipeline_Compose,
	RendererPipeline_UI,
	RendererPipeline_Blit,

	RendererPipeline_Num
};

struct renderer_pipeline_desc_t
{
	u32 pipeline;      // enum_renderer_pipeline
	u32 vertex_shader; // enum_renderer_shader
	u32 pixel_shader;  // RendererShader_None = depth only
	u32 vertex_layout; // enum_renderer_vertex_layout
	u32 color;         // enum_renderer_color
	b32 b_msaa;        // drawn into the scene image (renderer_t::msaa_samples)
	u32 depth;         // enum_renderer_depth
	u32 blend;         // enum_renderer_blend
};

static const renderer_pipeline_desc_t k_renderer_pipelines[] =
{
	{ RendererPipeline_MeshScreen,       RendererShader_TriangleVS, RendererShader_TrianglePS, RendererVertexLayout_Mesh,  RendererColor_HDR,      true,  RendererDepth_Depth,  RendererBlend_None  },
	{ RendererPipeline_MeshReflection,   RendererShader_TriangleVS, RendererShader_TrianglePS, RendererVertexLayout_Mesh,  RendererColor_HDR,      false, RendererDepth_Depth,  RendererBlend_None  },
	{ RendererPipeline_MeshIds,          RendererShader_IdVS,       RendererShader_IdPS,       RendererVertexLayout_Mesh,  RendererColor_Ids,      false, RendererDepth_Depth,  RendererBlend_None  },
	{ RendererPipeline_MeshDepth,        RendererShader_IdVS,       RendererShader_None,       RendererVertexLayout_Mesh,  RendererColor_None,     false, RendererDepth_Depth,  RendererBlend_None  },
	{ RendererPipeline_MeshShadow,       RendererShader_IdVS,       RendererShader_None,       RendererVertexLayout_Mesh,  RendererColor_None,     false, RendererDepth_Shadow, RendererBlend_None  },
	{ RendererPipeline_SpriteScreen,     RendererShader_SpriteVS,   RendererShader_SpritePS,   RendererVertexLayout_None,  RendererColor_HDR,      true,  RendererDepth_Depth,  RendererBlend_None  },
	{ RendererPipeline_SpriteReflection, RendererShader_SpriteVS,   RendererShader_SpritePS,   RendererVertexLayout_None,  RendererColor_HDR,      false, RendererDepth_Depth,  RendererBlend_None  },
	{ RendererPipeline_SpriteIds,        RendererShader_SpriteVS,   RendererShader_SpriteIdPS, RendererVertexLayout_None,  RendererColor_Ids,      false, RendererDepth_Depth,  RendererBlend_None  },
	{ RendererPipeline_SpriteDepth,      RendererShader_SpriteVS,   RendererShader_SpriteIdPS, RendererVertexLayout_None,  RendererColor_None,     false, RendererDepth_Depth,  RendererBlend_None  },
	{ RendererPipeline_Grid,             RendererShader_GridVS,     RendererShader_GridPS,     RendererVertexLayout_None,  RendererColor_HDR,      true,  RendererDepth_Depth,  RendererBlend_Alpha },
	{ RendererPipeline_DebugScreen,      RendererShader_DebugVS,    RendererShader_DebugPS,    RendererVertexLayout_Debug, RendererColor_HDR,      true,  RendererDepth_None,   RendererBlend_Alpha },
	{ RendererPipeline_DebugIds,         RendererShader_DebugVS,    RendererShader_DebugIdPS,  RendererVertexLayout_Debug, RendererColor_Ids,      false, RendererDepth_Depth,  RendererBlend_None  },
	{ RendererPipeline_WorldOverlay,     RendererShader_DebugVS,    RendererShader_DebugPS,    RendererVertexLayout_Debug, RendererColor_HDR,      true,  RendererDepth_Depth,  RendererBlend_Alpha },
	{ RendererPipeline_OutlineOverScene, RendererShader_BlitVS,     RendererShader_OutlinePS,  RendererVertexLayout_None,  RendererColor_HDR,      true,  RendererDepth_None,   RendererBlend_None  },
	{ RendererPipeline_IdViewOverScene,  RendererShader_BlitVS,     RendererShader_IdViewPS,   RendererVertexLayout_None,  RendererColor_HDR,      true,  RendererDepth_None,   RendererBlend_None  },
	{ RendererPipeline_Bloom,            RendererShader_BlitVS,     RendererShader_BloomPS,    RendererVertexLayout_None,  RendererColor_HDR,      false, RendererDepth_None,   RendererBlend_None  },
	{ RendererPipeline_BloomAdd,         RendererShader_BlitVS,     RendererShader_BloomPS,    RendererVertexLayout_None,  RendererColor_HDR,      false, RendererDepth_None,   RendererBlend_Add   },
	{ RendererPipeline_Compose,          RendererShader_BlitVS,     RendererShader_ComposePS,  RendererVertexLayout_None,  RendererColor_Scene,    false, RendererDepth_None,   RendererBlend_None  },
	{ RendererPipeline_UI,               RendererShader_UIVS,       RendererShader_UIPS,       RendererVertexLayout_UI,    RendererColor_Scene,    false, RendererDepth_None,   RendererBlend_Alpha },
	{ RendererPipeline_Blit,             RendererShader_BlitVS,     RendererShader_BlitPS,     RendererVertexLayout_None,  RendererColor_Drawable, false, RendererDepth_None,   RendererBlend_None  },
};
static_assert((ArrayCount(k_renderer_pipelines)) == RendererPipeline_Num, "One row per pipeline, in enum order");

enum enum_renderer_depth_state
{
	RendererDepthState_Default,          // test (nearer wins) and write: solid things
	RendererDepthState_WireframeOverlay, // test (nearer or equal), no write
	RendererDepthState_None,             // no test, no write: always on top

	RendererDepthState_Num
};

/////////////////////
//// GPU times (TRACE_GPU)

/* What the GPU takes, only while somebody records. A frame is measured in units, each one with its begin and end on the GPU:
 *  - Counters (decided 2026-12-20; Apple GPUs: MTLCounterSamplingPointAtStageBoundary): the GPU writes the time at the start and
 *    the end of the vertex and fragment work of every pass (a blit: of its encoder) into a sample buffer. A unit is a pass; a
 *    TRACE_GPU boundary only ends the pass's encoder (the pass goes on in a new one). The frame stays ONE command buffer: nothing
 *    in it waits for the CPU or the screen.
 *  - Split (a GPU without them: AMD or Intel Macs): Metal only says when each command buffer began and ended, so every TRACE_GPU
 *    boundary ends the command buffer and starts another (RendererSplit). A unit is a command buffer.
 * Either way the GPU row of the trace is what the GPU WORKED: where it waited between units (the CPU asking the window for an
 * image, the screen) is left out. Nothing changes on screen; it only costs while recording. Read some frames later, never
 * waiting. */
#define RENDERER_GPU_TIMER_FRAMES     8
#define RENDERER_GPU_TIMER_SCOPES     32  // TRACE_GPUs in a frame
#define RENDERER_GPU_TIMER_DEPTH      8
#define RENDERER_GPU_TIMER_UNITS      256 // passes (or command buffers) of a frame: the shadows are a pass per face of each light
#define RENDERER_GPU_SAMPLES_PER_UNIT 4   // start and end of the vertex work, start and end of the fragment work (a blit: 2)
#define RENDERER_GPU_CALIBRATION_MS   20.0 // the first measure of the GPU's clock against the CPU's, when the renderer starts

struct renderer_gpu_scope_times_t
{
	u32 name;
	char *text;
	u32 depth;
	u32 begin; // the unit it begins with (renderer_gpu_frame_t::begins)
	u32 end;   // the one it ends with (before begin: none, it did no work on the GPU)
};

struct renderer_gpu_frame_t
{
	f64 begins[RENDERER_GPU_TIMER_UNITS]; // seconds of the GPU, of each unit, written when the GPU is done
	f64 ends[RENDERER_GPU_TIMER_UNITS];
	u8 b_blit[RENDERER_GPU_TIMER_UNITS];  // counters: the unit is a blit (2 samples, not 4)
	u32 buffer_count;            // units
	u32 needed;                  // completions it waits for: its command buffers (split), or 1 (counters)
	volatile s32 completed;      // of them, done (written by Metal's thread)
	renderer_gpu_scope_times_t scopes[RENDERER_GPU_TIMER_SCOPES]; // in the order they ended
	u32 scope_count;
	u32 frame_number;
	u32 session;   // trace_t::recording when it was drawn
	u64 cpu_begin; // when the CPU began to send it
	b32 b_pending; // the GPU has not finished it yet
	id<MTLCounterSampleBuffer> samples; // counters: where the GPU writes the times of its passes
	u64 gpu_floor; // counters: the GPU's clock when the CPU began it; a sample before it is one of another frame, never written now
};

struct renderer_gpu_timer_t
{
	renderer_gpu_frame_t frames[RENDERER_GPU_TIMER_FRAMES];
	u32 next;                                  // the one the next frame takes = the oldest
	renderer_gpu_frame_t *current;             // the one being drawn, 0 = it is not measured
	renderer_gpu_scope_times_t open[RENDERER_GPU_TIMER_DEPTH];
	u32 open_count;                            // also the ones that did not fit
	u64 last_end;                              // in CPU ticks: where the last frame was put
	u32 last_session;
	b32 b_counters;                            // the GPU writes the times of its passes (see above); if not, split
	u64 anchor_gpu;                            // counters: the GPU's clock against the CPU's, measured from the start
	f64 anchor_ms;
	f64 ns_per_tick;                           // of the GPU's clock
};

/////////////////////
//// The renderer

/* The images a render pass draws into, and what it does with them at its start and its end. */
struct renderer_pass_t
{
	id<MTLTexture> color;    // 0 = depth only
	id<MTLTexture> depth;    // 0 = no depth
	u32 depth_slice;         // of an array (the faces of the shadow cubes)
	id<MTLTexture> resolve;  // the MSAA color is averaged into this one at the end (the resolve)
	b32 b_clear_color;
	f32 clear_color[4];
	b32 b_clear_depth;
	b32 b_active;            // a pass is set: draws go to it (its encoder is made when the first one comes)
};

struct renderer_addon_upload_t
{
	id<MTLBuffer> pixels; // a copy of the mask, until the next frame copies it into its layer
	u32 shape;
};

struct renderer_t
{
	arena_t *memory;

	id<MTLDevice> device;
	id<MTLCommandQueue> queue;
	CAMetalLayer *layer;
	window_t *window;

	id<MTLLibrary> libraries[RendererShader_Num];
	id<MTLFunction> functions[RendererShader_Num];
	id<MTLRenderPipelineState> pipelines[RendererPipeline_Num];
	id<MTLDepthStencilState> depth_states[RendererDepthState_Num];

	// The frame being recorded. Its command buffer is the last of the frame; while recording the telemetry there are more
	// (RendererSplit).
	dispatch_semaphore_t frames_semaphore; // RENDERER_FRAMES_IN_FLIGHT: a frame waits for the one that used its copies
	u32 frame_slot;                         // which copy of the per frame buffers
	u32 frame_serial;                       // frames sent so far
	volatile u32 completed_serial;          // the last one the GPU finished (written by Metal's thread)
	id<MTLCommandBuffer> command_buffer;
	id<MTLRenderCommandEncoder> encoder;
	renderer_pass_t pass;

	/* The 3D scene is not drawn straight into the window: it goes into our own image (same size as the window),
	 * which is finished (glow, UI) and then copied to the window.
	 *
	 * MSAA (anti aliasing): the scene image stores 4 samples per pixel, so the edges of the geometry get smoothed instead
	 * of showing stair steps. It is averaged ("resolved") into scene_hdr at the end. */
	u32 msaa_samples;               // 4, or 1 if the GPU does not support it
	id<MTLTexture> scene_msaa;      // multisampled, the scene is drawn here
	id<MTLTexture> depth_buffer;    // multisampled too, it has to match the scene image
	id<MTLTexture> scene_hdr;       // 1 sample per pixel: the resolve writes it, bloom and compose read it
	id<MTLTexture> scene_resolved;  // the finished image, 0..1: compose and the UI write it, the copy to the window and
	                                // the screenshot read it
	renderer_bloom_level_t bloom[RENDERER_BLOOM_LEVELS];

	/* The scene upside down, as the wet ground reflects it. HDR, with mipmaps. Only drawn if something is wet. */
	id<MTLTexture> reflection;
	id<MTLTexture> reflection_depth;
	u32 reflection_width;
	u32 reflection_height;
	b32 b_reflection; // there is one this frame

	/* Shadows: MAX_SHADOW_LIGHTS cubes of 6 depth images, one for each light that casts them. */
	id<MTLTexture> shadow_maps;
	light_proxy_t *shadow_lights[MAX_SHADOW_LIGHTS]; // whose is each cube, this frame
	u32 shadow_light_count;
	b32 b_shadow_lights_full; // already in the log

	/* What is painted on the level: an image per shape, one byte per point. */
	id<MTLTexture> addon_masks;
	f32 addon_half_size[ADDON_SHAPES_MAX + 1]; // by handle: what each one covers, 0 = not here yet
	renderer_addon_upload_t addon_uploads[ADDON_SHAPES_MAX];
	u32 addon_upload_count;

	// Bound when a shader would read nothing (a texture that did not load, no shadows this frame): Metal has no "empty slot".
	id<MTLTexture> empty_texture;
	id<MTLTexture> empty_array;
	id<MTLTexture> empty_cube_array;

	/* Screenshot. The finished image is copied into memory the CPU can read, at the end of the frame. */
	id<MTLBuffer> screenshot_buffer; // window size, made again on resize
	b32 screenshot_pending;          // render thread only (set by the mailbox command)
	screenshot_callback_t screenshot_callback;
	void *screenshot_user_data;

	// Size of the drawing area (= window client area). Only the render thread touches it after init.
	u32 backbuffer_width;
	u32 backbuffer_height;

	// What the asset manager has loaded, by its handles (0 = none: an empty mesh, no texture).
	gpu_mesh_t meshes[ASSET_MANAGER_MAX_MESHES];
	gpu_texture_t textures[ASSET_MANAGER_MAX_TEXTURES];

	// UI and debug shapes: rewritten every frame, a copy per frame in flight.
	id<MTLBuffer> ui_vertex_buffers[RENDERER_FRAMES_IN_FLIGHT];
	id<MTLBuffer> game_ui_vertex_buffers[RENDERER_FRAMES_IN_FLIGHT]; // the game's UI (frame_data_t::game_ui_draw)
	id<MTLBuffer> debug_vertex_buffers[RENDERER_FRAMES_IN_FLIGHT];
	b32 b_debug_vertices_written; // this frame
	id<MTLBuffer> overlay_vertex_buffers[RENDERER_FRAMES_IN_FLIGHT]; // the world overlay's (frame_data_t::world_overlay)
	id<MTLTexture> ui_atlas;

	/* ID buffer (picking): a second, hidden image of the scene where every pixel stores the entity id drawn there.
	 * R32Uint and NO MSAA: anti aliasing blends neighbour samples, and the blend of ids 3 and 5 would be 4, another entity.
	 * Own depth buffer (1 sample) so it hides things exactly like the screen does. Only drawn when somebody needs it. */
	id<MTLTexture> id_texture;
	id<MTLTexture> id_depth_buffer;        // read by the outline: what is visible at each pixel
	id<MTLTexture> selection_depth_buffer; // the selected entity drawn ALONE

	/* Reading the picked pixel back, without ever waiting for the GPU: each request copies its pixel into its own small
	 * buffer, read once the GPU has finished that frame. A request never overwrites a slot still waiting. */
	renderer_pick_slot_t pick_slots[RENDERER_PICK_SLOTS];
	u32 pick_next_slot;           // the slot the next request uses = the oldest one
	u32 pick_last_frame;          // frame number of the last published answer
	volatile s64 pick_result;     // (frame_number << 32) | entity_id, 0 = no answer yet. Written by the render thread.

	renderer_gpu_timer_t gpu_timer;
	b32 b_frame_split;            // the telemetry measures this frame (counters, or split in several command buffers)

	// Of the frame being drawn, for the telemetry.
	u32 draw_calls;
	u32 triangles;

	// For the performance overlay (perf_overlay.h).
	f32 frame_wait_ms;            // render thread: what this frame waited (RendererFrameWaitMs)
	volatile u32 gpu_frame_us;    // the GPU's time of the last whole frame, µs + 1 (0 = none). Written by Metal's thread too
};

// buffer model - view - projection
struct constant_buffer_mvp
{
	float mvp[16]; // first: id_vs.metal only reads this one
	float world[16];
	float clip_under_ground; // 1 = what is not over y = 0 is cut (the reflection)
	float padding[3];
};

struct constant_buffer_debug
{
	f32 debugColor[4];
	int useDebugColor;
	f32 emissive;   // scene_proxy_t::emissive
	f32 wetness;    // scene_proxy_t::wetness, 0 if there is no reflection
	u32 addon_count; // in constant_buffer_addons
};

/* What is painted on the mesh being drawn (data/metal/addons.metali). */
struct constant_buffer_addon
{
	f32 row_x[4];
	f32 row_z[4];
	f32 half_size;
	f32 strength;
	u32 effect;
	u32 mask;
};

struct constant_buffer_addons
{
	constant_buffer_addon addons[ADDONS_PER_ACTOR];
};

struct constant_buffer_sprite
{
	float view_projection[16];
	float corners[enum_billboard_corner_num][4]; // xyz + padding, a float4 per corner in the shader
	float light[4]; // rgb, linear: what gets to it for sure
	float shadow_light[MAX_SHADOW_LIGHTS][4];    // rgb of each light with shadows, if nothing is in the way
	float shadow_position[MAX_SHADOW_LIGHTS][4]; // xyz + radius of that light
	float shadow_points[4];                      // feet xyz + height: where it is looked at
	float uv[4];        // the piece of the texture: left, top, right, bottom
	float uv_limits[4]; // the same, half a texel inside: what is read never goes past it
	u32 shadow_count;
	float clip_under_ground; // as in constant_buffer_mvp
	u32 padding[2];
};

struct constant_buffer_light // light_t in triangle_ps.metal (packed_float3: the same bytes as HLSL's)
{
	float position[3];
	float radius;
	float color[3]; // linear, times the intensity
	float padding;
};

struct constant_buffer_lighting
{
	float ambient[3];
	u32 light_count;
	float camera_forward[3];
	u32 shadow_count; // the first ones have a cube of renderer_t::shadow_maps, in the same order
	float one_over_window[2];       // from a pixel to 0..1
	float one_over_view_height;     // from world units to 0..1 of the height of the window
	float reflection_pixels;        // of the reflection, in a world unit
	constant_buffer_light lights[MAX_LIGHTS];
};

struct constant_buffer_bloom
{
	float texel[2];
	s32 mode; // enum_bloom_mode
	float strength;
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
	u32 padding[3];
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

// The sizes the shaders expect (the structs of data/metal/*.metal): a field moved on one side only would read garbage.
static_assert(sizeof(constant_buffer_mvp) == 144, "mvp_buffer_t in common.metali");
static_assert(sizeof(constant_buffer_debug) == 32, "debug_buffer_t in triangle_ps.metal");
static_assert(sizeof(constant_buffer_lighting) == 48 + 32 * MAX_LIGHTS, "light_buffer_t in triangle_ps.metal");
static_assert(sizeof(constant_buffer_addons) == 48 * ADDONS_PER_ACTOR, "addon_buffer_t in addons.metali");
static_assert(sizeof(constant_buffer_sprite) == 464, "sprite_buffer_t in sprite_vs.metal");
static_assert(sizeof(constant_buffer_outline) == 32, "outline_buffer_t in outline_ps.metal");
static_assert(sizeof(constant_buffer_grid) == 160, "grid_buffer_t in grid_ps.metal");

global renderer_t g_renderer;

// What the next mesh draws read (RenderGPUMesh), set before it: the D3D11 renderer keeps them in its constant buffers.
global constant_buffer_debug g_renderer_debug_constants;
global constant_buffer_lighting g_renderer_lighting_constants;
global constant_buffer_addons g_renderer_addon_constants;

/////////////////////
//// Passes and command buffers

internal_f void
RendererSplit(renderer_t *renderer);

/** Ends the pass being drawn (its encoder). The next draw of the same pass would open a new one that keeps what is there. */
internal_f void
RendererEndEncoder(renderer_t *renderer)
{
	if(renderer->encoder)
	{
		[renderer->encoder endEncoding];
		renderer->encoder = nil; // autoreleased: the frame's pool lets it go
	}
}

/** The command buffer being recorded, made if there is none. */
internal_f id<MTLCommandBuffer>
RendererCommandBuffer(renderer_t *renderer)
{
	if(!renderer->command_buffer)
	{
		renderer->command_buffer = [renderer->queue commandBuffer];
	}
	return renderer->command_buffer;
}

/** From here, draws go into these images. Ends the pass before. */
internal_f void
RendererBeginPass(renderer_t *renderer, renderer_pass_t *pass)
{
	RendererEndEncoder(renderer);
	renderer->pass = *pass;
	renderer->pass.b_active = true;
}

/** No pass: the next work is not a draw (a copy, the mipmaps). */
internal_f void
RendererEndPass(renderer_t *renderer)
{
	RendererEndEncoder(renderer);
	renderer->pass = {};
}

/** Counters: the next unit of the frame being measured, the index of its first sample; MTLCounterDontSample if it is not measured
 * (nobody records, or no more room). */
internal_f NSUInteger
RendererGPUNextUnit(renderer_t *renderer, b32 b_blit)
{
	renderer_gpu_timer_t *timer = &renderer->gpu_timer;
	renderer_gpu_frame_t *frame = timer->current;
	if(!timer->b_counters || !frame || (frame->buffer_count >= RENDERER_GPU_TIMER_UNITS))
	{
		return MTLCounterDontSample;
	}
	u32 unit = frame->buffer_count++;
	frame->b_blit[unit] = b_blit ? 1 : 0;
	return (NSUInteger)unit * RENDERER_GPU_SAMPLES_PER_UNIT;
}

/** The encoder of the pass that is set, made when the first draw needs it. Opened again after a split, it keeps what the pass
 * already drew: the clears happen once. */
internal_f id<MTLRenderCommandEncoder>
RendererEncoder(renderer_t *renderer)
{
	if(renderer->encoder)
	{
		return renderer->encoder;
	}
	renderer_pass_t *pass = &renderer->pass;
	MTLRenderPassDescriptor *descriptor = [MTLRenderPassDescriptor renderPassDescriptor];
	if(pass->color)
	{
		MTLRenderPassColorAttachmentDescriptor *color = descriptor.colorAttachments[0];
		color.texture = pass->color;
		color.loadAction = pass->b_clear_color ? MTLLoadActionClear : MTLLoadActionLoad;
		color.clearColor = MTLClearColorMake(pass->clear_color[0], pass->clear_color[1], pass->clear_color[2],
		                                     pass->clear_color[3]);
		color.storeAction = MTLStoreActionStore;
		if(pass->resolve)
		{
			color.resolveTexture = pass->resolve;
			color.storeAction = MTLStoreActionStoreAndMultisampleResolve;
		}
	}
	if(pass->depth)
	{
		MTLRenderPassDepthAttachmentDescriptor *depth = descriptor.depthAttachment;
		depth.texture = pass->depth;
		depth.slice = pass->depth_slice;
		depth.loadAction = pass->b_clear_depth ? MTLLoadActionClear : MTLLoadActionLoad;
		depth.clearDepth = 1.0;
		depth.storeAction = MTLStoreActionStore;
	}
	NSUInteger sample = RendererGPUNextUnit(renderer, false);
	if(sample != MTLCounterDontSample)
	{
		MTLRenderPassSampleBufferAttachmentDescriptor *samples = descriptor.sampleBufferAttachments[0];
		samples.sampleBuffer = renderer->gpu_timer.current->samples;
		samples.startOfVertexSampleIndex = sample;
		samples.endOfVertexSampleIndex = sample + 1;
		samples.startOfFragmentSampleIndex = sample + 2;
		samples.endOfFragmentSampleIndex = sample + 3;
	}
	renderer->encoder = [RendererCommandBuffer(renderer) renderCommandEncoderWithDescriptor:descriptor];
	pass->b_clear_color = false;
	pass->b_clear_depth = false;
	return renderer->encoder;
}

/** A blit encoder (copies, mipmaps): the pass is over. The caller ends it. */
internal_f id<MTLBlitCommandEncoder>
RendererBlitEncoder(renderer_t *renderer)
{
	RendererEndPass(renderer);
	NSUInteger sample = RendererGPUNextUnit(renderer, true);
	if(sample == MTLCounterDontSample)
	{
		return [RendererCommandBuffer(renderer) blitCommandEncoder];
	}
	MTLBlitPassDescriptor *descriptor = [MTLBlitPassDescriptor blitPassDescriptor];
	MTLBlitPassSampleBufferAttachmentDescriptor *samples = descriptor.sampleBufferAttachments[0];
	samples.sampleBuffer = renderer->gpu_timer.current->samples;
	samples.startOfEncoderSampleIndex = sample;
	samples.endOfEncoderSampleIndex = sample + 1;
	return [RendererCommandBuffer(renderer) blitCommandEncoderWithDescriptor:descriptor];
}

internal_f void
RendererCountDraw(renderer_t *renderer, u32 triangles)
{
	++renderer->draw_calls;
	renderer->triangles += triangles;
}

/////////////////////
//// Shaders

/** The text of a shader with its includes put in place ('#include "x.metali"' lines). Metal's compiler at run time does not
 * look for files: the same as D3D_COMPILE_STANDARD_FILE_INCLUDE, done here. Returns the length written, 0 on failure. */
internal_f u32
RendererShaderExpand(arena_t *scratch, char *file, char *out, u32 capacity, u32 depth)
{
	if(depth > 4)
	{
		LOG(LogRenderer, Error, "Shader %s: includes inside includes too deep", file);
		return 0;
	}
	char path[PLATFORM_MAX_PATH];
	PathsJoin(path, sizeof(path), ShadersDir(), file);
	buffer_t source = {};
	if(!PlatformReadFile(scratch, path, &source))
	{
		LOG(LogRenderer, Error, "Shader %s could not be read", path);
		return 0;
	}

	u32 length = 0;
	char *text = (char*)source.data;
	u64 at = 0;
	while(at < source.size)
	{
		u64 line_end = at;
		while((line_end < source.size) && (text[line_end] != '\n'))
		{
			++line_end;
		}
		// '#include "name"': the name between the quotes.
		char *line = text + at;
		u32 line_length = (u32)(line_end - at);
		u32 first = 0;
		while((first < line_length) && ((line[first] == ' ') || (line[first] == '\t')))
		{
			++first;
		}
		b32 b_include = (line_length - first > 10) && bytes_compare(line + first, (char*)"#include \"", 10);
		if(b_include)
		{
			char name[PLATFORM_MAX_PATH];
			u32 name_length = 0;
			for(u32 idx = first + 10;
				(idx < line_length) && (line[idx] != '"') && (name_length + 1 < sizeof(name));
				++idx)
			{
				name[name_length++] = line[idx];
			}
			name[name_length] = 0;
			u32 written = RendererShaderExpand(scratch, name, out + length, capacity - length, depth + 1);
			if(written == 0)
			{
				return 0;
			}
			length += written;
		}
		else
		{
			if(length + line_length + 1 > capacity)
			{
				LOG(LogRenderer, Error, "Shader %s: more than %u bytes with its includes", file, capacity);
				return 0;
			}
			bytes_copy(out + length, line, line_length);
			length += line_length;
		}
		if(length + 1 > capacity)
		{
			return 0;
		}
		out[length++] = '\n';
		at = line_end + 1;
	}
	return length;
}

/** Compiles data/metal/<name>.metal, logging the compiler's errors: its function goes to renderer->functions. */
internal_f b32
RendererCompileShader(renderer_t *renderer, u32 shader)
{
	char *name = k_renderer_shaders[shader].name;
	SCRATCH_ARENA(renderer->memory);
	if(temp_arena->used + RENDERER_SHADER_SOURCE_MAX + 1 > temp_arena->size)
	{
		return false;
	}
	char *source = (char*)push_size(temp_arena, RENDERER_SHADER_SOURCE_MAX + 1);
	char file[PLATFORM_MAX_PATH];
	text_format(file, sizeof(file), "%s.metal", name);
	u32 length = RendererShaderExpand(temp_arena, file, source, RENDERER_SHADER_SOURCE_MAX, 0);
	if(length == 0)
	{
		return false;
	}

	@autoreleasepool
	{
		NSString *text = [[NSString alloc] initWithBytes:source length:length encoding:NSUTF8StringEncoding];
		NSError *error = nil;
		id<MTLLibrary> library = [renderer->device newLibraryWithSource:text options:nil error:&error];
		[text release];
		if(error)
		{
			// With text but compiled: only warnings.
			u32 verbosity = library ? LogVerbosity_Warning : LogVerbosity_Error;
			LogWrite(LogRenderer, verbosity, "Shader %s: %s", file, [[error localizedDescription] UTF8String]);
		}
		if(!library)
		{
			LOG(LogRenderer, Error, "Shader %s failed to compile", file);
			return false;
		}
		NSString *function_name = [NSString stringWithUTF8String:name];
		id<MTLFunction> function = [library newFunctionWithName:function_name];
		if(!function)
		{
			LOG(LogRenderer, Error, "Shader %s has no function called %s", file, name);
			[library release];
			return false;
		}
		renderer->libraries[shader] = library;
		renderer->functions[shader] = function;
	}
	return true;
}

internal_f MTLPixelFormat
RendererColorFormat(u32 color)
{
	switch(color)
	{
		case RendererColor_HDR:      return RENDERER_HDR_FORMAT;
		case RendererColor_Ids:      return MTLPixelFormatR32Uint;
		case RendererColor_Scene:    return RENDERER_SCENE_FORMAT;
		case RendererColor_Drawable: return RENDERER_DRAWABLE_FORMAT;
		default:                     return MTLPixelFormatInvalid;
	}
}

/** How each vertex layout is read: the twin of the D3D11 input layouts. */
internal_f MTLVertexDescriptor*
RendererVertexDescriptor(u32 layout)
{
	if(layout == RendererVertexLayout_None)
	{
		return nil;
	}
	MTLVertexDescriptor *descriptor = [MTLVertexDescriptor vertexDescriptor];
	if(layout == RendererVertexLayout_Mesh)
	{
		descriptor.attributes[0].format = MTLVertexFormatFloat3;
		descriptor.attributes[0].offset = OFFSET_OF(gpu_vertex_t, x);
		descriptor.attributes[1].format = MTLVertexFormatFloat4;
		descriptor.attributes[1].offset = OFFSET_OF(gpu_vertex_t, r);
		descriptor.attributes[2].format = MTLVertexFormatFloat2;
		descriptor.attributes[2].offset = OFFSET_OF(gpu_vertex_t, u);
		descriptor.layouts[0].stride = sizeof(gpu_vertex_t);
	}
	else if(layout == RendererVertexLayout_Debug)
	{
		// Position, colour as 4 bytes (0..255 -> 0..1), pick id.
		descriptor.attributes[0].format = MTLVertexFormatFloat3;
		descriptor.attributes[0].offset = OFFSET_OF(debug_vertex_t, x);
		descriptor.attributes[1].format = MTLVertexFormatUChar4Normalized;
		descriptor.attributes[1].offset = OFFSET_OF(debug_vertex_t, color);
		descriptor.attributes[2].format = MTLVertexFormatUInt;
		descriptor.attributes[2].offset = OFFSET_OF(debug_vertex_t, pick_id);
		descriptor.layouts[0].stride = sizeof(debug_vertex_t);
	}
	else if(layout == RendererVertexLayout_UI)
	{
		// Position in pixels, atlas uv, colour as 4 bytes.
		descriptor.attributes[0].format = MTLVertexFormatFloat2;
		descriptor.attributes[0].offset = OFFSET_OF(ui_vertex_t, x);
		descriptor.attributes[1].format = MTLVertexFormatFloat2;
		descriptor.attributes[1].offset = OFFSET_OF(ui_vertex_t, u);
		descriptor.attributes[2].format = MTLVertexFormatUChar4Normalized;
		descriptor.attributes[2].offset = OFFSET_OF(ui_vertex_t, color);
		descriptor.layouts[0].stride = sizeof(ui_vertex_t);
	}
	for(u32 idx = 0;
		idx < 3;
		++idx)
	{
		descriptor.attributes[idx].bufferIndex = 0;
	}
	return descriptor;
}

/** Every pipeline of k_renderer_pipelines. One whose shaders did not compile stays 0: what it draws is not drawn. */
internal_f void
RendererCreatePipelines(renderer_t *renderer)
{
	for(u32 idx = 0;
		idx < ArrayCount(k_renderer_pipelines);
		++idx)
	{
		renderer_pipeline_desc_t *desc = (renderer_pipeline_desc_t*)&k_renderer_pipelines[idx]; // k_ tables: the cast lives here
		id<MTLFunction> vertex = renderer->functions[desc->vertex_shader];
		id<MTLFunction> pixel = renderer->functions[desc->pixel_shader];
		if(!vertex || ((desc->pixel_shader != RendererShader_None) && !pixel))
		{
			continue;
		}

		@autoreleasepool
		{
			MTLRenderPipelineDescriptor *pipeline = [[MTLRenderPipelineDescriptor alloc] init];
			pipeline.vertexFunction = vertex;
			pipeline.fragmentFunction = pixel;
			pipeline.vertexDescriptor = RendererVertexDescriptor(desc->vertex_layout);
			pipeline.rasterSampleCount = desc->b_msaa ? renderer->msaa_samples : 1;
			MTLRenderPipelineColorAttachmentDescriptor *color = pipeline.colorAttachments[0];
			color.pixelFormat = RendererColorFormat(desc->color);
			if(desc->blend == RendererBlend_Alpha)
			{
				color.blendingEnabled = YES;
				color.sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
				color.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
				color.rgbBlendOperation = MTLBlendOperationAdd;
				color.sourceAlphaBlendFactor = MTLBlendFactorOne;
				color.destinationAlphaBlendFactor = MTLBlendFactorZero;
				color.alphaBlendOperation = MTLBlendOperationAdd;
			}
			else if(desc->blend == RendererBlend_Add)
			{
				color.blendingEnabled = YES;
				color.sourceRGBBlendFactor = MTLBlendFactorOne;
				color.destinationRGBBlendFactor = MTLBlendFactorOne;
				color.rgbBlendOperation = MTLBlendOperationAdd;
				color.sourceAlphaBlendFactor = MTLBlendFactorOne;
				color.destinationAlphaBlendFactor = MTLBlendFactorZero;
				color.alphaBlendOperation = MTLBlendOperationAdd;
			}
			if(desc->depth == RendererDepth_Depth)
			{
				pipeline.depthAttachmentPixelFormat = RENDERER_DEPTH_FORMAT;
			}
			else if(desc->depth == RendererDepth_Shadow)
			{
				pipeline.depthAttachmentPixelFormat = RENDERER_SHADOW_FORMAT;
			}

			NSError *error = nil;
			renderer->pipelines[desc->pipeline] = [renderer->device newRenderPipelineStateWithDescriptor:pipeline error:&error];
			if(!renderer->pipelines[desc->pipeline])
			{
				LOG(LogRenderer, Error, "Pipeline %u could not be made: %s", desc->pipeline,
				    error ? [[error localizedDescription] UTF8String] : "");
			}
			[pipeline release];
		}
	}
}

internal_f void
RendererCreateDepthStates(renderer_t *renderer)
{
	MTLDepthStencilDescriptor *descriptor = [[MTLDepthStencilDescriptor alloc] init];
	descriptor.depthCompareFunction = MTLCompareFunctionLess;
	descriptor.depthWriteEnabled = YES;
	renderer->depth_states[RendererDepthState_Default] = [renderer->device newDepthStencilStateWithDescriptor:descriptor];
	descriptor.depthCompareFunction = MTLCompareFunctionLessEqual;
	descriptor.depthWriteEnabled = NO;
	renderer->depth_states[RendererDepthState_WireframeOverlay] = [renderer->device newDepthStencilStateWithDescriptor:descriptor];
	descriptor.depthCompareFunction = MTLCompareFunctionAlways;
	descriptor.depthWriteEnabled = NO;
	renderer->depth_states[RendererDepthState_None] = [renderer->device newDepthStencilStateWithDescriptor:descriptor];
	[descriptor release];
}

/////////////////////
//// Images

internal_f void
RendererRelease(id *object)
{
	if(*object)
	{
		[*object release];
		*object = nil;
	}
}

internal_f id<MTLTexture>
RendererMakeTexture(renderer_t *renderer, MTLTextureType type, MTLPixelFormat format, u32 width, u32 height, u32 samples,
                    u32 mip_levels, u32 array_length, MTLTextureUsage usage)
{
	MTLTextureDescriptor *descriptor = [[MTLTextureDescriptor alloc] init];
	descriptor.textureType = type;
	descriptor.pixelFormat = format;
	descriptor.width = width;
	descriptor.height = height;
	descriptor.sampleCount = samples;
	descriptor.mipmapLevelCount = mip_levels;
	descriptor.arrayLength = array_length;
	descriptor.usage = usage;
	descriptor.storageMode = MTLStorageModePrivate; // only the GPU: the fastest memory for it
	id<MTLTexture> result = [renderer->device newTextureWithDescriptor:descriptor];
	[descriptor release];
	return result;
}

/** Levels down to 1x1 (all the mipmaps). */
internal_f u32
RendererMipLevels(u32 width, u32 height)
{
	u32 biggest = (width > height) ? width : height;
	u32 levels = 1;
	while(biggest > 1)
	{
		biggest /= 2;
		++levels;
	}
	return levels;
}

/** Releases everything that has the size of the window (before a resize). */
internal_f void
RendererReleaseSizeDependentResources(renderer_t *renderer)
{
	RendererRelease((id*)&renderer->scene_msaa);
	RendererRelease((id*)&renderer->depth_buffer);
	RendererRelease((id*)&renderer->scene_hdr);
	RendererRelease((id*)&renderer->reflection);
	RendererRelease((id*)&renderer->reflection_depth);
	for(u32 idx = 0;
		idx < RENDERER_BLOOM_LEVELS;
		++idx)
	{
		RendererRelease((id*)&renderer->bloom[idx].texture);
	}
	RendererRelease((id*)&renderer->scene_resolved);
	RendererRelease((id*)&renderer->screenshot_buffer);
	RendererRelease((id*)&renderer->id_texture);
	RendererRelease((id*)&renderer->id_depth_buffer);
	RendererRelease((id*)&renderer->selection_depth_buffer);
}

/** Creates everything that has the size of the window: scene image (MSAA + resolved), depth buffers, the glow, the
 * reflection, the ID image and the screenshot buffer. */
internal_f bool
RendererCreateSizeDependentResources(renderer_t *renderer, u32 width, u32 height)
{
	MTLTextureUsage target = MTLTextureUsageRenderTarget;
	MTLTextureUsage target_read = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
	MTLTextureType msaa_type = (renderer->msaa_samples > 1) ? MTLTextureType2DMultisample : MTLTextureType2D;

	// 1. Multisampled scene image + its depth buffer (both need the same sample count).
	renderer->scene_msaa = RendererMakeTexture(renderer, msaa_type, RENDERER_HDR_FORMAT, width, height, renderer->msaa_samples,
	                                           1, 1, target);
	renderer->depth_buffer = RendererMakeTexture(renderer, msaa_type, RENDERER_DEPTH_FORMAT, width, height,
	                                             renderer->msaa_samples, 1, 1, target);

	// 2. The scene resolved (1 sample per pixel), still HDR, and the images of its glow: each half the one before.
	renderer->scene_hdr = RendererMakeTexture(renderer, MTLTextureType2D, RENDERER_HDR_FORMAT, width, height, 1, 1, 1,
	                                          target_read);
	u32 level_width = width;
	u32 level_height = height;
	b32 b_ok = renderer->scene_msaa && renderer->depth_buffer && renderer->scene_hdr;
	for(u32 idx = 0;
		idx < RENDERER_BLOOM_LEVELS;
		++idx)
	{
		level_width = (level_width > 1) ? (level_width / 2) : 1;
		level_height = (level_height > 1) ? (level_height / 2) : 1;
		renderer_bloom_level_t *level = &renderer->bloom[idx];
		level->width = level_width;
		level->height = level_height;
		level->texture = RendererMakeTexture(renderer, MTLTextureType2D, RENDERER_HDR_FORMAT, level_width, level_height, 1, 1,
		                                     1, target_read);
		b_ok = b_ok && level->texture;
	}

	//    What the wet ground reflects, with all its mipmaps, and its depth.
	renderer->reflection_width = (width > RENDERER_REFLECTION_DIVISOR) ? (width / RENDERER_REFLECTION_DIVISOR) : 1;
	renderer->reflection_height = (height > RENDERER_REFLECTION_DIVISOR) ? (height / RENDERER_REFLECTION_DIVISOR) : 1;
	renderer->reflection = RendererMakeTexture(renderer, MTLTextureType2D, RENDERER_HDR_FORMAT, renderer->reflection_width,
	                                           renderer->reflection_height, 1,
	                                           RendererMipLevels(renderer->reflection_width, renderer->reflection_height), 1,
	                                           target_read);
	renderer->reflection_depth = RendererMakeTexture(renderer, MTLTextureType2D, RENDERER_DEPTH_FORMAT,
	                                                 renderer->reflection_width, renderer->reflection_height, 1, 1, 1, target);

	// 3. The finished image: read by shaders (the copy to the window), copied for the screenshot, drawn into (compose, UI).
	renderer->scene_resolved = RendererMakeTexture(renderer, MTLTextureType2D, RENDERER_SCENE_FORMAT, width, height, 1, 1, 1,
	                                               target_read);

	// 4. Screenshot: what the CPU reads, 4 bytes per pixel with no padding between rows.
	renderer->screenshot_buffer = [renderer->device newBufferWithLength:(NSUInteger)width * height * 4
	                                                            options:MTLResourceStorageModeShared];

	// 5. ID buffer for picking + its depth buffer, and the selection's depth: one sample per pixel. Both depth buffers are
	//    read by the outline as they are (Metal needs no typeless trick).
	renderer->id_texture = RendererMakeTexture(renderer, MTLTextureType2D, MTLPixelFormatR32Uint, width, height, 1, 1, 1,
	                                           target_read);
	renderer->id_depth_buffer = RendererMakeTexture(renderer, MTLTextureType2D, RENDERER_DEPTH_FORMAT, width, height, 1, 1, 1,
	                                                target_read);
	renderer->selection_depth_buffer = RendererMakeTexture(renderer, MTLTextureType2D, RENDERER_DEPTH_FORMAT, width, height,
	                                                       1, 1, 1, target_read);

	b_ok = b_ok && renderer->reflection && renderer->reflection_depth && renderer->scene_resolved &&
		renderer->screenshot_buffer && renderer->id_texture && renderer->id_depth_buffer && renderer->selection_depth_buffer;
	if(!b_ok)
	{
		return false;
	}

	renderer->layer.drawableSize = CGSizeMake((CGFloat)width, (CGFloat)height);
	renderer->backbuffer_width = width;
	renderer->backbuffer_height = height;
	return true;
}

/** Picks the MSAA sample count once at init: 4 if the GPU supports it, otherwise no MSAA. */
internal_f u32
RendererChooseMSAASamples(id<MTLDevice> device)
{
	if([device supportsTextureSampleCount:RENDERER_MSAA_SAMPLES])
	{
		return RENDERER_MSAA_SAMPLES;
	}
	LOG(LogRenderer, Warning, "MSAA x%u not supported, rendering without anti aliasing", RENDERER_MSAA_SAMPLES);
	return 1;
}

/** The images shaders read when there is nothing (Metal has no empty slot): black, and empty shadows and masks. */
internal_f void
RendererCreateEmptyTextures(renderer_t *renderer)
{
	renderer->empty_texture = RendererMakeTexture(renderer, MTLTextureType2D, MTLPixelFormatRGBA8Unorm, 1, 1, 1, 1, 1,
	                                              MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget);
	renderer->empty_array = RendererMakeTexture(renderer, MTLTextureType2DArray, MTLPixelFormatR8Unorm, 1, 1, 1, 1, 1,
	                                            MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget);
	renderer->empty_cube_array = RendererMakeTexture(renderer, MTLTextureTypeCubeArray, RENDERER_SHADOW_FORMAT, 1, 1, 1, 1, 1,
	                                                 MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget);

	// Black and transparent (what D3D11 reads from an empty slot), cleared once by the GPU.
	@autoreleasepool
	{
		id<MTLCommandBuffer> clear = [renderer->queue commandBuffer];
		MTLRenderPassDescriptor *descriptor = [MTLRenderPassDescriptor renderPassDescriptor];
		descriptor.colorAttachments[0].texture = renderer->empty_texture;
		descriptor.colorAttachments[0].loadAction = MTLLoadActionClear;
		descriptor.colorAttachments[0].clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 0.0);
		descriptor.colorAttachments[0].storeAction = MTLStoreActionStore;
		[[clear renderCommandEncoderWithDescriptor:descriptor] endEncoding];
		descriptor = [MTLRenderPassDescriptor renderPassDescriptor];
		descriptor.colorAttachments[0].texture = renderer->empty_array;
		descriptor.colorAttachments[0].loadAction = MTLLoadActionClear;
		descriptor.colorAttachments[0].clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 0.0);
		descriptor.colorAttachments[0].storeAction = MTLStoreActionStore;
		[[clear renderCommandEncoderWithDescriptor:descriptor] endEncoding];
		for(u32 face = 0;
			face < LIGHT_SHADOW_FACES;
			++face)
		{
			descriptor = [MTLRenderPassDescriptor renderPassDescriptor];
			descriptor.depthAttachment.texture = renderer->empty_cube_array;
			descriptor.depthAttachment.slice = face;
			descriptor.depthAttachment.loadAction = MTLLoadActionClear;
			descriptor.depthAttachment.clearDepth = 1.0;
			descriptor.depthAttachment.storeAction = MTLStoreActionStore;
			[[clear renderCommandEncoderWithDescriptor:descriptor] endEncoding];
		}
		[clear commit];
	}
}

/** The images of the shadows. On failure no light casts them. */
internal_f void
RendererCreateShadowResources(renderer_t *renderer)
{
	renderer->shadow_maps = RendererMakeTexture(renderer, MTLTextureTypeCubeArray, RENDERER_SHADOW_FORMAT, RENDERER_SHADOW_SIZE,
	                                            RENDERER_SHADOW_SIZE, 1, 1, MAX_SHADOW_LIGHTS,
	                                            MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
	if(!renderer->shadow_maps)
	{
		LOG(LogRenderer, Error, "The images of the shadows could not be created: no light casts them");
	}
}

/** The images of what is painted on the level. On failure it is not drawn. */
internal_f void
RendererCreateAddonResources(renderer_t *renderer)
{
	// One mip level: seen from this camera a texel is never smaller than a pixel by much.
	renderer->addon_masks = RendererMakeTexture(renderer, MTLTextureType2DArray, MTLPixelFormatR8Unorm, ADDON_MASK_SIZE,
	                                            ADDON_MASK_SIZE, 1, 1, ADDON_SHAPES_MAX, MTLTextureUsageShaderRead);
	if(!renderer->addon_masks)
	{
		LOG(LogRenderer, Error, "The images of the addons could not be created: what is painted is not drawn");
	}
}

/** The buffers rewritten every frame (UI, debug shapes), one per frame in flight, and the pick slots. */
internal_f void
RendererCreateFrameBuffers(renderer_t *renderer)
{
	for(u32 idx = 0;
		idx < RENDERER_FRAMES_IN_FLIGHT;
		++idx)
	{
		renderer->ui_vertex_buffers[idx] = [renderer->device newBufferWithLength:sizeof(ui_vertex_t) * UI_DRAW_MAX_VERTICES
		                                                                 options:MTLResourceStorageModeShared];
		renderer->game_ui_vertex_buffers[idx] = [renderer->device newBufferWithLength:sizeof(ui_vertex_t) * UI_DRAW_MAX_VERTICES
		                                                                      options:MTLResourceStorageModeShared];
		renderer->debug_vertex_buffers[idx] = [renderer->device newBufferWithLength:sizeof(debug_vertex_t) * DEBUG_DRAW_MAX_VERTICES
		                                                                    options:MTLResourceStorageModeShared];
		renderer->overlay_vertex_buffers[idx] = [renderer->device newBufferWithLength:sizeof(debug_vertex_t) * DEBUG_DRAW_MAX_VERTICES
		                                                                      options:MTLResourceStorageModeShared];
	}
	for(u32 idx = 0;
		idx < RENDERER_PICK_SLOTS;
		++idx)
	{
		renderer_pick_slot_t *slot = &renderer->pick_slots[idx];
		*slot = {};
		slot->buffer = [renderer->device newBufferWithLength:sizeof(u32) options:MTLResourceStorageModeShared];
	}
	renderer->pick_next_slot = 0;
	renderer->pick_last_frame = 0;
	renderer->pick_result = 0;
}

#define SPRITE_DEPTH_BIAS 0.05f // world units towards the camera, so the feet win against the floor

/////////////////////
//// GPU times

/* Where a TRACE_GPU begins or ends: the next work is another unit. Counters: the encoder ends (the pass goes on in a new one, its
 * own unit); split: the command buffer goes. */
internal_f void
RendererGPUBoundary(renderer_t *renderer)
{
	if(renderer->gpu_timer.b_counters)
	{
		RendererEndEncoder(renderer);
		return;
	}
	RendererSplit(renderer);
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
	// Room for its units and for the ends of the ones that are open, the frame's too.
	renderer_gpu_scope_times_t *scope = &timer->open[depth];
	*scope = {};
	if((frame->buffer_count + 2 + depth + 1 <= RENDERER_GPU_TIMER_UNITS) && (frame->scope_count < RENDERER_GPU_TIMER_SCOPES))
	{
		RendererGPUBoundary(&g_renderer);
		scope->name = name;
		scope->text = text;
		scope->depth = depth + 1; // inside the frame
		scope->begin = frame->buffer_count; // the next one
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
	RendererGPUBoundary(&g_renderer);
	renderer_gpu_scope_times_t *scope = &frame->scopes[frame->scope_count++];
	*scope = timer->open[depth];
	scope->end = frame->buffer_count - 1; // the one that just went
}

/** Sends the command buffer being recorded and goes on in a new one (the pass too). While recording, the GPU says when each
 * one began and ended: those are the TRACE_GPU times. */
internal_f void
RendererSplit(renderer_t *renderer)
{
	renderer_gpu_frame_t *frame = renderer->gpu_timer.current;
	if(!frame || (frame->buffer_count >= RENDERER_GPU_TIMER_UNITS))
	{
		return;
	}
	RendererEndEncoder(renderer);
	id<MTLCommandBuffer> command_buffer = RendererCommandBuffer(renderer);
	u32 index = frame->buffer_count++;
	[command_buffer addCompletedHandler:^(id<MTLCommandBuffer> done)
	{
		frame->begins[index] = done.GPUStartTime;
		frame->ends[index] = done.GPUEndTime;
		PlatformAtomicIncrement(&frame->completed);
	}];
	[command_buffer commit];
	renderer->command_buffer = nil;
}

internal_f void
RendererGPUFrameBegin(renderer_t *renderer, u32 frame_number)
{
	renderer_gpu_timer_t *timer = &renderer->gpu_timer;
	timer->current = 0;
	timer->open_count = 0;
	renderer->b_frame_split = false;
	u32 session = g_trace.recording;
	renderer_gpu_frame_t *frame = &timer->frames[timer->next];
	if((session == 0) || frame->b_pending)
	{
		return;
	}
	renderer->b_frame_split = true;
	frame->buffer_count = 0;
	frame->completed = 0;
	frame->scope_count = 0;
	frame->frame_number = frame_number;
	frame->session = session;
	frame->cpu_begin = PlatformCPUTimer();
	if(timer->b_counters)
	{
		// Where the GPU's clock is now (nothing of this frame can be before it), and its speed again: the longer from the start,
		// the more exact.
		MTLTimestamp cpu = 0;
		MTLTimestamp gpu = 0;
		[renderer->device sampleTimestamps:&cpu gpuTimestamp:&gpu];
		frame->gpu_floor = gpu;
		f64 elapsed_ms = PlatformNow() - timer->anchor_ms;
		if((gpu > timer->anchor_gpu) && (elapsed_ms > RENDERER_GPU_CALIBRATION_MS))
		{
			timer->ns_per_tick = (elapsed_ms * 1000000.0) / (f64)(gpu - timer->anchor_gpu);
		}
	}
	timer->current = frame;
	timer->next = (timer->next + 1) % RENDERER_GPU_TIMER_FRAMES;
}

/* Counters, on Metal's thread once the frame's command buffer is done: the times of each unit from its samples, in seconds. A sample
 * that was not taken (an error, 0, or one of another frame: before its floor) does not count; a unit with none says 0. */
internal_f void
RendererGPUResolve(renderer_gpu_frame_t *frame, u32 units, f64 ns_per_tick)
{
	@autoreleasepool
	{
		NSData *data = [frame->samples resolveCounterRange:NSMakeRange(0, (NSUInteger)units * RENDERER_GPU_SAMPLES_PER_UNIT)];
		u32 count = data ? (u32)(data.length / sizeof(MTLCounterResultTimestamp)) : 0;
		MTLCounterResultTimestamp *stamps = data ? (MTLCounterResultTimestamp*)data.bytes : 0;
		f64 seconds_per_tick = ns_per_tick * 1e-9;
		for(u32 unit = 0;
			unit < units;
			++unit)
		{
			u64 begin = 0;
			u64 end = 0;
			u32 samples = frame->b_blit[unit] ? 2 : RENDERER_GPU_SAMPLES_PER_UNIT;
			for(u32 idx = 0;
				idx < samples;
				++idx)
			{
				u32 at = unit * RENDERER_GPU_SAMPLES_PER_UNIT + idx;
				u64 stamp = (at < count) ? stamps[at].timestamp : 0;
				if((stamp == MTLCounterErrorValue) || (stamp == 0) || (stamp < frame->gpu_floor))
				{
					continue;
				}
				b32 b_start = ((idx % 2) == 0); // start, end, start, end
				if(b_start && ((begin == 0) || (stamp < begin)))
				{
					begin = stamp;
				}
				if(!b_start && (stamp > end))
				{
					end = stamp;
				}
			}
			b32 b_valid = (begin != 0) && (end >= begin);
			frame->begins[unit] = b_valid ? ((f64)begin * seconds_per_tick) : 0.0;
			frame->ends[unit] = b_valid ? ((f64)end * seconds_per_tick) : 0.0;
		}
	}
}

/** After the copy to the window, before the frame's command buffer goes. Split: its last command buffer goes now (what is after,
 * presenting, waits for the screen). Counters: it is all in the frame's one command buffer; when it is done its samples are read. */
internal_f void
RendererGPUFrameEnd(renderer_t *renderer)
{
	renderer_gpu_timer_t *timer = &renderer->gpu_timer;
	renderer_gpu_frame_t *frame = timer->current;
	if(!frame)
	{
		return;
	}
	if(timer->b_counters)
	{
		RendererEndEncoder(renderer);
		u32 units = frame->buffer_count;
		f64 ns_per_tick = timer->ns_per_tick;
		frame->needed = 1;
		[RendererCommandBuffer(renderer) addCompletedHandler:^(id<MTLCommandBuffer> done)
		{
			RendererGPUResolve(frame, units, ns_per_tick);
			PlatformAtomicIncrement(&frame->completed);
		}];
	}
	else
	{
		RendererSplit(renderer); // the last one of the frame that is measured
		frame->needed = frame->buffer_count;
	}
	frame->b_pending = true;
	timer->current = 0;
}

/** At the start: whether the GPU writes the times of its passes (counters), a sample buffer for each frame that is measured, and the
 * speed of its clock. Without them, the split. */
internal_f void
RendererGPUTimerInit(renderer_t *renderer)
{
	renderer_gpu_timer_t *timer = &renderer->gpu_timer;
	*timer = {};
	if(![renderer->device supportsCounterSampling:MTLCounterSamplingPointAtStageBoundary])
	{
		LOG(LogRenderer, Log, "GPU times: this GPU does not time its passes, every TRACE_GPU splits the command buffer while recording");
		return;
	}
	id<MTLCounterSet> timestamps = nil;
	for(id<MTLCounterSet> set in renderer->device.counterSets)
	{
		if([set.name isEqualToString:MTLCommonCounterSetTimestamp])
		{
			timestamps = set;
		}
	}
	if(!timestamps)
	{
		LOG(LogRenderer, Warning, "GPU times: no timestamp counters, every TRACE_GPU splits the command buffer while recording");
		return;
	}
	MTLCounterSampleBufferDescriptor *descriptor = [[MTLCounterSampleBufferDescriptor alloc] init];
	descriptor.counterSet = timestamps;
	descriptor.storageMode = MTLStorageModeShared;
	descriptor.sampleCount = RENDERER_GPU_TIMER_UNITS * RENDERER_GPU_SAMPLES_PER_UNIT;
	for(u32 idx = 0;
		idx < RENDERER_GPU_TIMER_FRAMES;
		++idx)
	{
		NSError *error = nil;
		timer->frames[idx].samples = [renderer->device newCounterSampleBufferWithDescriptor:descriptor error:&error];
		if(!timer->frames[idx].samples)
		{
			LOG(LogRenderer, Warning, "GPU times: no sample buffer (%s), every TRACE_GPU splits the command buffer while recording",
			    error ? error.localizedDescription.UTF8String : "no reason");
			*timer = {};
			return;
		}
	}
	// The speed of the GPU's clock against the CPU's: a first measure now, better every frame that is measured (the longer, the
	// more exact). Not assumed: the unit is the GPU's.
	MTLTimestamp cpu = 0;
	MTLTimestamp gpu = 0;
	[renderer->device sampleTimestamps:&cpu gpuTimestamp:&gpu];
	timer->anchor_gpu = gpu;
	timer->anchor_ms = PlatformNow();
	PlatformSleep(RENDERER_GPU_CALIBRATION_MS);
	[renderer->device sampleTimestamps:&cpu gpuTimestamp:&gpu];
	f64 elapsed_ms = PlatformNow() - timer->anchor_ms;
	timer->ns_per_tick = (gpu > timer->anchor_gpu) ? ((elapsed_ms * 1000000.0) / (f64)(gpu - timer->anchor_gpu)) : 1.0;
	timer->b_counters = true;
	LOG(LogRenderer, Log, "GPU times: the GPU times its passes (%.3f ns per tick)", timer->ns_per_tick);
}

/** A frame the GPU has measured goes to the trace, in the clock of the CPU. How long things took is what the GPU says; the
 * frame is put where the CPU began to send it, or after the one before it if the GPU was still at that (as on D3D11). */
internal_f void
RendererGPUFrameToTrace(renderer_gpu_timer_t *timer, renderer_gpu_frame_t *frame)
{
	f64 ticks_per_second = TraceCPUFrequencySoFar();
	if(timer->last_session != frame->session)
	{
		timer->last_session = frame->session;
		timer->last_end = 0;
	}
	u64 begin = (frame->cpu_begin > timer->last_end) ? frame->cpu_begin : timer->last_end;

	// One after the other, as the scopes are: Apple's GPUs start a unit while the one before still ends (its vertices with the
	// other's pixels), and the overlap would be counted twice (a scope longer than the one it is in). A unit with nothing in it
	// may say 0: it takes the end of the one before.
	f64 previous_end = 0.0;
	for(u32 idx = 0;
		idx < frame->buffer_count;
		++idx)
	{
		if(frame->begins[idx] <= 0.0)
		{
			frame->begins[idx] = previous_end;
			frame->ends[idx] = previous_end;
		}
		if((idx > 0) && (frame->begins[idx] < previous_end))
		{
			frame->begins[idx] = previous_end;
		}
		if(frame->ends[idx] < frame->begins[idx])
		{
			frame->ends[idx] = frame->begins[idx];
		}
		previous_end = frame->ends[idx];
	}
	// What it WORKED: each unit right after the one before, the time between them (the GPU waiting for the CPU or the screen) out.
	f64 busy = 0.0;
	for(u32 idx = 0;
		idx < frame->buffer_count;
		++idx)
	{
		f64 length = frame->ends[idx] - frame->begins[idx];
		frame->begins[idx] = busy;
		busy += length;
		frame->ends[idx] = busy;
	}
	f64 first = 0.0;

	for(u32 idx = 0;
		idx < frame->scope_count;
		++idx)
	{
		renderer_gpu_scope_times_t *scope = &frame->scopes[idx];
		// One that did no work on the GPU (no unit in it): nothing long, where it was.
		b32 b_empty = (scope->end < scope->begin) || (scope->begin >= frame->buffer_count);
		f64 at = (scope->begin == 0) ? 0.0 : frame->ends[((scope->begin <= frame->buffer_count) ? scope->begin : frame->buffer_count) - 1];
		f64 scope_begin = b_empty ? at : (frame->begins[scope->begin] - first);
		f64 scope_end = b_empty ? at : (frame->ends[(scope->end < frame->buffer_count) ? scope->end : (frame->buffer_count - 1)] - first);
		trace_event_t event = {};
		event.begin = begin + (u64)(((scope_begin > 0.0) ? scope_begin : 0.0) * ticks_per_second);
		event.end = begin + (u64)(((scope_end > 0.0) ? scope_end : 0.0) * ticks_per_second);
		event.depth = (u8)scope->depth;
		event.kind = TraceKind_Work;
		TraceAddEvent(TRACE_THREAD_GPU_ID, (char*)TRACE_THREAD_GPU, frame->session, scope->name, scope->text, event);
	}
	trace_event_t whole = {};
	f64 length = frame->ends[frame->buffer_count - 1] - first;
	PlatformStoreRelease(&g_renderer.gpu_frame_us, (u32)(((length > 0.0) ? length : 0.0) * 1000000.0) + 1); // the overlay's too
	whole.begin = begin;
	whole.end = begin + (u64)(((length > 0.0) ? length : 0.0) * ticks_per_second);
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
		if((u32)PlatformAtomicLoad(&frame->completed) < frame->needed)
		{
			return; // not yet, and the newer ones neither: the GPU works in order
		}
		frame->b_pending = false;
		if((frame->session == g_trace.recording) && (frame->buffer_count > 0))
		{
			RendererGPUFrameToTrace(timer, frame);
		}
	}
}

/** What this frame had, for the telemetry. */
internal_f void
RendererTraceCounters(renderer_t *renderer)
{
	if(!g_trace.recording)
	{
		return;
	}
	u32 lights = 0;
	for(u32 idx = 0;
		idx < g_scene->current_light_proxies;
		++idx)
	{
		lights += g_scene->light_proxies[idx].b_in_use ? 1 : 0;
	}
	TRACE_COUNTER(Draw calls, renderer->draw_calls);
	TRACE_COUNTER(Triangles, renderer->triangles);
	TRACE_COUNTER(Lights, lights);
	TRACE_COUNTER(Lights with shadows, renderer->shadow_light_count);
}

/////////////////////
//// Commands from the engine thread

/** Render thread, after the UI of this frame: the finished image is copied into memory the CPU reads. The pixels go to the
 * callback once the GPU has done it (RendererFinishScreenshot). */
internal_f void
RendererCopyScreenshot(renderer_t *renderer)
{
	TRACE_GPU(Screenshot);
	id<MTLBlitCommandEncoder> blit = RendererBlitEncoder(renderer);
	[blit copyFromTexture:renderer->scene_resolved
	          sourceSlice:0
	          sourceLevel:0
	         sourceOrigin:MTLOriginMake(0, 0, 0)
	           sourceSize:MTLSizeMake(renderer->backbuffer_width, renderer->backbuffer_height, 1)
	             toBuffer:renderer->screenshot_buffer
	    destinationOffset:0
	destinationBytesPerRow:renderer->backbuffer_width * 4
	destinationBytesPerImage:renderer->backbuffer_width * renderer->backbuffer_height * 4];
	[blit endEncoding];
}

/** Render thread, once the frame's command buffer has finished (waited for: acceptable for a screenshot, never every frame):
 * the pixels to the callback. */
internal_f void
RendererFinishScreenshot(renderer_t *renderer, id<MTLCommandBuffer> frame_buffer)
{
	TRACE(RendererCaptureScreenshot);
	renderer->screenshot_pending = false;
	[frame_buffer waitUntilCompleted];

	// The pixels only live during the callback, so they come from scratch memory of the renderer arena.
	SCRATCH_ARENA(renderer->memory);
	image_t image = {};
	image.width = renderer->backbuffer_width;
	image.height = renderer->backbuffer_height;
	u64 pixels_size = (u64)image.width * image.height * 4;
	if(temp_arena->used + pixels_size > temp_arena->size)
	{
		LOG(LogRenderer, Error, "RendererCaptureScreenshot: not enough renderer memory for a %ux%u screenshot", image.width, image.height);
		return;
	}
	image.pixels = (u8*)push_size(temp_arena, pixels_size);
	bytes_copy(image.pixels, [renderer->screenshot_buffer contents], (u32)pixels_size);

	/* The window ignores alpha, but blended draws (the grid) leave alpha < 255 in the scene image. A PNG viewer would then
	 * mix those pixels with its own background, so the screenshot is made opaque: exactly what is seen on screen. */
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
		LOG(LogRenderer, Warning, "RendererRequestScreenshot: no mailbox memory, screenshot ignored");
		return;
	}

	args->callback = callback;
	args->user_data = user_data;

	render_command_t render_command;
	render_command.command = command;
	render_command.user_data = args;

	RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
}

global_f void
RendererSetSprite(sprite_component_t *component, u32 texture, animation_cell_t cell, vec3_t feet, u32 entity_id)
{
	struct create_sprite_t
	{
		sprite_component_t *component;
		u32 texture;
		animation_cell_t cell;
		f32 height;
		vec3_t feet;
		u32 entity_id;
	};

	command_t command = [](void *data)
	{
		create_sprite_t *args = (create_sprite_t*)data;

		// Already has a proxy (the component was edited): the same proxy, with what the component says now.
		// component->proxy is written and read here only.
		sprite_proxy_t *existing = args->component->proxy;
		if(existing)
		{
			existing->texture = args->texture;
			existing->cell = args->cell;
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
			LOG(LogRenderer, Error, "RendererSetSprite: out of sprite proxies (%u), a sprite will not be drawn", g_scene->max_sprite_proxies);
			return;
		}

		if(!proxy)
		{
			proxy = &g_scene->sprite_proxies[g_scene->current_sprite_proxies++];
		}
		proxy->b_in_use = true;
		proxy->feet = args->feet;
		proxy->height = args->height;
		proxy->texture = args->texture;
		proxy->cell = args->cell;
		proxy->entity_id = args->entity_id;

		args->component->proxy = proxy;
	};

	if(create_sprite_t *args = (create_sprite_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(create_sprite_t)))
	{
		args->component = component;
		args->texture = texture;
		args->cell = cell;
		args->height = component->height;
		args->feet = feet;
		args->entity_id = entity_id;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}

/** A texture the shaders read, with these pixels (RGBA8, rows top to bottom). Memory the CPU writes once: shared where the
 * CPU and the GPU have the same memory (Apple's chips), managed (a copy for each, synchronized) where not. */
internal_f id<MTLTexture>
RendererMakeTextureWithPixels(renderer_t *renderer, MTLPixelFormat format, u32 width, u32 height, u32 mip_levels, void *pixels,
                              u32 bytes_per_row)
{
	MTLTextureDescriptor *descriptor = [[MTLTextureDescriptor alloc] init];
	descriptor.textureType = MTLTextureType2D;
	descriptor.pixelFormat = format;
	descriptor.width = width;
	descriptor.height = height;
	descriptor.mipmapLevelCount = mip_levels;
	descriptor.usage = MTLTextureUsageShaderRead;
	descriptor.storageMode = [renderer->device hasUnifiedMemory] ? MTLStorageModeShared : MTLStorageModeManaged;
	id<MTLTexture> texture = [renderer->device newTextureWithDescriptor:descriptor];
	[descriptor release];
	if(texture)
	{
		[texture replaceRegion:MTLRegionMake2D(0, 0, width, height) mipmapLevel:0 withBytes:pixels bytesPerRow:bytes_per_row];
	}
	return texture;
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

		// _SRGB like every colour texture: the shader reads linear values. White stays white; alpha (the glyph coverage) is
		// never converted. No mipmaps: drawn 1:1.
		id<MTLTexture> atlas = RendererMakeTextureWithPixels(renderer, MTLPixelFormatRGBA8Unorm_sRGB, UI_ATLAS_WIDTH,
		                                                     UI_ATLAS_HEIGHT, 1, args->pixels, UI_ATLAS_WIDTH * sizeof(u32));
		if(!atlas)
		{
			LOG(LogRenderer, Error, "RendererSetUIAtlas: could not make the texture, the UI will not be drawn");
			return;
		}
		RendererRelease((id*)&renderer->ui_atlas);
		renderer->ui_atlas = atlas;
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
		LOG(LogRenderer, Error, "RendererSetUIAtlas: no mailbox (called outside init/update?), the UI will not be drawn");
	}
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

	// A copy now, into its layer when the next frame begins: a frame the GPU is still drawing may be reading the layer.
	command_t command = [](void *data)
	{
		set_addon_mask_t *args = (set_addon_mask_t*)data;
		renderer_t *renderer = &g_renderer;
		if(renderer->addon_masks)
		{
			renderer_addon_upload_t *upload = 0;
			for(u32 idx = 0;
				idx < renderer->addon_upload_count;
				++idx)
			{
				if(renderer->addon_uploads[idx].shape == args->shape)
				{
					upload = &renderer->addon_uploads[idx]; // a newer one of the same shape replaces it
				}
			}
			if(!upload && (renderer->addon_upload_count < ADDON_SHAPES_MAX))
			{
				upload = &renderer->addon_uploads[renderer->addon_upload_count++];
				*upload = {};
			}
			if(upload)
			{
				RendererRelease((id*)&upload->pixels);
				upload->shape = args->shape;
				upload->pixels = [renderer->device newBufferWithBytes:args->pixels length:ADDON_MASK_BYTES
				                                              options:MTLResourceStorageModeShared];
				renderer->addon_half_size[args->shape] = args->half_size;
			}
		}
		PlatformAtomicExchange(args->in_flight, 0);
	};

	set_addon_mask_t *args = (set_addon_mask_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(set_addon_mask_t));
	if(!args)
	{
		return false;
	}
	args->shape = shape;
	args->half_size = half_size;
	args->pixels = pixels;
	args->in_flight = in_flight;

	render_command_t render_command;
	render_command.command = command;
	render_command.user_data = args;
	RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	return true;
}

/** Render thread, at the start of a frame: the masks painted since the last one go into their layers, before anything reads
 * them. */
internal_f void
RendererUploadAddonMasks(renderer_t *renderer)
{
	if(renderer->addon_upload_count == 0)
	{
		return;
	}
	id<MTLBlitCommandEncoder> blit = RendererBlitEncoder(renderer);
	for(u32 idx = 0;
		idx < renderer->addon_upload_count;
		++idx)
	{
		renderer_addon_upload_t *upload = &renderer->addon_uploads[idx];
		[blit copyFromBuffer:upload->pixels
		        sourceOffset:0
		   sourceBytesPerRow:ADDON_MASK_SIZE
		 sourceBytesPerImage:ADDON_MASK_BYTES
		          sourceSize:MTLSizeMake(ADDON_MASK_SIZE, ADDON_MASK_SIZE, 1)
		           toTexture:renderer->addon_masks
		    destinationSlice:upload->shape - 1
		    destinationLevel:0
		   destinationOrigin:MTLOriginMake(0, 0, 0)];
	}
	[blit endEncoding];
	// The copies are kept until the command buffer is done with them: Metal holds them while it needs them.
	for(u32 idx = 0;
		idx < renderer->addon_upload_count;
		++idx)
	{
		RendererRelease((id*)&renderer->addon_uploads[idx].pixels);
	}
	renderer->addon_upload_count = 0;
}

/** Render thread: rebuilds the images of the window's size for a new client size. */
internal_f void
RendererResize(renderer_t *renderer, u32 width, u32 height)
{
	TRACE(RendererResize);
	// Minimized windows can report 0x0, there is nothing to draw into, keep the old images.
	if(width == 0 || height == 0)
	{
		return;
	}

	if(width == renderer->backbuffer_width && height == renderer->backbuffer_height)
	{
		return;
	}

	RendererReleaseSizeDependentResources(renderer);
	if(!RendererCreateSizeDependentResources(renderer, width, height))
	{
		LOG(LogRenderer, Error, "RendererResize: could not recreate the images of the window's size");
	}
}

/* Only the GPU in the machine: there is no software renderer like WARP on macOS. Keep the names in sync with the "device"
 * choices (PLATFORM_RENDER_DEVICES, platform.h). */

internal_f bool
RenderInitMacOS(renderer_t *renderer, u32 width, u32 height)
{
	renderer->device = MTLCreateSystemDefaultDevice();
	if(!renderer->device)
	{
		LOG(LogRenderer, Error, "This Mac has no Metal GPU");
		return false;
	}
	renderer->queue = [renderer->device newCommandQueue];
	renderer->window = &g_engine->main_window;
	renderer->layer = (CAMetalLayer*)g_engine->main_window.layer;
	if(!renderer->layer)
	{
		LOG(LogRenderer, Error, "The window has no Metal layer to draw into");
		return false;
	}
	renderer->layer.device = renderer->device;
	renderer->layer.pixelFormat = RENDERER_DRAWABLE_FORMAT;
	renderer->layer.displaySyncEnabled = YES; // wait for the screen, like Present(1)
	renderer->frames_semaphore = dispatch_semaphore_create(RENDERER_FRAMES_IN_FLIGHT);

	renderer->msaa_samples = RendererChooseMSAASamples(renderer->device);
	renderer->screenshot_pending = false;
	if(!RendererCreateSizeDependentResources(renderer, width, height))
	{
		LOG(LogRenderer, Error, "RenderInitMacOS: could not create the window sized resources");
		return false;
	}

	for(u32 shader = 1;
		shader < RendererShader_Num;
		++shader)
	{
		RendererCompileShader(renderer, shader);
	}
	// Without them there is no world to draw, nor a way to show it: it says why.
	if(!renderer->functions[RendererShader_TriangleVS] || !renderer->functions[RendererShader_TrianglePS] ||
	   !renderer->functions[RendererShader_BlitVS] || !renderer->functions[RendererShader_BlitPS])
	{
		return false;
	}
	RendererCreatePipelines(renderer);
	RendererCreateDepthStates(renderer);
	RendererCreateEmptyTextures(renderer);
	RendererCreateShadowResources(renderer);
	RendererCreateAddonResources(renderer);
	RendererCreateFrameBuffers(renderer);
	RendererGPUTimerInit(renderer);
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
	// The images cover the client area (window minus title bar), one pixel per point.
	u32 width = 0;
	u32 height = 0;
	WindowGetClientSize(&g_engine->main_window, &width, &height);
	g_renderer.memory = render_arena;
	@autoreleasepool
	{
		return RenderInitMacOS(&g_renderer, width, height);
	}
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
			LOG(LogRenderer, Warning, "RendererCreateSceneProxy: out of scene proxies (%u)", g_scene->max_scene_proxies);
			return 0;
		}
		scene_proxy = g_scene->scene_proxies + (g_scene->current_scene_proxies++);
	}

	// The proxy array comes from the renderer arena, which is used as scratch before: whatever was there must not
	// leak in (a garbage render_flags used to switch on the wireframe overlay on random meshes).
	scene_proxy->transform = TransformIdentity();
	scene_proxy->mesh = 0;
	scene_proxy->texture = 0;
	scene_proxy->render_flags = 0;
	scene_proxy->entity_id = ENTITY_ID_NONE;
	scene_proxy->b_in_use = true;
	return scene_proxy;
}

/** Loads a PNG into a GPU texture, with its mipmaps (smaller copies, so far or tilted surfaces do not shimmer; the sprites'
 * sampler only reads the full size one). Render thread only. Returns 0 if the file cannot be loaded. */
internal_f id<MTLTexture>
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
	*out_width = image.width;
	*out_height = image.height;

	// PNGs are painted in sRGB: with an _sRGB format the GPU turns them into linear colour when sampling.
	id<MTLTexture> texture = RendererMakeTextureWithPixels(r, MTLPixelFormatRGBA8Unorm_sRGB, image.width, image.height,
	                                                       RendererMipLevels(image.width, image.height), image.pixels,
	                                                       image.width * 4);
	if(!texture)
	{
		LOG(LogRenderer, Error, "Texture %s: could not create the GPU texture", path);
		return 0;
	}

	// The GPU makes the smaller levels from the first. Its own command buffer, now: the queue runs it before the next frame.
	@autoreleasepool
	{
		id<MTLCommandBuffer> mips = [r->queue commandBuffer];
		id<MTLBlitCommandEncoder> blit = [mips blitCommandEncoder];
		[blit generateMipmapsForTexture:texture];
		[blit endEncoding];
		[mips commit];
	}
	return texture;
}

internal_f gpu_mesh_t
RendererCreateMeshFromasset(renderer_t *r, mesh_importer_data_t *importer_data)
{
	TRACE(RendererCreateMeshFromasset);
	SCRATCH_ARENA(r->memory)

	u32 asset_max_verteces = importer_data->face_num * 3;
	gpu_mesh_t result = {};

	hash_map_t vertex_to_index_map /*gpu_vertex - u32*/ = HASH_MAP(temp_arena, asset_max_verteces, gpu_vertex_t, u32, hash_function_gpu_vertex);

	// A buffer with the max vertices as the faces * 3, if none of the vertices are shared.
	gpu_vertex_t *temp_verteces = push_array(temp_arena, asset_max_verteces, gpu_vertex_t);
	u32 unique_verteces = 0;

	u32 *index_buffer = push_array(temp_arena, asset_max_verteces, u32);
	u32 indexes_num = 0;

	for(u32 face_idx = 0;
		face_idx < importer_data->face_num;
		++face_idx)
	{
		face_t *face = &importer_data->faces[face_idx];
		s32 corners[3] = { face->a, face->b, face->c };
		texture_uv_t uvs[3] = { face->a_uv, face->b_uv, face->c_uv };
		for(u32 corner = 0;
			corner < 3;
			++corner)
		{
			vec3_t vertex = importer_data->verteces[corners[corner]];
			gpu_vertex_t gpu_vertex = {};
			gpu_vertex.u = uvs[corner].u;
			gpu_vertex.v = uvs[corner].v;
			gpu_vertex.x = vertex.x;
			gpu_vertex.y = vertex.y;
			gpu_vertex.z = vertex.z;

			// The same vertex (position and uv) as one before: its index. Otherwise a new one.
			u32 *found_idx = (u32*)hash_map_find(&vertex_to_index_map, &gpu_vertex, sizeof(gpu_vertex_t));
			if(!found_idx)
			{
				gpu_vertex.r = 1;
				gpu_vertex.g = 1;
				gpu_vertex.b = 1;
				gpu_vertex.a = 1;

				temp_verteces[unique_verteces] = gpu_vertex;
				HASH_MAP_ADD(vertex_to_index_map, gpu_vertex_t, u32, gpu_vertex, unique_verteces);
				index_buffer[indexes_num++] = unique_verteces;
				unique_verteces++;
			}
			else
			{
				index_buffer[indexes_num++] = *found_idx;
			}
		}
	}

	if((unique_verteces == 0) || (indexes_num == 0))
	{
		return result;
	}
	result.vertex_buffer = [r->device newBufferWithBytes:temp_verteces length:unique_verteces * sizeof(gpu_vertex_t)
	                                             options:MTLResourceStorageModeShared];
	result.index_buffer = [r->device newBufferWithBytes:index_buffer length:indexes_num * sizeof(u32)
	                                            options:MTLResourceStorageModeShared];
	result.vertex_count = unique_verteces;
	result.indexes_count = indexes_num;

	// The sphere around its box.
	vec3_t min = {};
	vec3_t max = {};
	for(u32 idx = 0;
		idx < unique_verteces;
		++idx)
	{
		gpu_vertex_t *v = &temp_verteces[idx];
		min.x = ((idx == 0) || (v->x < min.x)) ? v->x : min.x;
		min.y = ((idx == 0) || (v->y < min.y)) ? v->y : min.y;
		min.z = ((idx == 0) || (v->z < min.z)) ? v->z : min.z;
		max.x = ((idx == 0) || (v->x > max.x)) ? v->x : max.x;
		max.y = ((idx == 0) || (v->y > max.y)) ? v->y : max.y;
		max.z = ((idx == 0) || (v->z > max.z)) ? v->z : max.z;
	}
	vec3_t half = Vec3Sub(max, min);
	Vec3MultiplyF32(&half, 0.5f);
	Vec3Add(min, half, &result.centre);
	result.radius = F32Sqrt(Vec3Dot(half, half));

	LOG(LogRenderer, Verbose, "Mesh: %i vertices, %i indexes", unique_verteces, indexes_num);
	return result;
}

global_f void
RendererCreateMesh(u32 mesh, mesh_importer_data_t *data, volatile s32 *pending)
{
	struct create_mesh_t
	{
		u32 mesh;
		mesh_importer_data_t data; // a copy; its arrays are in the geometry memory
		volatile s32 *pending;
	};
	static_assert(sizeof(create_mesh_t) <= RENDER_COMMAND_ARGS_MAX_SIZE, "The args of a command");

	command_t command = [](void *user_data)
	{
		create_mesh_t *args = (create_mesh_t*)user_data;
		g_renderer.meshes[args->mesh] = RendererCreateMeshFromasset(&g_renderer, &args->data);
		PlatformAtomicDecrement(args->pending);
	};

	if(create_mesh_t *args = (create_mesh_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(create_mesh_t)))
	{
		args->mesh = mesh;
		args->data = *data;
		args->pending = pending;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}

/** A command whose only argument is a handle. */
internal_f void
RendererSendHandleCommand(command_t command, u32 handle)
{
	if(u32 *args = (u32*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(u32)))
	{
		*args = handle;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}

global_f void
RendererUnloadMesh(u32 mesh)
{
	// Release: Metal keeps the memory while a command buffer that is not finished uses it.
	command_t command = [](void *data)
	{
		gpu_mesh_t *gpu_mesh = &g_renderer.meshes[*(u32*)data];
		RendererRelease((id*)&gpu_mesh->vertex_buffer);
		RendererRelease((id*)&gpu_mesh->index_buffer);
		*gpu_mesh = {};
	};
	RendererSendHandleCommand(command, mesh);
}

global_f void
RendererUnloadTexture(u32 texture)
{
	command_t command = [](void *data)
	{
		gpu_texture_t *gpu_texture = &g_renderer.textures[*(u32*)data];
		RendererRelease((id*)&gpu_texture->texture);
		*gpu_texture = {};
	};
	RendererSendHandleCommand(command, texture);
}

global_f void
RendererCreateTexture(u32 texture, string_t *file)
{
	struct create_texture_t
	{
		u32 texture;
		string_t *file; // string table: stays alive and unchanged, safe to read from the render thread
	};

	command_t command = [](void *data)
	{
		create_texture_t *args = (create_texture_t*)data;
		gpu_texture_t *gpu_texture = &g_renderer.textures[args->texture];
		SCRATCH_ARENA(g_renderer.memory);
		@autoreleasepool
		{
			gpu_texture->texture = RendererCreateTextureFromPNG(&g_renderer, temp_arena, args->file->to_cstr(),
			                                                    &gpu_texture->width, &gpu_texture->height);
		}
	};

	if(create_texture_t *args = (create_texture_t*)RenderMailBoxRequestArgsMemory(g_engine_reserver, sizeof(create_texture_t)))
	{
		args->texture = texture;
		args->file = file;

		render_command_t render_command;
		render_command.command = command;
		render_command.user_data = args;
		RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	}
}

/////////////////////
//// Drawing

internal_f void
SetDebugColor(renderer_t* renderer, f32 r, f32 g, f32 b, f32 a, int use, f32 emissive, f32 wetness, u32 addon_count)
{
	constant_buffer_debug *cb = &g_renderer_debug_constants;
	cb->debugColor[0] = r;
	cb->debugColor[1] = g;
	cb->debugColor[2] = b;
	cb->debugColor[3] = a;
	cb->useDebugColor = use;
	cb->emissive = emissive;
	cb->wetness = wetness;
	cb->addon_count = addon_count;
}

internal_f id<MTLTexture>
RendererTextureOrEmpty(renderer_t *renderer, id<MTLTexture> texture)
{
	return texture ? texture : renderer->empty_texture;
}

/** What every mesh and sprite reads besides its own: the shadows (vertex shaders of the sprites too), and for the meshes the
 * light of the frame, the reflection and what is painted (the registers the D3D11 renderer leaves bound). */
internal_f void
RendererBindSceneResources(renderer_t *renderer, id<MTLRenderCommandEncoder> encoder)
{
	id<MTLTexture> shadows = ((renderer->shadow_light_count > 0) && renderer->shadow_maps) ? renderer->shadow_maps :
		renderer->empty_cube_array;
	[encoder setVertexTexture:shadows atIndex:3];
	[encoder setFragmentTexture:shadows atIndex:3];
	[encoder setFragmentBytes:&g_renderer_lighting_constants length:sizeof(g_renderer_lighting_constants) atIndex:3];
	[encoder setFragmentTexture:(renderer->b_reflection ? renderer->reflection : renderer->empty_texture) atIndex:1];
	[encoder setFragmentBytes:&g_renderer_addon_constants length:sizeof(g_renderer_addon_constants) atIndex:4];
	[encoder setFragmentTexture:(renderer->addon_masks ? renderer->addon_masks : renderer->empty_array) atIndex:4];
}

internal_f void
RenderGPUMesh(renderer_t *renderer, u32 pipeline, u32 depth_state, gpu_mesh_t* mesh, gpu_texture_t *texture,
              transform_t *transform, mat4_t* projTview, b32 b_clip_under_ground)
{
	if(!mesh->vertex_buffer || !renderer->pipelines[pipeline])
	{
		return; // nothing loaded (or its shaders did not compile): D3D11 draws nothing either
	}
	id<MTLRenderCommandEncoder> encoder = RendererEncoder(renderer);

	// Getting the transform matrix from local space to world space - (Column major) World = Transform * Rotation * Scale
	mat4_t world_matrix, mvp;
	TransformToMatrix(&world_matrix, *transform);
	//(Column major) world_matrix(mvp) = (proj * view * world)
	Mat4Mul(&mvp, projTview, &world_matrix);

	constant_buffer_mvp cb = {};
	bytes_copy(cb.mvp, mvp.d, sizeof(mvp.d));
	bytes_copy(cb.world, world_matrix.d, sizeof(world_matrix.d));
	cb.clip_under_ground = b_clip_under_ground ? 1.0f : 0.0f;

	[encoder setRenderPipelineState:renderer->pipelines[pipeline]];
	[encoder setDepthStencilState:renderer->depth_states[depth_state]];
	[encoder setVertexBuffer:mesh->vertex_buffer offset:0 atIndex:0];
	[encoder setVertexBytes:&cb length:sizeof(cb) atIndex:1];
	[encoder setFragmentBytes:&g_renderer_debug_constants length:sizeof(g_renderer_debug_constants) atIndex:1];
	[encoder setFragmentTexture:RendererTextureOrEmpty(renderer, texture->texture) atIndex:0];
	RendererBindSceneResources(renderer, encoder);

	[encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle
	                    indexCount:mesh->indexes_count
	                     indexType:MTLIndexTypeUInt32
	                   indexBuffer:mesh->index_buffer
	             indexBufferOffset:0];
	RendererCountDraw(renderer, mesh->indexes_count / 3);
}

/** The scene image and its depth, cleared: where the meshes, the sprites and the grid go. */
internal_f void
BeginFrame(renderer_t *renderer)
{
	TRACE(BeginFrame);
	renderer_pass_t pass = {};
	pass.color = renderer->scene_msaa;
	pass.depth = renderer->depth_buffer;
	pass.b_clear_color = true;
	pass.clear_color[3] = 1.0f;
	pass.b_clear_depth = true;
	RendererBeginPass(renderer, &pass);
}

/** The scene image again (after the ids), without its depth and keeping what it has: the debug shapes and the outline do
 * not test depth. */
internal_f void
RendererBeginOverScene(renderer_t *renderer)
{
	renderer_pass_t pass = {};
	pass.color = renderer->scene_msaa;
	RendererBeginPass(renderer, &pass);
}

/** A fullscreen triangle with this pipeline, into the pass that is set. */
internal_f void
RendererDrawFullscreen(renderer_t *renderer, u32 pipeline)
{
	id<MTLRenderCommandEncoder> encoder = RendererEncoder(renderer);
	[encoder setRenderPipelineState:renderer->pipelines[pipeline]];
	[encoder setDepthStencilState:renderer->depth_states[RendererDepthState_None]];
	[encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	RendererCountDraw(renderer, 1);
}

/** Copies the finished image to the window. Same size: a 1:1 copy. Not while the window cannot be seen (minimized): asking
 * the window for an image then would wait for one that does not come. Returns the image to present, 0 = none. */
internal_f id<CAMetalDrawable>
BlitSceneToBackBuffer(renderer_t *renderer)
{
	TRACE(BlitSceneToBackBuffer);
	if(!PlatformAtomicLoad(&renderer->window->b_presentable) || !renderer->pipelines[RendererPipeline_Blit])
	{
		return nil;
	}
	id<CAMetalDrawable> drawable = nil;
	{
		// Until the window gives back an image: the GPU still showing the last ones is in here too.
		TRACE_WAIT(Next drawable);
		f64 wait_begin = PlatformNow();
		drawable = [renderer->layer nextDrawable];
		renderer->frame_wait_ms += (f32)(PlatformNow() - wait_begin);
	}
	if(!drawable)
	{
		return nil;
	}
	TRACE_GPU(Copy to window);
	renderer_pass_t pass = {};
	pass.color = drawable.texture;
	RendererBeginPass(renderer, &pass);
	id<MTLRenderCommandEncoder> encoder = RendererEncoder(renderer);
	[encoder setFragmentTexture:renderer->scene_resolved atIndex:0];
	RendererDrawFullscreen(renderer, RendererPipeline_Blit);
	RendererEndPass(renderer);
	return drawable;
}

/** A UI list (ui_draw.h) on top of the resolved scene image, batch by batch with its scissor. vertices: its own buffer of this frame
 * (each list has its own: the GPU reads them later, both in the same frame). */
internal_f void
RenderUI(renderer_t *renderer, ui_draw_list_t *list, id<MTLBuffer> vertices)
{
	TRACE(RenderUI);
	if((list->vertex_count == 0) || !renderer->pipelines[RendererPipeline_UI] || !renderer->ui_atlas)
	{
		return;
	}
	TRACE_GPU(UI);

	bytes_copy([vertices contents], list->vertices, sizeof(ui_vertex_t) * list->vertex_count);

	f32 width = (f32)renderer->backbuffer_width;
	f32 height = (f32)renderer->backbuffer_height;
	constant_buffer_ui cb = {};
	cb.screen_size[0] = width;
	cb.screen_size[1] = height;

	renderer_pass_t pass = {};
	pass.color = renderer->scene_resolved;
	RendererBeginPass(renderer, &pass);

	for(u32 batch_idx = 0;
		batch_idx < list->batch_count;
		++batch_idx)
	{
		ui_draw_batch_t *batch = &list->batches[batch_idx];
		if(batch->vertex_count == 0)
		{
			continue;
		}

		// Clip rectangle -> whole pixels inside the image. Fractions round outwards: never cut a pixel the UI meant to
		// show. Empty after clamping = nothing of it is on screen.
		f32 x0 = (batch->clip.x0 > 0.0f) ? batch->clip.x0 : 0.0f;
		f32 y0 = (batch->clip.y0 > 0.0f) ? batch->clip.y0 : 0.0f;
		f32 x1 = (batch->clip.x1 < width) ? batch->clip.x1 : width;
		f32 y1 = (batch->clip.y1 < height) ? batch->clip.y1 : height;
		if((x1 <= x0) || (y1 <= y0))
		{
			continue;
		}
		u32 left = (u32)x0;
		u32 top = (u32)y0;
		u32 right = (u32)x1 + (((f32)(u32)x1 < x1) ? 1 : 0);
		u32 bottom = (u32)y1 + (((f32)(u32)y1 < y1) ? 1 : 0);
		right = (right > renderer->backbuffer_width) ? renderer->backbuffer_width : right;
		bottom = (bottom > renderer->backbuffer_height) ? renderer->backbuffer_height : bottom;
		if((right <= left) || (bottom <= top))
		{
			continue;
		}

		id<MTLTexture> texture = renderer->ui_atlas;
		if(batch->texture != 0)
		{
			texture = (batch->texture < ASSET_MANAGER_MAX_TEXTURES) ? renderer->textures[batch->texture].texture : nil;
		}
		if(!texture)
		{
			continue; // an image that could not be loaded (it is in the log)
		}

		// Everything again for each batch: a split of the telemetry may have opened a new encoder.
		id<MTLRenderCommandEncoder> encoder = RendererEncoder(renderer);
		[encoder setRenderPipelineState:renderer->pipelines[RendererPipeline_UI]];
		[encoder setDepthStencilState:renderer->depth_states[RendererDepthState_None]];
		[encoder setVertexBuffer:vertices offset:0 atIndex:0];
		[encoder setVertexBytes:&cb length:sizeof(cb) atIndex:1];
		MTLScissorRect scissor = { left, top, right - left, bottom - top };
		[encoder setScissorRect:scissor];
		[encoder setFragmentTexture:texture atIndex:0];
		[encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:batch->first_vertex vertexCount:batch->vertex_count];
		RendererCountDraw(renderer, batch->vertex_count / 3);
	}
	RendererEndPass(renderer);
}

/** Render thread: a fullscreen triangle into `target` with a shader of the glow (bloom_ps.metal, compose_ps.metal), reading
 * `source` (its size in source_width x source_height) and, if there is one, `bloom`. */
internal_f void
RenderBloomPass(renderer_t *renderer, u32 pipeline, u32 mode, id<MTLTexture> target, id<MTLTexture> source, u32 source_width,
                u32 source_height, id<MTLTexture> bloom)
{
	constant_buffer_bloom cb = {};
	cb.texel[0] = 1.0f / (f32)source_width;
	cb.texel[1] = 1.0f / (f32)source_height;
	cb.mode = (s32)mode;
	cb.strength = RENDERER_BLOOM_STRENGTH;

	renderer_pass_t pass = {};
	pass.color = target;
	RendererBeginPass(renderer, &pass);
	id<MTLRenderCommandEncoder> encoder = RendererEncoder(renderer);
	[encoder setFragmentTexture:source atIndex:0];
	[encoder setFragmentTexture:(bloom ? bloom : renderer->empty_texture) atIndex:1];
	[encoder setFragmentBytes:&cb length:sizeof(cb) atIndex:0];
	RendererDrawFullscreen(renderer, pipeline);
}

/** Render thread: the HDR scene and its glow -> the finished image (scene_resolved). */
internal_f void
RenderBloomAndCompose(renderer_t *renderer)
{
	TRACE(RenderBloomAndCompose);
	if(!renderer->pipelines[RendererPipeline_Bloom] || !renderer->pipelines[RendererPipeline_BloomAdd] ||
	   !renderer->pipelines[RendererPipeline_Compose])
	{
		return;
	}
	TRACE_GPU(Bloom);

	// Down: each level from the one before, the first from the scene.
	renderer_bloom_level_t *levels = renderer->bloom;
	RenderBloomPass(renderer, RendererPipeline_Bloom, BloomMode_Bright, levels[0].texture, renderer->scene_hdr,
	                renderer->backbuffer_width, renderer->backbuffer_height, nil);
	for(u32 idx = 1;
		idx < RENDERER_BLOOM_LEVELS;
		++idx)
	{
		RenderBloomPass(renderer, RendererPipeline_Bloom, BloomMode_Down, levels[idx].texture, levels[idx - 1].texture,
		                levels[idx - 1].width, levels[idx - 1].height, nil);
	}

	// Up: each level added to the bigger one.
	for(u32 idx = RENDERER_BLOOM_LEVELS - 1;
		idx > 0;
		--idx)
	{
		RenderBloomPass(renderer, RendererPipeline_BloomAdd, BloomMode_Up, levels[idx - 1].texture, levels[idx].texture,
		                levels[idx].width, levels[idx].height, nil);
	}

	RenderBloomPass(renderer, RendererPipeline_Compose, 0, renderer->scene_resolved, renderer->scene_hdr,
	                renderer->backbuffer_width, renderer->backbuffer_height, levels[0].texture);
	RendererEndPass(renderer);
}

/** Render thread: the end of the frame. Resolve, glow, UI, screenshot, copy to the window, and the frame goes to the GPU. */
internal_f void
EndFrame(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(EndFrame);
	/* Resolve: average the 4 MSAA samples of every pixel into the 1 sample HDR image, the only one shaders can read.
	 * Then its glow, and all of it into the finished image (0..1). */
	{
		TRACE_GPU(Resolve MSAA);
		renderer_pass_t pass = {};
		pass.color = renderer->scene_msaa;
		pass.resolve = (renderer->msaa_samples > 1) ? renderer->scene_hdr : nil;
		RendererBeginPass(renderer, &pass);
		RendererEncoder(renderer); // a pass with no draws: it only loads the image and averages it at its end
		RendererEndPass(renderer);
		if(renderer->msaa_samples <= 1)
		{
			id<MTLBlitCommandEncoder> blit = RendererBlitEncoder(renderer);
			[blit copyFromTexture:renderer->scene_msaa toTexture:renderer->scene_hdr];
			[blit endEncoding];
		}
	}
	RenderBloomAndCompose(renderer);

	// UI after the resolve, straight on the 1-sample image: no MSAA averaging on text, and the screenshot has it. The game's first:
	// the editor's panels and the engine's overlay go on top of it.
	RenderUI(renderer, &frame->game_ui_draw, renderer->game_ui_vertex_buffers[renderer->frame_slot]);
	RenderUI(renderer, &frame->ui_draw, renderer->ui_vertex_buffers[renderer->frame_slot]);

	b32 b_screenshot = renderer->screenshot_pending;
	if(b_screenshot)
	{
		RendererCopyScreenshot(renderer);
	}

	BOOL b_vsync = frame->b_vsync ? YES : NO;
	if(renderer->layer.displaySyncEnabled != b_vsync)
	{
		renderer->layer.displaySyncEnabled = b_vsync; // like Present(1) or Present(0)
	}
	id<CAMetalDrawable> drawable = BlitSceneToBackBuffer(renderer);
	RendererGPUFrameEnd(renderer);
	RendererTraceCounters(renderer);

	// The last command buffer of the frame: when the GPU finishes it, its copies of the per frame buffers are free again and
	// its picks can be read. Not split (not recording), it is the whole frame: its GPU time is the frame's, for the overlay.
	id<MTLCommandBuffer> command_buffer = RendererCommandBuffer(renderer);
	u32 serial = ++renderer->frame_serial;
	dispatch_semaphore_t semaphore = renderer->frames_semaphore;
	volatile u32 *completed = &renderer->completed_serial;
	volatile u32 *gpu_frame_us = &renderer->gpu_frame_us;
	b32 b_whole_frame = frame->b_measure_gpu && !renderer->b_frame_split;
	[command_buffer addCompletedHandler:^(id<MTLCommandBuffer> done)
	{
		if(b_whole_frame)
		{
			f64 seconds = done.GPUEndTime - done.GPUStartTime;
			PlatformStoreRelease(gpu_frame_us, (u32)(((seconds > 0.0) ? seconds : 0.0) * 1000000.0) + 1);
		}
		PlatformStoreRelease(completed, serial);
		dispatch_semaphore_signal(semaphore);
	}];
	if(drawable)
	{
		[command_buffer presentDrawable:drawable];
	}
	[command_buffer commit];
	renderer->command_buffer = nil;

	if(b_screenshot)
	{
		RendererFinishScreenshot(renderer, command_buffer);
	}
}

internal_f void
RenderGrid(renderer_t *renderer, camera_t *camera, mat4_t *vp)
{
	TRACE(RenderGrid);
	if(!renderer->pipelines[RendererPipeline_Grid])
	{
		return;
	}

	TRACE_GPU(Grid);
	mat4_t inv_vp;
	Mat4Inverse(&inv_vp, vp);

	constant_buffer_grid cb = {};
	bytes_copy(cb.inv_vp, inv_vp.d, sizeof(inv_vp.d));
	bytes_copy(cb.vp,     vp->d,    sizeof(vp->d));
	cb.cam_pos[0] = camera->position.x;
	cb.cam_pos[1] = camera->position.y;
	cb.cam_pos[2] = camera->position.z;
	cb.cam_target[0] = camera->target.x;
	cb.cam_target[1] = camera->target.y;
	cb.cam_target[2] = camera->target.z;

	id<MTLRenderCommandEncoder> encoder = RendererEncoder(renderer);
	[encoder setRenderPipelineState:renderer->pipelines[RendererPipeline_Grid]];
	[encoder setDepthStencilState:renderer->depth_states[RendererDepthState_Default]];
	[encoder setFragmentBytes:&cb length:sizeof(cb) atIndex:0];
	[encoder drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
	RendererCountDraw(renderer, 2);
}

/** The cube of this light in the shadow maps, -1 = it casts no shadows. */
internal_f s32
RendererShadowOf(renderer_t *renderer, light_proxy_t *light)
{
	for(u32 idx = 0;
		idx < renderer->shadow_light_count;
		++idx)
	{
		if(renderer->shadow_lights[idx] == light)
		{
			return (s32)idx;
		}
	}
	return -1;
}

/** Render thread, every frame: the first MAX_SHADOW_LIGHTS lights that want shadows get a cube. */
internal_f void
RendererChooseShadowLights(renderer_t *renderer)
{
	b32 b_full = false;
	renderer->shadow_light_count = 0;
	for(u32 idx = 0;
		renderer->shadow_maps && (idx < g_scene->current_light_proxies);
		++idx)
	{
		light_proxy_t *light = &g_scene->light_proxies[idx];
		if(!light->b_in_use || !light->light.b_shadows)
		{
			continue;
		}
		if(renderer->shadow_light_count == MAX_SHADOW_LIGHTS)
		{
			b_full = true;
			break;
		}
		renderer->shadow_lights[renderer->shadow_light_count++] = light;
	}
	if(b_full && !renderer->b_shadow_lights_full)
	{
		LOG(LogRenderer, Warning, "Too many lights with shadows (%u at most): the rest go through everything", MAX_SHADOW_LIGHTS);
	}
	renderer->b_shadow_lights_full = b_full;
}

/** Render thread, before the scene: what each light with shadows sees in each direction, only the depth. The isolated view
 * (editor) has no lights, so no shadows. */
internal_f void
RenderShadowMaps(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(RenderShadowMaps);
	TRACE_GPU(Shadow maps);
	renderer->shadow_light_count = 0;
	if((frame->isolated_entity_id == ENTITY_ID_NONE) && renderer->pipelines[RendererPipeline_MeshShadow])
	{
		RendererChooseShadowLights(renderer);
	}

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
			renderer_pass_t pass = {};
			pass.depth = renderer->shadow_maps;
			pass.depth_slice = shadow * LIGHT_SHADOW_FACES + face;
			pass.b_clear_depth = true;
			RendererBeginPass(renderer, &pass);
			RendererEncoder(renderer); // cleared even with nothing in it

			vec3_t at = {};
			vec3_t up = {};
			LightShadowFace(face, &at, &up);
			Vec3Add(light->position, at, &at);
			mat4_t view;
			mat4_t view_projection;
			Mat4LookAtLH(&view, light->position, at, up);
			Mat4Mul(&view_projection, &projection, &view);

			for(u32 slot = 0;
				slot < g_scene->current_scene_proxies;
				++slot)
			{
				scene_proxy_t *proxy = &g_scene->scene_proxies[slot];
				gpu_mesh_t *mesh = &renderer->meshes[proxy->mesh];
				if(!proxy->b_in_use || (mesh->indexes_count == 0))
				{
					continue;
				}

				// The sphere around the mesh, in the world.
				transform_t transform = proxy->transform;
				light_t at_centre = {};
				at_centre.offset = mesh->centre;
				vec3_t centre = LightWorldPosition(&at_centre, &transform);
				f32 scale = F32Abs(transform.scale.x);
				scale = (F32Abs(transform.scale.y) > scale) ? F32Abs(transform.scale.y) : scale;
				scale = (F32Abs(transform.scale.z) > scale) ? F32Abs(transform.scale.z) : scale;
				if(LightShadowFaceSees(face, light->position, radius, centre, mesh->radius * scale))
				{
					RenderGPUMesh(renderer, RendererPipeline_MeshShadow, RendererDepthState_Default, mesh,
					              &renderer->textures[0], &transform, &view_projection, false);
				}
			}
		}
	}
	RendererEndPass(renderer);
}

/** Render thread: the light of this frame, for the meshes. The isolated view (editor) is at full light: it is for looking
 * at the thing, and the lights are not there. */
internal_f void
RendererSetLighting(renderer_t *renderer, frame_data_t *frame, camera_t *camera)
{
	TRACE(RendererSetLighting);
	constant_buffer_lighting *cb = &g_renderer_lighting_constants;
	bytes_set(cb, 0, sizeof(*cb));
	b32 b_isolated = (frame->isolated_entity_id != ENTITY_ID_NONE);
	lighting_t lighting = b_isolated ? LightingDefault() : frame->lighting;
	vec3_t ambient = LightColorLinear(lighting.ambient);
	cb->ambient[0] = ambient.x;
	cb->ambient[1] = ambient.y;
	cb->ambient[2] = ambient.z;
	vec3_t forward = CameraViewDirection(camera);
	cb->camera_forward[0] = forward.x;
	cb->camera_forward[1] = forward.y;
	cb->camera_forward[2] = forward.z;
	cb->one_over_window[0] = 1.0f / (f32)renderer->backbuffer_width;
	cb->one_over_window[1] = 1.0f / (f32)renderer->backbuffer_height;
	cb->one_over_view_height = 1.0f / camera->view_height;
	cb->reflection_pixels = renderer->b_reflection ? ((f32)renderer->reflection_height / camera->view_height) : 0.0f;

	// Those with shadows first (the isolated view has none), then the rest.
	u32 count = renderer->shadow_light_count;
	for(u32 idx = 0;
		!b_isolated && (idx < g_scene->current_light_proxies);
		++idx)
	{
		light_proxy_t *proxy = &g_scene->light_proxies[idx];
		if(!proxy->b_in_use)
		{
			continue;
		}
		s32 shadow = RendererShadowOf(renderer, proxy);
		constant_buffer_light *light = (shadow >= 0) ? &cb->lights[shadow] : &cb->lights[count++];
		vec3_t color = LightColorLinear(proxy->light.color);
		light->position[0] = proxy->position.x;
		light->position[1] = proxy->position.y;
		light->position[2] = proxy->position.z;
		light->radius = proxy->light.radius;
		light->color[0] = color.x * proxy->light.intensity;
		light->color[1] = color.y * proxy->light.intensity;
		light->color[2] = color.z * proxy->light.intensity;
	}
	cb->light_count = count;
	cb->shadow_count = renderer->shadow_light_count;
}

/** All the light a sprite gets (linear): one value, taken at the middle of its height. What comes from lights with shadows
 * goes apart into cb: whether it arrives is in the GPU (sprite_vs.metal). */
internal_f vec3_t
RendererSpriteLight(renderer_t *renderer, frame_data_t *frame, sprite_proxy_t *sprite, constant_buffer_sprite *cb)
{
	cb->shadow_count = renderer->shadow_light_count;
	cb->shadow_points[0] = sprite->feet.x;
	cb->shadow_points[1] = sprite->feet.y;
	cb->shadow_points[2] = sprite->feet.z;
	cb->shadow_points[3] = sprite->height;
	if(frame->isolated_entity_id != ENTITY_ID_NONE)
	{
		return { 1.0f, 1.0f, 1.0f };
	}
	vec3_t middle = sprite->feet;
	middle.y += sprite->height * 0.5f;
	vec3_t result = LightColorLinear(frame->lighting.ambient);
	for(u32 idx = 0;
		idx < g_scene->current_light_proxies;
		++idx)
	{
		light_proxy_t *proxy = &g_scene->light_proxies[idx];
		if(!proxy->b_in_use)
		{
			continue;
		}
		vec3_t light = LightOnSprite(&proxy->light, proxy->position, middle);
		s32 shadow = RendererShadowOf(renderer, proxy);
		if(shadow < 0)
		{
			Vec3Add(result, light, &result);
			continue;
		}
		cb->shadow_light[shadow][0] = light.x;
		cb->shadow_light[shadow][1] = light.y;
		cb->shadow_light[shadow][2] = light.z;
		cb->shadow_light[shadow][3] = 0.0f;
		cb->shadow_position[shadow][0] = proxy->position.x;
		cb->shadow_position[shadow][1] = proxy->position.y;
		cb->shadow_position[shadow][2] = proxy->position.z;
		cb->shadow_position[shadow][3] = proxy->light.radius;
	}
	return result;
}

/** Render thread: what is painted on this entity, for its next draws. Returns how many addons. */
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
	g_renderer_addon_constants = addons;
	return count;
}

/** The pipeline of the meshes for this pass, into the images that are set. */
internal_f u32
RendererMeshPipeline(renderer_t *renderer, enum_draw_pass pass)
{
	if(pass == DrawPass_Reflection)
	{
		return RendererPipeline_MeshReflection;
	}
	if(pass == DrawPass_Ids)
	{
		return renderer->pass.color ? RendererPipeline_MeshIds : RendererPipeline_MeshDepth;
	}
	return RendererPipeline_MeshScreen;
}

/** Draws the scene seen from camera (the copy of this frame, never the live engine camera), into the pass that is set.
 * pass: DrawPass_Ids, every mesh writes its entity id instead of its colour (or only its depth, with no image: the
 * selection), and the wireframe overlay (a look, not a shape) is skipped. Same geometry and matrices as on the screen.
 * DrawPass_Reflection: upside down, only what is over the ground.
 * only_entity_id: ENTITY_ID_NONE = every mesh; otherwise only that entity's (the selection pass, with the ids). */
internal_f void
RenderMeshes(renderer_t *renderer, camera_t *camera, enum_draw_pass pass, u32 only_entity_id)
{
	TRACE(RenderMeshes);
	TRACE_GPU(Meshes);
	f32 aspect = (f32)renderer->backbuffer_width / (f32)renderer->backbuffer_height;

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
	u32 pipeline = RendererMeshPipeline(renderer, pass);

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
		if((only_entity_id != ENTITY_ID_NONE) && (proxy->entity_id != only_entity_id))
		{
			continue;
		}

		if(pass == DrawPass_Ids)
		{
			// A mesh without an entity still writes depth (and 0): it hides what is behind it, it just cannot be picked.
			constant_buffer_id id = {};
			id.entity_id = proxy->entity_id;
			[RendererEncoder(renderer) setFragmentBytes:&id length:sizeof(id) atIndex:2];
			RenderGPUMesh(renderer, pipeline, RendererDepthState_Default, mesh, texture, &transform, &projTview, b_reflection);
			continue;
		}

		// SOLID PASS
		u32 addon_count = RendererSetAddons(renderer, proxy->entity_id);
		SetDebugColor(renderer, 0, 0, 0, 0, 0, proxy->emissive, renderer->b_reflection ? proxy->wetness : 0.0f, addon_count); // its texture, lit
		RenderGPUMesh(renderer, pipeline, RendererDepthState_Default, mesh, texture, &transform, &projTview, b_reflection);

		// WIREFRAME PASS
		if(HasFlag(mesh_flags, RendererFlag_WireFrame) && !b_reflection)
		{
			SetDebugColor(renderer, 0, 0, 0, 1, 1, 0, 0, 0); // white
			[RendererEncoder(renderer) setTriangleFillMode:MTLTriangleFillModeLines];
			RenderGPUMesh(renderer, pipeline, RendererDepthState_WireframeOverlay, mesh, texture, &transform, &projTview,
			              b_reflection);
			[RendererEncoder(renderer) setTriangleFillMode:MTLTriangleFillModeFill];
		}
	}
}

/** Draws the sprites (sprite_component_t), into the pass that is set. After the meshes, with depth test and depth write on
 * like a solid object: the alpha cut in the pixel shader means there is nothing half transparent to sort.
 * pass, only_entity_id: as in RenderMeshes. With the ids each sprite writes its own (same quad, same alpha cut). */
internal_f void
RenderSprites(renderer_t *renderer, frame_data_t *frame, enum_draw_pass pass, u32 only_entity_id)
{
	TRACE(RenderSprites);
	b32 b_ids = (pass == DrawPass_Ids);
	b32 b_reflection = (pass == DrawPass_Reflection);
	u32 pipeline = RendererPipeline_SpriteScreen;
	if(b_reflection)
	{
		pipeline = RendererPipeline_SpriteReflection;
	}
	else if(b_ids)
	{
		pipeline = renderer->pass.color ? RendererPipeline_SpriteIds : RendererPipeline_SpriteDepth;
	}
	if(!renderer->pipelines[pipeline] || (g_scene->current_sprite_proxies == 0))
	{
		return;
	}
	TRACE_GPU(Sprites);

	f32 aspect = (f32)renderer->backbuffer_width / (f32)renderer->backbuffer_height;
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
		if(!texture->texture)
		{
			continue;
		}
		if((only_entity_id != ENTITY_ID_NONE) && (sprite->entity_id != only_entity_id))
		{
			continue;
		}

		// One drawing of a sheet, or the whole picture. The width comes from the drawing: a sheet is as wide as all of them.
		animation_cell_t cell = sprite->cell;
		if(cell.width == 0)
		{
			cell = { 0, 0, texture->width, texture->height };
		}
		f32 width = CameraBillboardWidth(&camera, sprite->height, cell.width, cell.height);
		billboard_quad_t quad = CameraComputeBillboard(&camera, sprite->feet, width, sprite->height, SPRITE_DEPTH_BIAS);

		constant_buffer_sprite cb = {};
		bytes_copy(cb.view_projection, view_projection.d, sizeof(view_projection.d));
		for(u32 corner = 0;
			corner < enum_billboard_corner_num;
			++corner)
		{
			cb.corners[corner][0] = quad.corners[corner].x;
			cb.corners[corner][1] = quad.corners[corner].y;
			cb.corners[corner][2] = quad.corners[corner].z;
			cb.corners[corner][3] = 1.0f;
		}
		vec3_t light = RendererSpriteLight(renderer, frame, sprite, &cb);
		cb.light[0] = light.x;
		cb.light[1] = light.y;
		cb.light[2] = light.z;
		cb.light[3] = 1.0f;
		cb.clip_under_ground = b_reflection ? 1.0f : 0.0f;
		f32 texel_u = 1.0f / (f32)texture->width;
		f32 texel_v = 1.0f / (f32)texture->height;
		cb.uv[0] = (f32)cell.x * texel_u;
		cb.uv[1] = (f32)cell.y * texel_v;
		cb.uv[2] = (f32)(cell.x + cell.width) * texel_u;
		cb.uv[3] = (f32)(cell.y + cell.height) * texel_v;
		cb.uv_limits[0] = cb.uv[0] + texel_u * 0.5f;
		cb.uv_limits[1] = cb.uv[1] + texel_v * 0.5f;
		cb.uv_limits[2] = cb.uv[2] - texel_u * 0.5f;
		cb.uv_limits[3] = cb.uv[3] - texel_v * 0.5f;

		id<MTLRenderCommandEncoder> encoder = RendererEncoder(renderer);
		[encoder setRenderPipelineState:renderer->pipelines[pipeline]];
		[encoder setDepthStencilState:renderer->depth_states[RendererDepthState_Default]]; // depth test + depth write
		[encoder setVertexBytes:&cb length:sizeof(cb) atIndex:1];
		[encoder setFragmentTexture:texture->texture atIndex:0];
		RendererBindSceneResources(renderer, encoder);
		if(b_ids)
		{
			constant_buffer_id id = {};
			id.entity_id = sprite->entity_id;
			[encoder setFragmentBytes:&id length:sizeof(id) atIndex:2];
		}

		[encoder drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:enum_billboard_corner_num];
		RendererCountDraw(renderer, enum_billboard_corner_num - 2);
	}
}

/** Debug shapes of this frame (debug_draw.h), on top of everything: no depth test, so a gizmo is never hidden behind a crate.
 * Inside the MSAA image, so their edges are smoothed like the rest of the scene.
 * b_ids: ID buffer pass, shapes write their pick id (0 = not pickable, discarded), no blending. */
internal_f void
RenderDebugDraw(renderer_t *renderer, frame_data_t *frame, b32 b_ids)
{
	TRACE(RenderDebugDraw);
	debug_draw_list_t *list = &frame->debug_draw;
	u32 pipeline = b_ids ? RendererPipeline_DebugIds : RendererPipeline_DebugScreen;
	if((list->vertex_count == 0) || !renderer->pipelines[pipeline])
	{
		return;
	}
	TRACE_GPU(Debug shapes);

	id<MTLBuffer> vertices = renderer->debug_vertex_buffers[renderer->frame_slot];
	if(!renderer->b_debug_vertices_written)
	{
		bytes_copy([vertices contents], list->vertices, sizeof(debug_vertex_t) * list->vertex_count);
		renderer->b_debug_vertices_written = true;
	}

	f32 aspect = (f32)renderer->backbuffer_width / (f32)renderer->backbuffer_height;
	mat4_t view_projection;
	CameraComputeViewProjection(&frame->camera, aspect, &view_projection);
	constant_buffer_debug_draw cb = {};
	bytes_copy(cb.view_projection, view_projection.d, sizeof(view_projection.d));

	id<MTLRenderCommandEncoder> encoder = RendererEncoder(renderer);
	[encoder setRenderPipelineState:renderer->pipelines[pipeline]]; // integers cannot be blended: the id one does not
	[encoder setDepthStencilState:renderer->depth_states[RendererDepthState_None]];
	[encoder setVertexBuffer:vertices offset:0 atIndex:0];
	[encoder setVertexBytes:&cb length:sizeof(cb) atIndex:1];
	[encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:list->vertex_count];
	RendererCountDraw(renderer, list->vertex_count / 3);
}

/** What the game painted on the world this frame (frame_data_t::world_overlay): the debug shapes' shaders, in the scene's pass with
 * its depth, tested and not written. Drawn after the meshes and sprites, so whoever stands on a tile is in front of it (a sprite's
 * depth is pulled toward the camera) and a crate hides what is behind it; with alpha, the floor shows through. Not in the ID image:
 * it is not pickable. */
internal_f void
RenderWorldOverlay(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(RenderWorldOverlay);
	debug_draw_list_t *list = &frame->world_overlay;
	if((list->vertex_count == 0) || !renderer->pipelines[RendererPipeline_WorldOverlay])
	{
		return;
	}
	TRACE_GPU(World overlay);

	id<MTLBuffer> vertices = renderer->overlay_vertex_buffers[renderer->frame_slot];
	bytes_copy([vertices contents], list->vertices, sizeof(debug_vertex_t) * list->vertex_count);

	f32 aspect = (f32)renderer->backbuffer_width / (f32)renderer->backbuffer_height;
	mat4_t view_projection;
	CameraComputeViewProjection(&frame->camera, aspect, &view_projection);
	constant_buffer_debug_draw cb = {};
	bytes_copy(cb.view_projection, view_projection.d, sizeof(view_projection.d));

	id<MTLRenderCommandEncoder> encoder = RendererEncoder(renderer);
	[encoder setRenderPipelineState:renderer->pipelines[RendererPipeline_WorldOverlay]];
	[encoder setDepthStencilState:renderer->depth_states[RendererDepthState_WireframeOverlay]]; // nearer or equal, not written
	[encoder setVertexBuffer:vertices offset:0 atIndex:0];
	[encoder setVertexBytes:&cb length:sizeof(cb) atIndex:1];
	[encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:list->vertex_count];
	RendererCountDraw(renderer, list->vertex_count / 3);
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
	TRACE(RendererReadPicks);
	u32 completed = PlatformLoadAcquire(&renderer->completed_serial);
	for(u32 step = 0;
		step < RENDERER_PICK_SLOTS;
		++step)
	{
		renderer_pick_slot_t *slot = &renderer->pick_slots[(renderer->pick_next_slot + step) % RENDERER_PICK_SLOTS];
		if(!slot->b_pending)
		{
			continue;
		}
		if(slot->serial > completed)
		{
			// Not ready, and the newer ones are not either (the GPU works in order).
			return;
		}
		slot->b_pending = false;
		u32 entity_id = *(u32*)[slot->buffer contents];
		RendererPublishPick(renderer, slot->frame_number, entity_id);
	}
}

/** The ID image is drawn only when something uses it this frame: a pick, the selection outline or the ID view. */
internal_f b32
RendererFrameNeedsIds(renderer_t *renderer, frame_data_t *frame)
{
	if(!renderer->id_texture || !renderer->pipelines[RendererPipeline_MeshIds])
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
	// 0 everywhere = nothing.
	renderer_pass_t pass = {};
	pass.color = renderer->id_texture;
	pass.depth = renderer->id_depth_buffer;
	pass.b_clear_color = true;
	pass.b_clear_depth = true;
	RendererBeginPass(renderer, &pass);
	RendererEncoder(renderer); // cleared even with nothing in it

	RenderMeshes(renderer, &frame->camera, DrawPass_Ids, frame->isolated_entity_id);
	RenderSprites(renderer, frame, DrawPass_Ids, frame->isolated_entity_id);
}

/** Render thread: the selected entity alone into the selection depth buffer, depth only (the pixel shaders run just for the
 * sprites' alpha cut, their output goes nowhere). */
internal_f void
RenderSelectionDepth(renderer_t *renderer, frame_data_t *frame)
{
	renderer_pass_t pass = {};
	pass.depth = renderer->selection_depth_buffer;
	pass.b_clear_depth = true;
	RendererBeginPass(renderer, &pass);
	RendererEncoder(renderer);

	RenderMeshes(renderer, &frame->camera, DrawPass_Ids, frame->selected_entity_id);
	RenderSprites(renderer, frame, DrawPass_Ids, frame->selected_entity_id);
}

/** Render thread: the pickable debug shapes (gizmo) on top of the ID image, then the requested pixel is copied to the next
 * free slot. */
internal_f void
RenderIdShapesAndPick(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(RenderIdShapesAndPick);
	TRACE_GPU(Entity ids of shapes);
	renderer_pass_t pass = {};
	pass.color = renderer->id_texture;
	pass.depth = renderer->id_depth_buffer;
	RendererBeginPass(renderer, &pass);
	RenderDebugDraw(renderer, frame, true);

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
	if(!slot->buffer || slot->b_pending)
	{
		return;
	}

	// The requested pixel only: 4 bytes to bring back to the CPU, not the whole image.
	id<MTLBlitCommandEncoder> blit = RendererBlitEncoder(renderer);
	[blit copyFromTexture:renderer->id_texture
	          sourceSlice:0
	          sourceLevel:0
	         sourceOrigin:MTLOriginMake((NSUInteger)pick->x, (NSUInteger)pick->y, 0)
	           sourceSize:MTLSizeMake(1, 1, 1)
	             toBuffer:slot->buffer
	    destinationOffset:0
	destinationBytesPerRow:sizeof(u32)
	destinationBytesPerImage:sizeof(u32)];
	[blit endEncoding];

	slot->frame_number = frame->frame_number;
	slot->serial = renderer->frame_serial + 1; // the frame being recorded: its command buffer is sent at its end
	slot->b_pending = true;
	renderer->pick_next_slot = (renderer->pick_next_slot + 1) % RENDERER_PICK_SLOTS;
}

/** Render thread: orange line around the outside of the selected entity, where it is not behind something else
 * (outline_ps.metal). Needs the ID pass drawn (its depth = what is visible). */
internal_f void
RenderSelectionOutline(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(RenderSelectionOutline);
	if((frame->selected_entity_id == ENTITY_ID_NONE) || !renderer->pipelines[RendererPipeline_OutlineOverScene] ||
	   !renderer->pipelines[RendererPipeline_MeshDepth])
	{
		return;
	}
	TRACE_GPU(Selection outline);

	RenderSelectionDepth(renderer, frame);

	// Tolerance from pixels to depth units: the orthographic depth is (distance - near) / (far - near).
	camera_t *camera = &frame->camera;
	f32 tolerance_world = RENDERER_SELECTION_OUTLINE_DEPTH_TOLERANCE_PIXELS *
		CameraWorldUnitsPerPixel(camera, renderer->backbuffer_height);

	constant_buffer_outline cb = {};
	debug_color_t color = RENDERER_SELECTION_OUTLINE_COLOR;
	cb.radius = RENDERER_SELECTION_OUTLINE_RADIUS;
	cb.depth_tolerance = tolerance_world / (camera->far_z - camera->near_z);
	cb.width = renderer->backbuffer_width;
	cb.height = renderer->backbuffer_height;
	for(u32 channel = 0;
		channel < 4;
		++channel)
	{
		cb.color[channel] = (f32)((color >> (channel * 8)) & 0xFF) / 255.0f;
	}

	RendererBeginOverScene(renderer);
	id<MTLRenderCommandEncoder> encoder = RendererEncoder(renderer);
	[encoder setFragmentTexture:renderer->selection_depth_buffer atIndex:0];
	[encoder setFragmentTexture:renderer->id_depth_buffer atIndex:1];
	[encoder setFragmentBytes:&cb length:sizeof(cb) atIndex:0];
	RendererDrawFullscreen(renderer, RendererPipeline_OutlineOverScene);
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
		b_wet = proxy->b_in_use && (proxy->wetness > 0.0f);
	}
	for(u32 idx = 0;
		(idx < g_scene->current_addon_proxies) && !b_wet;
		++idx)
	{
		addon_proxy_t *addon = &g_scene->addon_proxies[idx];
		b_wet = addon->b_in_use && AddonEffectDesc(addon->effect)->b_reflects;
	}
	if(!b_wet || (frame->isolated_entity_id != ENTITY_ID_NONE))
	{
		return;
	}

	TRACE_GPU(Reflection);
	renderer_pass_t pass = {};
	pass.color = renderer->reflection;
	pass.depth = renderer->reflection_depth;
	pass.b_clear_color = true;
	pass.clear_color[3] = 1.0f;
	pass.b_clear_depth = true;
	RendererBeginPass(renderer, &pass);
	RendererEncoder(renderer);

	// As the scene: the same shaders and the same lights, seen from under the ground.
	camera_t reflected = CameraReflected(&frame->camera);
	RendererSetLighting(renderer, frame, &reflected);
	RenderMeshes(renderer, &frame->camera, DrawPass_Reflection, ENTITY_ID_NONE);
	RenderSprites(renderer, frame, DrawPass_Reflection, ENTITY_ID_NONE);

	id<MTLBlitCommandEncoder> blit = RendererBlitEncoder(renderer);
	[blit generateMipmapsForTexture:renderer->reflection];
	[blit endEncoding];
	renderer->b_reflection = true;
}

global_f void
RendererUpdate(engine_shared_data_t *engine_data)
{
	@autoreleasepool
	{
		renderer_t *renderer = &g_renderer;

		// A frame waits until the GPU has finished the one that used the same copies of the per frame buffers.
		{
			TRACE_WAIT(WaitForGPU);
			f64 wait_begin = PlatformNow();
			dispatch_semaphore_wait(renderer->frames_semaphore, DISPATCH_TIME_FOREVER);
			renderer->frame_wait_ms = (f32)(PlatformNow() - wait_begin);
		}
		renderer->frame_slot = (renderer->frame_slot + 1) % RENDERER_FRAMES_IN_FLIGHT;
		renderer->b_debug_vertices_written = false;

		// Does nothing unless the window client size changed.
		u32 client_width, client_height;
		WindowGetClientSize(&g_engine->main_window, &client_width, &client_height);
		RendererResize(renderer, client_width, client_height);

		// The frame the engine thread handed over: its data stays untouched while we draw it.
		frame_pipeline_t *pipeline = g_engine->frame_pipeline;
		frame_data_t *frame = &pipeline->buffers[pipeline->render_index];

		renderer->draw_calls = 0;
		renderer->triangles = 0;
		RendererGPUTimerRead(renderer);
		RendererGPUFrameBegin(renderer, frame->frame_number);

		RendererUploadAddonMasks(renderer);
		RenderShadowMaps(renderer, frame);
		RenderReflection(renderer, frame);
		BeginFrame(renderer);
		RendererSetLighting(renderer, frame, &frame->camera);

		// The isolated view (editor): only that entity, and the grid to see it against.
		RenderMeshes(renderer, &frame->camera, DrawPass_Screen, frame->isolated_entity_id);
		RenderSprites(renderer, frame, DrawPass_Screen, frame->isolated_entity_id);
		RenderWorldOverlay(renderer, frame); // after them: it uses their depth

		// Debug overlay, drawn on top of everything (no depth test).
		if(frame->b_debug_grid || (frame->isolated_entity_id != ENTITY_ID_NONE))
		{
			f32 aspect = (f32)renderer->backbuffer_width / (f32)renderer->backbuffer_height;
			mat4_t view_projection;
			CameraComputeViewProjection(&frame->camera, aspect, &view_projection);
			RenderGrid(renderer, &frame->camera, &view_projection);
		}

		// Answers the GPU already finished: first, so their slots are free for this frame's request.
		RendererReadPicks(renderer);

		b32 b_ids = RendererFrameNeedsIds(renderer, frame);
		if(b_ids)
		{
			RenderIdScene(renderer, frame);
			RenderSelectionOutline(renderer, frame);
		}

		// The ID passes draw into their own images: back to the scene image for the debug shapes.
		RendererBeginOverScene(renderer);
		RenderDebugDraw(renderer, frame, false);

		if(b_ids)
		{
			RenderIdShapesAndPick(renderer, frame);

			// ID view: the scene image is replaced by the ID image in colours (before the resolve: screenshots show it).
			if((frame->view == RenderView_Ids) && renderer->pipelines[RendererPipeline_IdViewOverScene])
			{
				RendererBeginOverScene(renderer);
				id<MTLRenderCommandEncoder> encoder = RendererEncoder(renderer);
				[encoder setFragmentTexture:renderer->id_texture atIndex:0];
				RendererDrawFullscreen(renderer, RendererPipeline_IdViewOverScene);
			}
		}

		EndFrame(renderer, frame);
	}
}

global_f f32
RendererFrameWaitMs()
{
	return g_renderer.frame_wait_ms;
}

global_f f32
RendererGPUFrameMs()
{
	u32 us = PlatformLoadAcquire(&g_renderer.gpu_frame_us);
	return us ? ((f32)(us - 1) / 1000.0f) : -1.0f;
}
