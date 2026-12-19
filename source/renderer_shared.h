/* date = December 19th 2026 */

/* What the renderers of each platform share and is not for the rest of the engine: the data that goes to the shaders and the
 * pieces without a graphics API in them (in renderer.cpp). renderer_windows.cpp (D3D11) and renderer_linux.cpp (OpenGL) have
 * their own renderer_t, with the objects of their API, and draw the same frame in the same order. What these pieces read of it
 * has the same name in both. */

struct renderer_t;
struct renderer_gpu_frame_t;
struct renderer_gpu_timer_t;
struct gpu_mesh_t;

struct gpu_vertex_t
{
	f32 x, y, z;
	f32 r, g, b, a;
	f32 u, v;
};

/* A mesh on its way to the GPU (RendererBuildMeshGeometry). */
struct renderer_mesh_geometry_t
{
	gpu_vertex_t *verteces;
	u32 *indexes;
	u32 vertex_count;
	u32 indexes_count;
	vec3_t centre; // the sphere around it
	f32 radius;
};

/* A piece of the image, right and bottom not included. */
struct renderer_pixels_t
{
	s32 left;
	s32 top;
	s32 right;
	s32 bottom;
};

#define RENDERER_MSAA_SAMPLES 4 // of the scene image, if the GPU can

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

#define SPRITE_DEPTH_BIAS 0.05f // world units towards the camera, so the feet win against the floor

enum enum_bloom_mode // BLOOM_* in bloom_ps.hlsl
{
	BloomMode_Bright,
	BloomMode_Down,
	BloomMode_Up,
};

/* What the GPU takes (TRACE_GPU). A timestamp query is an order like a draw: when the GPU gets to it, it writes down its
 * own clock. They are read some frames later, without ever waiting for the GPU: each frame takes one of these, and with all
 * of them still waiting the frame is not measured. */
#define RENDERER_GPU_TIMER_FRAMES 8
#define RENDERER_GPU_TIMER_SCOPES 32 // TRACE_GPUs in a frame
#define RENDERER_GPU_TIMER_DEPTH  8

struct renderer_gpu_scope_times_t
{
	u32 name;
	char *text;
	u32 depth;
	u32 begin; // in renderer_gpu_frame_t::times
	u32 end;
};

/////////////////////
//// Constant buffers: the same bytes for HLSL (cbuffer) and GLSL (std140): vectors never cross a multiple of 16 bytes.

// buffer model - view - projection
struct constant_buffer_mvp
{
	float mvp[16]; // first: id_vs.hlsl only reads this one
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

/* What is painted on the mesh being drawn (data/addons.hlsli). */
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
	float corners[enum_billboard_corner_num][4]; // xyz + padding, a float4 per corner in HLSL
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

struct constant_buffer_light // light_t in triangle_ps.hlsl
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

/////////////////////
//// renderer.cpp

internal_f renderer_mesh_geometry_t
RendererBuildMeshGeometry(arena_t *temp_arena, mesh_importer_data_t *importer_data);

internal_f void
RendererCountDraw(renderer_t *renderer, u32 triangles);

internal_f void
RendererTraceCounters(renderer_t *renderer);

internal_f void
RendererSendHandleCommand(command_t command, u32 handle);

internal_f s32
RendererShadowOf(renderer_t *renderer, light_proxy_t *light);

internal_f void
RendererChooseShadowLights(renderer_t *renderer);

internal_f mat4_t
RendererShadowFaceViewProjection(light_proxy_t *light, u32 face);

internal_f b32
RendererShadowFaceSees(light_proxy_t *light, u32 face, transform_t *transform, vec3_t mesh_centre, f32 mesh_radius);

internal_f void
RendererFillLighting(renderer_t *renderer, frame_data_t *frame, camera_t *camera, constant_buffer_lighting *cb);

internal_f void
RendererFillSprite(renderer_t *renderer, frame_data_t *frame, camera_t *camera, mat4_t *view_projection, sprite_proxy_t *sprite,
                   u32 texture_width, u32 texture_height, b32 b_reflection, constant_buffer_sprite *cb);

internal_f u32
RendererFillAddons(renderer_t *renderer, u32 entity_id, constant_buffer_addons *cb);

internal_f void
RendererFillOutline(renderer_t *renderer, camera_t *camera, constant_buffer_outline *cb);

internal_f void
RendererFillGrid(camera_t *camera, mat4_t *vp, constant_buffer_grid *cb);

internal_f b32
RendererClipToPixels(renderer_t *renderer, ui_rect_t clip, renderer_pixels_t *pixels);

internal_f b32
RendererSceneIsWet();

internal_f void
RendererPublishPick(renderer_t *renderer, u32 frame_number, u32 entity_id);

internal_f void
RendererGPUFrameToTrace(renderer_gpu_timer_t *timer, renderer_gpu_frame_t *frame, u64 *times, u64 gpu_frequency);

internal_f gpu_mesh_t
RendererCreateMeshFromasset(renderer_t *r, mesh_importer_data_t *importer_data); // of each platform

internal_f u32
RendererGPUTimestamp(renderer_t *renderer, renderer_gpu_frame_t *frame); // of each platform
