/* date = December 19th 2026 */

/* renderer.h for Linux: OpenGL 4.5 over GLX (X11). The twin of renderer_windows.cpp: the same passes in the same order, with
 * the same data (renderer_shared.h) and the shaders of data/glsl, each one the twin of the .hlsl with its name.
 *
 * What is different in OpenGL, and how it is made the same here:
 * - Its images begin at the bottom row and its depth goes from -1 to 1. glClipControl (RendererInitState) turns both into
 *   D3D's: in every image of ours row 0 is the top one, and the matrices of the engine work as they are. The window itself
 *   cannot be turned: the copy to it is the only place that knows (BlitSceneToBackBuffer).
 * - A context (what D3D11 calls device + context) is of ONE thread at a time. The engine thread makes it and lets it go at the
 *   end of RendererInitInternal; the render thread takes it with the first thing it does (RendererUseContext).
 * - A program is a vertex and a fragment shader together, and the constant buffers have the same numbers for both: each kind
 *   of buffer has a number of its own and stays there for good (enum_renderer_buffer).
 * - libGL only promises the functions of OpenGL 1.1. The rest are asked for by name (GL_FUNCTIONS). */

#include <GL/gl.h>
#include <GL/glx.h>

// The ones newer than that: their type and their name. This list is the only place where they are.
#define GL_FUNCTIONS(X) \
	X(PFNGLATTACHSHADERPROC,                      glAttachShader) \
	X(PFNGLBINDBUFFERPROC,                        glBindBuffer) \
	X(PFNGLBINDBUFFERBASEPROC,                    glBindBufferBase) \
	X(PFNGLBINDFRAMEBUFFERPROC,                   glBindFramebuffer) \
	X(PFNGLBINDSAMPLERPROC,                       glBindSampler) \
	X(PFNGLBINDTEXTUREUNITPROC,                   glBindTextureUnit) \
	X(PFNGLBINDVERTEXARRAYPROC,                   glBindVertexArray) \
	X(PFNGLBLENDFUNCSEPARATEPROC,                 glBlendFuncSeparate) \
	X(PFNGLBLITNAMEDFRAMEBUFFERPROC,              glBlitNamedFramebuffer) \
	X(PFNGLCHECKNAMEDFRAMEBUFFERSTATUSPROC,       glCheckNamedFramebufferStatus) \
	X(PFNGLCLEARNAMEDFRAMEBUFFERFVPROC,           glClearNamedFramebufferfv) \
	X(PFNGLCLEARNAMEDFRAMEBUFFERUIVPROC,          glClearNamedFramebufferuiv) \
	X(PFNGLCLIENTWAITSYNCPROC,                    glClientWaitSync) \
	X(PFNGLCLIPCONTROLPROC,                       glClipControl) \
	X(PFNGLCOMPILESHADERPROC,                     glCompileShader) \
	X(PFNGLCREATEBUFFERSPROC,                     glCreateBuffers) \
	X(PFNGLCREATEFRAMEBUFFERSPROC,                glCreateFramebuffers) \
	X(PFNGLCREATEPROGRAMPROC,                     glCreateProgram) \
	X(PFNGLCREATEQUERIESPROC,                     glCreateQueries) \
	X(PFNGLCREATESAMPLERSPROC,                    glCreateSamplers) \
	X(PFNGLCREATESHADERPROC,                      glCreateShader) \
	X(PFNGLCREATETEXTURESPROC,                    glCreateTextures) \
	X(PFNGLCREATEVERTEXARRAYSPROC,                glCreateVertexArrays) \
	X(PFNGLDEBUGMESSAGECALLBACKPROC,              glDebugMessageCallback) \
	X(PFNGLDELETEBUFFERSPROC,                     glDeleteBuffers) \
	X(PFNGLDELETEFRAMEBUFFERSPROC,                glDeleteFramebuffers) \
	X(PFNGLDELETEPROGRAMPROC,                     glDeleteProgram) \
	X(PFNGLDELETESHADERPROC,                      glDeleteShader) \
	X(PFNGLDELETESYNCPROC,                        glDeleteSync) \
	X(PFNGLENABLEVERTEXARRAYATTRIBPROC,           glEnableVertexArrayAttrib) \
	X(PFNGLFENCESYNCPROC,                         glFenceSync) \
	X(PFNGLGENERATETEXTUREMIPMAPPROC,             glGenerateTextureMipmap) \
	X(PFNGLGETNAMEDBUFFERSUBDATAPROC,             glGetNamedBufferSubData) \
	X(PFNGLGETPROGRAMINFOLOGPROC,                 glGetProgramInfoLog) \
	X(PFNGLGETPROGRAMIVPROC,                      glGetProgramiv) \
	X(PFNGLGETQUERYOBJECTUIVPROC,                 glGetQueryObjectuiv) \
	X(PFNGLGETQUERYOBJECTUI64VPROC,               glGetQueryObjectui64v) \
	X(PFNGLGETSHADERINFOLOGPROC,                  glGetShaderInfoLog) \
	X(PFNGLGETSHADERIVPROC,                       glGetShaderiv) \
	X(PFNGLGETTEXTUREIMAGEPROC,                   glGetTextureImage) \
	X(PFNGLLINKPROGRAMPROC,                       glLinkProgram) \
	X(PFNGLNAMEDBUFFERDATAPROC,                   glNamedBufferData) \
	X(PFNGLNAMEDBUFFERSTORAGEPROC,                glNamedBufferStorage) \
	X(PFNGLNAMEDFRAMEBUFFERDRAWBUFFERPROC,        glNamedFramebufferDrawBuffer) \
	X(PFNGLNAMEDFRAMEBUFFERREADBUFFERPROC,        glNamedFramebufferReadBuffer) \
	X(PFNGLNAMEDFRAMEBUFFERTEXTUREPROC,           glNamedFramebufferTexture) \
	X(PFNGLNAMEDFRAMEBUFFERTEXTURELAYERPROC,      glNamedFramebufferTextureLayer) \
	X(PFNGLQUERYCOUNTERPROC,                      glQueryCounter) \
	X(PFNGLSAMPLERPARAMETERFPROC,                 glSamplerParameterf) \
	X(PFNGLSAMPLERPARAMETERIPROC,                 glSamplerParameteri) \
	X(PFNGLSHADERSOURCEPROC,                      glShaderSource) \
	X(PFNGLTEXTURESTORAGE2DPROC,                  glTextureStorage2D) \
	X(PFNGLTEXTURESTORAGE2DMULTISAMPLEPROC,       glTextureStorage2DMultisample) \
	X(PFNGLTEXTURESTORAGE3DPROC,                  glTextureStorage3D) \
	X(PFNGLTEXTURESUBIMAGE2DPROC,                 glTextureSubImage2D) \
	X(PFNGLTEXTURESUBIMAGE3DPROC,                 glTextureSubImage3D) \
	X(PFNGLTEXTUREVIEWPROC,                       glTextureView) \
	X(PFNGLUSEPROGRAMPROC,                        glUseProgram) \
	X(PFNGLVERTEXARRAYATTRIBBINDINGPROC,          glVertexArrayAttribBinding) \
	X(PFNGLVERTEXARRAYATTRIBFORMATPROC,           glVertexArrayAttribFormat) \
	X(PFNGLVERTEXARRAYATTRIBIFORMATPROC,          glVertexArrayAttribIFormat) \
	X(PFNGLVERTEXARRAYELEMENTBUFFERPROC,          glVertexArrayElementBuffer) \
	X(PFNGLVERTEXARRAYVERTEXBUFFERPROC,           glVertexArrayVertexBuffer)

#define GL_DECLARE_FUNCTION(Type, Name) global Type Name;
GL_FUNCTIONS(GL_DECLARE_FUNCTION)

struct gl_function_desc_t
{
	char *name;
	void **function;
};

#define GL_DESCRIBE_FUNCTION(Type, Name) { #Name, (void**)&Name },
static const gl_function_desc_t k_gl_functions[] =
{
	GL_FUNCTIONS(GL_DESCRIBE_FUNCTION)
};

#define RENDERER_SHADER_PATH "../data/glsl/"
#define RENDERER_SHADER_FILES 4

/* A vertex and a fragment shader. Each one can be made of several files, one after the other: GLSL has no #include. */
enum enum_renderer_program : u8
{
	RendererProgram_Triangle,
	RendererProgram_Depth,    // meshes, only their depth: shadow maps and selection
	RendererProgram_Id,
	RendererProgram_Sprite,
	RendererProgram_SpriteId,
	RendererProgram_Debug,
	RendererProgram_DebugId,
	RendererProgram_Grid,
	RendererProgram_Blit,
	RendererProgram_Bloom,
	RendererProgram_Compose,
	RendererProgram_Outline,
	RendererProgram_IdView,
	RendererProgram_UI,

	RendererProgram_Num
};

struct renderer_program_desc_t
{
	enum_renderer_program program;
	b32 b_needed; // without it there is no image at all. Without the others, what they draw is missing
	char *vertex[RENDERER_SHADER_FILES];
	char *fragment[RENDERER_SHADER_FILES]; // none: only depth
};

static const renderer_program_desc_t k_renderer_programs[] =
{
	{ RendererProgram_Triangle, true,  { "triangle_vs.glsl" }, { "shadows.glsli", "noise.glsli", "addons.glsli", "triangle_ps.glsl" } },
	{ RendererProgram_Depth,    false, { "id_vs.glsl" },       { } },
	{ RendererProgram_Id,       false, { "id_vs.glsl" },       { "id_ps.glsl" } },
	{ RendererProgram_Sprite,   false, { "shadows.glsli", "sprite_vs.glsl" }, { "sprite_ps.glsl" } },
	{ RendererProgram_SpriteId, false, { "shadows.glsli", "sprite_vs.glsl" }, { "sprite_id_ps.glsl" } },
	{ RendererProgram_Debug,    false, { "debug_vs.glsl" },    { "debug_ps.glsl" } },
	{ RendererProgram_DebugId,  false, { "debug_vs.glsl" },    { "debug_id_ps.glsl" } },
	{ RendererProgram_Grid,     false, { "grid_vs.glsl" },     { "grid_ps.glsl" } },
	{ RendererProgram_Blit,     true,  { "blit_vs.glsl" },     { "blit_ps.glsl" } },
	{ RendererProgram_Bloom,    true,  { "blit_vs.glsl" },     { "bloom_ps.glsl" } },
	{ RendererProgram_Compose,  true,  { "blit_vs.glsl" },     { "compose_ps.glsl" } },
	{ RendererProgram_Outline,  false, { "blit_vs.glsl" },     { "outline_ps.glsl" } },
	{ RendererProgram_IdView,   false, { "blit_vs.glsl" },     { "id_view_ps.glsl" } },
	{ RendererProgram_UI,       false, { "ui_vs.glsl" },       { "ui_ps.glsl" } },
};
static_assert((ArrayCount(k_renderer_programs)) == RendererProgram_Num, "One entry per program, in enum order");

/* The constant buffers. The number is the `binding` of the shaders. */
enum enum_renderer_buffer : u8
{
	RendererBuffer_MVP,
	RendererBuffer_Debug,
	RendererBuffer_Id,
	RendererBuffer_Lighting,
	RendererBuffer_Addons,
	RendererBuffer_Sprite,
	RendererBuffer_Bloom,
	RendererBuffer_DebugDraw,
	RendererBuffer_UI,
	RendererBuffer_Outline,
	RendererBuffer_Grid,

	RendererBuffer_Num
};

struct renderer_buffer_desc_t
{
	enum_renderer_buffer buffer;
	u32 size;
};

static const renderer_buffer_desc_t k_renderer_buffers[] =
{
	{ RendererBuffer_MVP,       sizeof(constant_buffer_mvp)        },
	{ RendererBuffer_Debug,     sizeof(constant_buffer_debug)      },
	{ RendererBuffer_Id,        sizeof(constant_buffer_id)         },
	{ RendererBuffer_Lighting,  sizeof(constant_buffer_lighting)   },
	{ RendererBuffer_Addons,    sizeof(constant_buffer_addons)     },
	{ RendererBuffer_Sprite,    sizeof(constant_buffer_sprite)     },
	{ RendererBuffer_Bloom,     sizeof(constant_buffer_bloom)      },
	{ RendererBuffer_DebugDraw, sizeof(constant_buffer_debug_draw) },
	{ RendererBuffer_UI,        sizeof(constant_buffer_ui)         },
	{ RendererBuffer_Outline,   sizeof(constant_buffer_outline)    },
	{ RendererBuffer_Grid,      sizeof(constant_buffer_grid)       },
};
static_assert((ArrayCount(k_renderer_buffers)) == RendererBuffer_Num, "One entry per buffer, in enum order");

/* Where the shaders look for each image (their `binding`), the registers t0, t1... of the .hlsl. */
#define RENDERER_UNIT_TEXTURE    0
#define RENDERER_UNIT_SECOND     1 // the reflection, the glow, the depth of the scene
#define RENDERER_UNIT_SHADOWS    3
#define RENDERER_UNIT_ADDONS     4

/* How a shader reads a texture between its texels. Why each one, in RenderInitWindows (renderer_windows.cpp). */
enum enum_renderer_sampler : u8
{
	RendererSampler_World,       // linear + mipmaps + anisotropic, repeats: 3D world textures
	RendererSampler_Sprite,      // point, always the full size one: pixel art, the UI and the copies
	RendererSampler_LinearClamp, // the glow, the reflection and the masks of the addons
	RendererSampler_Shadow,      // compares with the 4 texels around and gives the average

	RendererSampler_Num
};

enum enum_renderer_depth : u8
{
	RendererDepth_Solid, // nearer than what is there, and it writes
	RendererDepth_Over,  // at least as near as what is there, without writing: the wireframe over its mesh
	RendererDepth_None
};

enum enum_renderer_blend : u8
{
	RendererBlend_None,
	RendererBlend_Alpha,
	RendererBlend_Add
};

/* An image that is drawn into, with the framebuffer it is drawn through (D3D11's render target view). */
struct renderer_target_t
{
	GLuint texture;
	GLuint framebuffer;
	u32 width;
	u32 height;
};

// The geometry of a mesh, once in GPU memory however many proxies draw it.
struct gpu_mesh_t
{
	GLuint vertex_buffer;
	GLuint index_buffer;

	u32 vertex_count;
	u32 indexes_count;

	// The sphere around it (its own units): what cannot be seen from a light is not drawn in its shadows.
	vec3_t centre;
	f32 radius;
};

struct gpu_texture_t
{
	GLuint texture; // 0 if the file could not be loaded: sprites are not drawn, meshes are black
	u32 width;
	u32 height;
};

// The GPU runs some frames behind: one slot more than that keeps a request going every frame while the older ones finish.
#define RENDERER_PICK_SLOTS 4

struct renderer_pick_slot_t
{
	GLuint buffer;     // the GPU copies the pixel here: 4 bytes the CPU can read
	GLsync copied;     // says when the GPU got past that copy
	u32 frame_number;  // the request it holds
	b32 b_pending;     // copied, not read yet
};

struct renderer_gpu_frame_t
{
	GLuint times[(RENDERER_GPU_TIMER_SCOPES + 1) * 2]; // queries: two for each scope, and two for the frame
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

/* What each thing is for: renderer_t in renderer_windows.cpp. Here, what is of OpenGL. */
struct renderer_t
{
	arena_t *memory;

	GLXContext context; // 0: there is no renderer, and nothing here does anything

	GLuint programs[RendererProgram_Num]; // 0: it could not be made
	GLuint buffers[RendererBuffer_Num];
	GLuint samplers[RendererSampler_Num];

	// How the vertices are laid out in their buffer (D3D11's input layout). OpenGL wants one also to draw without vertices.
	GLuint mesh_layout;
	GLuint debug_layout;
	GLuint ui_layout;
	GLuint no_layout;

	/* The images of the size of the window, made again when it changes. */
	u32               msaa_samples;       // 4, or 1 if the GPU does not support it
	renderer_target_t scene_msaa;         // multisampled, HDR: the scene is drawn here
	GLuint            depth_buffer;       // multisampled too
	renderer_target_t scene_hdr;          // 1 sample per pixel: the resolve writes it, bloom and compose read it
	renderer_target_t scene_resolved;     // the finished image, 0..1, sRGB: compose and the UI write it
	GLuint            scene_resolved_bytes; // the same memory, seen as plain bytes: the copy to the window and the screenshot
	renderer_target_t bloom[RENDERER_BLOOM_LEVELS];
	renderer_target_t reflection;         // with mipmaps
	GLuint            reflection_depth;
	renderer_target_t id_image;           // an entity id per pixel, 1 sample
	GLuint            id_depth;           // what is visible at each pixel: the outline reads it
	renderer_target_t selection_depth;    // the selected entity alone, only its depth
	u32               reflection_width;
	u32               reflection_height;
	b32               b_reflection;       // there is one this frame

	/* Shadows: MAX_SHADOW_LIGHTS cubes of 6 depth images, one for each light that casts them. */
	GLuint         shadow_maps;           // 0: no light casts them
	GLuint         shadow_framebuffers[MAX_SHADOW_LIGHTS * LIGHT_SHADOW_FACES];
	light_proxy_t *shadow_lights[MAX_SHADOW_LIGHTS]; // whose is each cube, this frame
	u32            shadow_light_count;
	b32            b_shadow_lights_full;  // already in the log

	/* What is painted on the level: an image per shape, one byte per point. */
	GLuint addon_masks;
	f32    addon_half_size[ADDON_SHAPES_MAX + 1]; // by handle: what each one covers, 0 = not here yet

	b32                   screenshot_pending;  // render thread only (set by the mailbox command)
	screenshot_callback_t screenshot_callback;
	void                 *screenshot_user_data;

	// Size of the images above (= window client area). Only the render thread touches it after init.
	u32 backbuffer_width;
	u32 backbuffer_height;

	// What the asset manager has loaded, by its handles (0 = none: an empty mesh, no texture).
	gpu_mesh_t    meshes[ASSET_MANAGER_MAX_MESHES];
	gpu_texture_t textures[ASSET_MANAGER_MAX_TEXTURES];

	// Rewritten every frame.
	GLuint debug_vertex_buffer;
	GLuint ui_vertex_buffer;
	GLuint ui_atlas; // 0: no UI is drawn

	renderer_pick_slot_t pick_slots[RENDERER_PICK_SLOTS];
	u32 pick_next_slot;           // the slot the next request uses = the oldest one (requests go round in order)
	u32 pick_last_frame;          // frame number of the last published answer
	volatile s64 pick_result;     // (frame_number << 32) | entity_id, 0 = no answer yet. Written by the render thread.

	renderer_gpu_timer_t gpu_timer;

	// Of the frame being drawn, for the telemetry.
	u32 draw_calls;
	u32 triangles;
};

global renderer_t g_renderer;

/////////////////////
//// The context

/** The thread that calls this is the one that draws from now on. False: there is no renderer. Everything that runs in the render
 * thread and talks to OpenGL goes through here first. */
internal_f b32
RendererUseContext(renderer_t *renderer)
{
	if(!renderer->context)
	{
		return false;
	}
	if(glXGetCurrentContext() != renderer->context)
	{
		return glXMakeCurrent(g_x11.display, g_x11.window, renderer->context);
	}
	return true;
}

internal_f b32
RendererTextHas(char *text, char *piece)
{
	u32 length = cstr_size(piece);
	for(char *at = text;
		at && *at;
		++at)
	{
		u32 same = 0;
		while((same < length) && (at[same] == piece[same]))
		{
			++same;
		}
		if(same == length)
		{
			return true;
		}
	}
	return false;
}

/** What the driver has to say, only in debug. It can call from a thread of its own. */
internal_f void APIENTRY
RendererDebugMessage(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar *message, const void *user_data)
{
	if(severity == GL_DEBUG_SEVERITY_NOTIFICATION)
	{
		return; // "this buffer will be in video memory"
	}
	b32 b_error = (type == GL_DEBUG_TYPE_ERROR) || (type == GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR);
	LogWrite(LogRenderer, b_error ? LogVerbosity_Error : LogVerbosity_Warning, "OpenGL: %s", (char*)message);
}

struct renderer_device_desc_t
{
	char *name; // --device value
	b32 b_software;
};

/* The names are the ones of Windows, where WARP is D3D11 in software. Here it is llvmpipe, Mesa's OpenGL in the CPU: slow, but the
 * same image on every PC. Keep the names in sync with the "device" choices in k_command_line_options. */
static const renderer_device_desc_t k_renderer_devices[] =
{
	{ "hardware", false },
	{ "warp",     true  },
};

internal_f b32
RendererWantsSoftware()
{
	char *device = CommandLineGet("device");
	for(u32 idx = 0;
		idx < ArrayCount(k_renderer_devices);
		++idx)
	{
		if(cstr_compare(k_renderer_devices[idx].name, device))
		{
			return k_renderer_devices[idx].b_software;
		}
	}
	LOG(LogRenderer, Warning, "Unknown device %s, using the GPU", device);
	return false;
}

/** OpenGL 4.5 on the window, current in this thread. */
internal_f b32
RendererCreateContext(renderer_t *renderer)
{
	Display *display = g_x11.display;
	if(!display || !g_x11.window)
	{
		LOG(LogRenderer, Error, "There is no window to draw in");
		return false;
	}

	b32 b_software = RendererWantsSoftware();
	if(b_software)
	{
		// Read by libGL (which driver) and by Mesa (with the CPU) when they are used for the first time, that is now.
		setenv("__GLX_VENDOR_LIBRARY_NAME", "mesa", 1);
		setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
		setenv("GALLIUM_DRIVER", "llvmpipe", 1);
	}

	// A format of the screen that OpenGL can draw in: of those, one that the window already has (its "visual"). No depth, no
	// MSAA: the window only gets a copy. They come sorted, the ones without extras first.
	XWindowAttributes window = {};
	XGetWindowAttributes(display, g_x11.window, &window);
	int wanted[] =
	{
		GLX_X_RENDERABLE, True,
		GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT,
		GLX_RENDER_TYPE, GLX_RGBA_BIT,
		GLX_DOUBLEBUFFER, True,
		GLX_RED_SIZE, 8,
		GLX_GREEN_SIZE, 8,
		GLX_BLUE_SIZE, 8,
		None
	};
	int config_count = 0;
	GLXFBConfig *configs = glXChooseFBConfig(display, DefaultScreen(display), wanted, &config_count);
	GLXFBConfig config = 0;
	for(int idx = 0;
		!config && (idx < config_count);
		++idx)
	{
		int visual = 0;
		glXGetFBConfigAttrib(display, configs[idx], GLX_VISUAL_ID, &visual);
		if(window.visual && ((VisualID)visual == XVisualIDFromVisual(window.visual)))
		{
			config = configs[idx];
		}
	}
	if(configs)
	{
		XFree(configs);
	}
	if(!config)
	{
		LOG(LogRenderer, Error, "OpenGL cannot draw in the windows of this screen (%i formats, none of them theirs)", config_count);
		return false;
	}

	PFNGLXCREATECONTEXTATTRIBSARBPROC create_context =
		(PFNGLXCREATECONTEXTATTRIBSARBPROC)glXGetProcAddressARB((GLubyte*)"glXCreateContextAttribsARB");
	char *extensions = (char*)glXQueryExtensionsString(display, DefaultScreen(display));
	if(!create_context || !RendererTextHas(extensions, "GLX_ARB_create_context_profile"))
	{
		LOG(LogRenderer, Error, "This driver is older than OpenGL 4.5");
		return false;
	}
	int attributes[] =
	{
		GLX_CONTEXT_MAJOR_VERSION_ARB, 4,
		GLX_CONTEXT_MINOR_VERSION_ARB, 5,
		GLX_CONTEXT_PROFILE_MASK_ARB, GLX_CONTEXT_CORE_PROFILE_BIT_ARB,
		GLX_CONTEXT_FLAGS_ARB, BUILD_RELEASE ? 0 : GLX_CONTEXT_DEBUG_BIT_ARB,
		None
	};
	renderer->context = create_context(display, config, 0, True, attributes);
	if(!renderer->context || !glXMakeCurrent(display, g_x11.window, renderer->context))
	{
		LOG(LogRenderer, Error, "OpenGL 4.5 could not be started: the driver is too old, or there is none");
		return false;
	}

	for(u32 idx = 0;
		idx < ArrayCount(k_gl_functions);
		++idx)
	{
		*k_gl_functions[idx].function = (void*)glXGetProcAddressARB((GLubyte*)k_gl_functions[idx].name);
		if(!*k_gl_functions[idx].function)
		{
			LOG(LogRenderer, Error, "This driver does not have %s", k_gl_functions[idx].name);
			return false;
		}
	}

	char *device = (char*)glGetString(GL_RENDERER);
	LOG(LogRenderer, Log, "OpenGL %s on %s", (char*)glGetString(GL_VERSION), device);
	b32 b_is_software = RendererTextHas(device, "llvmpipe");
	if(b_software && !b_is_software)
	{
		LOG(LogRenderer, Error, "--device warp needs llvmpipe (Mesa's OpenGL in software), and it is not installed");
		return false;
	}
	if(!b_software && b_is_software)
	{
		LOG(LogRenderer, Warning, "There is no driver for the GPU: the CPU draws, slowly");
	}

	if(!BUILD_RELEASE)
	{
		glEnable(GL_DEBUG_OUTPUT);
		glDebugMessageCallback(RendererDebugMessage, 0);
	}

	// Present waits for the screen (vsync), as on Windows. With neither of the two the engine goes at its own top, MAX_FPS.
	if(RendererTextHas(extensions, "GLX_EXT_swap_control"))
	{
		PFNGLXSWAPINTERVALEXTPROC swap_interval = (PFNGLXSWAPINTERVALEXTPROC)glXGetProcAddressARB((GLubyte*)"glXSwapIntervalEXT");
		swap_interval(display, g_x11.window, 1);
	}
	else if(RendererTextHas(extensions, "GLX_MESA_swap_control"))
	{
		PFNGLXSWAPINTERVALMESAPROC swap_interval = (PFNGLXSWAPINTERVALMESAPROC)glXGetProcAddressARB((GLubyte*)"glXSwapIntervalMESA");
		swap_interval(1);
	}
	return true;
}

/////////////////////
//// Shaders

/** One of the two shaders of a program, 0 if it does not compile (the log says why, as file:line). */
internal_f GLuint
RendererCompileShader(arena_t *arena, GLenum type, char **files)
{
	SCRATCH_ARENA(arena);
	GLchar *texts[RENDERER_SHADER_FILES + 1] = { "#version 450 core\n" }; // it has to be the first line of all
	GLint lengths[RENDERER_SHADER_FILES + 1] = { -1 };                    // up to its 0
	u32 count = 1;
	for(u32 idx = 0;
		(idx < RENDERER_SHADER_FILES) && files[idx];
		++idx)
	{
		char path[256];
		text_format(path, sizeof(path), RENDERER_SHADER_PATH "%s", files[idx]);
		buffer_t file = {};
		if(!PlatformReadFile(temp_arena, path, &file))
		{
			LOG(LogRenderer, Error, "Shader %s could not be read", path);
			return 0;
		}
		texts[count] = (GLchar*)file.data;
		lengths[count] = (GLint)file.size;
		++count;
	}

	GLuint shader = glCreateShader(type);
	glShaderSource(shader, (GLsizei)count, texts, lengths);
	glCompileShader(shader);
	GLint b_compiled = 0;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &b_compiled);
	if(!b_compiled)
	{
		// The first number of each line of the message is the piece: 1 the first file, 2 the second...
		GLchar message[2048] = {};
		glGetShaderInfoLog(shader, sizeof(message), 0, message);
		LOG(LogRenderer, Error, "Shader %s:\n%s", files[count - 2], message);
		glDeleteShader(shader);
		return 0;
	}
	return shader;
}

/** False: one of those needed could not be made. */
internal_f b32
RendererCreatePrograms(renderer_t *renderer)
{
	b32 b_result = true;
	for(u32 idx = 0;
		idx < RendererProgram_Num;
		++idx)
	{
		renderer_program_desc_t *desc = (renderer_program_desc_t*)&k_renderer_programs[idx];
		b32 b_fragment = (desc->fragment[0] != 0);
		GLuint vertex = RendererCompileShader(renderer->memory, GL_VERTEX_SHADER, desc->vertex);
		GLuint fragment = b_fragment ? RendererCompileShader(renderer->memory, GL_FRAGMENT_SHADER, desc->fragment) : 0;
		if(vertex && (fragment || !b_fragment))
		{
			GLuint program = glCreateProgram();
			glAttachShader(program, vertex);
			if(b_fragment)
			{
				glAttachShader(program, fragment);
			}
			glLinkProgram(program);
			GLint b_linked = 0;
			glGetProgramiv(program, GL_LINK_STATUS, &b_linked);
			if(b_linked)
			{
				renderer->programs[idx] = program;
			}
			else
			{
				GLchar message[2048] = {};
				glGetProgramInfoLog(program, sizeof(message), 0, message);
				LOG(LogRenderer, Error, "Shaders %s:\n%s", desc->vertex[0], message);
				glDeleteProgram(program);
			}
		}
		glDeleteShader(vertex); // the program keeps what it needs. With 0 it does nothing
		glDeleteShader(fragment);
		b_result = b_result && (renderer->programs[idx] || !desc->b_needed);
	}
	return b_result;
}

/////////////////////
//// Images

internal_f GLuint
RendererCreateImage(GLenum format, u32 levels, u32 width, u32 height)
{
	GLuint texture = 0;
	glCreateTextures(GL_TEXTURE_2D, 1, &texture);
	glTextureStorage2D(texture, (GLsizei)levels, format, (GLsizei)width, (GLsizei)height);
	return texture;
}

internal_f GLuint
RendererCreateImageMSAA(GLenum format, u32 samples, u32 width, u32 height)
{
	GLuint texture = 0;
	glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE, 1, &texture);
	glTextureStorage2DMultisample(texture, (GLsizei)samples, format, (GLsizei)width, (GLsizei)height, GL_TRUE);
	return texture;
}

/** How many mipmaps down to 1x1. */
internal_f u32
RendererMipLevels(u32 width, u32 height)
{
	u32 size = (width > height) ? width : height;
	u32 result = 1;
	while(size > 1)
	{
		size /= 2;
		++result;
	}
	return result;
}

/** The way to draw in target->texture (0: only depth) with this depth buffer (0: none). False: the GPU cannot. */
internal_f b32
RendererCreateFramebuffer(renderer_target_t *target, GLuint depth, GLenum depth_attachment, u32 width, u32 height)
{
	target->width = width;
	target->height = height;
	glCreateFramebuffers(1, &target->framebuffer);
	if(target->texture)
	{
		glNamedFramebufferTexture(target->framebuffer, GL_COLOR_ATTACHMENT0, target->texture, 0);
	}
	else
	{
		glNamedFramebufferDrawBuffer(target->framebuffer, GL_NONE);
		glNamedFramebufferReadBuffer(target->framebuffer, GL_NONE);
	}
	if(depth)
	{
		glNamedFramebufferTexture(target->framebuffer, depth_attachment, depth, 0);
	}
	return (glCheckNamedFramebufferStatus(target->framebuffer, GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
}

internal_f void
RendererDeleteTexture(GLuint *texture)
{
	glDeleteTextures(1, texture); // with 0 it does nothing
	*texture = 0;
}

internal_f void
RendererDeleteTarget(renderer_target_t *target)
{
	RendererDeleteTexture(&target->texture);
	glDeleteFramebuffers(1, &target->framebuffer);
	*target = {};
}

/** Everything that has the size of the window (before a resize). */
internal_f void
RendererReleaseSizeDependentResources(renderer_t *renderer)
{
	RendererDeleteTarget(&renderer->scene_msaa);
	RendererDeleteTexture(&renderer->depth_buffer);
	RendererDeleteTarget(&renderer->scene_hdr);
	RendererDeleteTarget(&renderer->scene_resolved);
	RendererDeleteTexture(&renderer->scene_resolved_bytes);
	for(u32 idx = 0;
		idx < RENDERER_BLOOM_LEVELS;
		++idx)
	{
		RendererDeleteTarget(&renderer->bloom[idx]);
	}
	RendererDeleteTarget(&renderer->reflection);
	RendererDeleteTexture(&renderer->reflection_depth);
	RendererDeleteTarget(&renderer->id_image);
	RendererDeleteTexture(&renderer->id_depth);
	RendererDeleteTarget(&renderer->selection_depth);
	renderer->backbuffer_width = 0;
	renderer->backbuffer_height = 0;
}

internal_f b32
RendererCreateSizeDependentResources(renderer_t *renderer, u32 width, u32 height)
{
	// 1. The scene: multisampled, HDR (16 bit floats: how much brighter than white something is makes its glow) and its depth.
	renderer->scene_msaa.texture = RendererCreateImageMSAA(GL_RGBA16F, renderer->msaa_samples, width, height);
	renderer->depth_buffer = RendererCreateImageMSAA(GL_DEPTH24_STENCIL8, renderer->msaa_samples, width, height);
	b32 b_ok = RendererCreateFramebuffer(&renderer->scene_msaa, renderer->depth_buffer, GL_DEPTH_STENCIL_ATTACHMENT, width, height);

	// 2. Resolved (1 sample per pixel), still HDR, and the images of its glow: each half the one before.
	renderer->scene_hdr.texture = RendererCreateImage(GL_RGBA16F, 1, width, height);
	b_ok = RendererCreateFramebuffer(&renderer->scene_hdr, 0, 0, width, height) && b_ok;
	u32 bloom_width = width;
	u32 bloom_height = height;
	for(u32 idx = 0;
		idx < RENDERER_BLOOM_LEVELS;
		++idx)
	{
		bloom_width = (bloom_width > 1) ? (bloom_width / 2) : 1;
		bloom_height = (bloom_height > 1) ? (bloom_height / 2) : 1;
		renderer->bloom[idx].texture = RendererCreateImage(GL_RGBA16F, 1, bloom_width, bloom_height);
		b_ok = RendererCreateFramebuffer(&renderer->bloom[idx], 0, 0, bloom_width, bloom_height) && b_ok;
	}

	// 3. What the wet ground reflects, with all its mipmaps, and its depth.
	renderer->reflection_width = (width > RENDERER_REFLECTION_DIVISOR) ? (width / RENDERER_REFLECTION_DIVISOR) : 1;
	renderer->reflection_height = (height > RENDERER_REFLECTION_DIVISOR) ? (height / RENDERER_REFLECTION_DIVISOR) : 1;
	renderer->reflection.texture = RendererCreateImage(GL_RGBA16F, RendererMipLevels(renderer->reflection_width, renderer->reflection_height),
	                                                   renderer->reflection_width, renderer->reflection_height);
	renderer->reflection_depth = RendererCreateImage(GL_DEPTH24_STENCIL8, 1, renderer->reflection_width, renderer->reflection_height);
	b_ok = RendererCreateFramebuffer(&renderer->reflection, renderer->reflection_depth, GL_DEPTH_STENCIL_ATTACHMENT,
	                                 renderer->reflection_width, renderer->reflection_height) && b_ok;

	// 4. The finished image: what is written in it is turned into sRGB, what the monitor expects. Its other view gives those
	// bytes as they are: the window may not be able to do that conversion, and it must not be done twice.
	renderer->scene_resolved.texture = RendererCreateImage(GL_SRGB8_ALPHA8, 1, width, height);
	b_ok = RendererCreateFramebuffer(&renderer->scene_resolved, 0, 0, width, height) && b_ok;
	glGenTextures(1, &renderer->scene_resolved_bytes); // a view wants a name that has never been a texture
	glTextureView(renderer->scene_resolved_bytes, GL_TEXTURE_2D, renderer->scene_resolved.texture, GL_RGBA8, 0, 1, 0, 1);

	// 5. The entity ids and the depth of the selected one: one sample per pixel (an id cannot be averaged). The outline reads
	// their depths.
	renderer->id_image.texture = RendererCreateImage(GL_R32UI, 1, width, height);
	renderer->id_depth = RendererCreateImage(GL_DEPTH_COMPONENT32F, 1, width, height);
	b_ok = RendererCreateFramebuffer(&renderer->id_image, renderer->id_depth, GL_DEPTH_ATTACHMENT, width, height) && b_ok;
	GLuint selection_depth = RendererCreateImage(GL_DEPTH_COMPONENT32F, 1, width, height);
	b_ok = RendererCreateFramebuffer(&renderer->selection_depth, selection_depth, GL_DEPTH_ATTACHMENT, width, height) && b_ok;
	renderer->selection_depth.texture = selection_depth;

	renderer->backbuffer_width = width;
	renderer->backbuffer_height = height;
	return b_ok;
}

/** 4 if the GPU can in our formats, otherwise no MSAA. */
internal_f u32
RendererChooseMSAASamples()
{
	GLint color_samples = 0;
	GLint depth_samples = 0;
	glGetIntegerv(GL_MAX_COLOR_TEXTURE_SAMPLES, &color_samples);
	glGetIntegerv(GL_MAX_DEPTH_TEXTURE_SAMPLES, &depth_samples);
	if((color_samples >= RENDERER_MSAA_SAMPLES) && (depth_samples >= RENDERER_MSAA_SAMPLES))
	{
		return RENDERER_MSAA_SAMPLES;
	}
	LOG(LogRenderer, Warning, "MSAA x%u not supported, rendering without anti aliasing", RENDERER_MSAA_SAMPLES);
	return 1;
}

/////////////////////
//// What is made once

internal_f GLuint
RendererCreateSampler(GLenum minify, GLenum magnify, GLenum wrap)
{
	GLuint sampler = 0;
	glCreateSamplers(1, &sampler);
	glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, (GLint)minify);
	glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, (GLint)magnify);
	glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, (GLint)wrap);
	glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, (GLint)wrap);
	glSamplerParameteri(sampler, GL_TEXTURE_WRAP_R, (GLint)wrap);
	return sampler;
}

internal_f void
RendererCreateSamplers(renderer_t *renderer)
{
	GLuint world = RendererCreateSampler(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT);
	GLfloat anisotropy = 0.0f;
	glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &anisotropy); // an extension in 4.5, that every driver has
	if(anisotropy >= 1.0f)
	{
		glSamplerParameterf(world, GL_TEXTURE_MAX_ANISOTROPY, (anisotropy < 8.0f) ? anisotropy : 8.0f);
	}
	renderer->samplers[RendererSampler_World] = world;
	renderer->samplers[RendererSampler_Sprite] = RendererCreateSampler(GL_NEAREST, GL_NEAREST, GL_CLAMP_TO_EDGE);
	renderer->samplers[RendererSampler_LinearClamp] = RendererCreateSampler(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);

	GLuint shadow = RendererCreateSampler(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
	glSamplerParameteri(shadow, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
	glSamplerParameteri(shadow, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL); // lit: not further than the first thing the light sees
	renderer->samplers[RendererSampler_Shadow] = shadow;

	// The shadows and the masks always go in the same place.
	glBindSampler(RENDERER_UNIT_SHADOWS, shadow);
	glBindSampler(RENDERER_UNIT_ADDONS, renderer->samplers[RendererSampler_LinearClamp]);
	glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS); // between two faces of a cube it reads both, as D3D11 always does
}

internal_f void
RendererCreateConstantBuffers(renderer_t *renderer)
{
	glCreateBuffers(RendererBuffer_Num, renderer->buffers);
	for(u32 idx = 0;
		idx < RendererBuffer_Num;
		++idx)
	{
		glNamedBufferData(renderer->buffers[idx], k_renderer_buffers[idx].size, 0, GL_STREAM_DRAW);
		glBindBufferBase(GL_UNIFORM_BUFFER, idx, renderer->buffers[idx]);
	}
}

/** A float attribute of a layout: `count` numbers at `offset` of each vertex. */
internal_f void
RendererLayoutAttribute(GLuint layout, u32 location, u32 count, GLenum type, b32 b_normalized, u32 offset)
{
	glEnableVertexArrayAttrib(layout, location);
	glVertexArrayAttribFormat(layout, location, (GLint)count, type, b_normalized ? GL_TRUE : GL_FALSE, offset);
	glVertexArrayAttribBinding(layout, location, 0);
}

internal_f void
RendererCreateLayouts(renderer_t *renderer)
{
	glCreateVertexArrays(1, &renderer->mesh_layout);
	RendererLayoutAttribute(renderer->mesh_layout, 0, 3, GL_FLOAT, false, OFFSET_OF(gpu_vertex_t, x));
	RendererLayoutAttribute(renderer->mesh_layout, 2, 2, GL_FLOAT, false, OFFSET_OF(gpu_vertex_t, u));

	glCreateBuffers(1, &renderer->debug_vertex_buffer);
	glCreateVertexArrays(1, &renderer->debug_layout);
	RendererLayoutAttribute(renderer->debug_layout, 0, 3, GL_FLOAT, false, OFFSET_OF(debug_vertex_t, x));
	RendererLayoutAttribute(renderer->debug_layout, 1, 4, GL_UNSIGNED_BYTE, true, OFFSET_OF(debug_vertex_t, color));
	glEnableVertexArrayAttrib(renderer->debug_layout, 2);
	glVertexArrayAttribIFormat(renderer->debug_layout, 2, 1, GL_UNSIGNED_INT, OFFSET_OF(debug_vertex_t, pick_id)); // a whole number
	glVertexArrayAttribBinding(renderer->debug_layout, 2, 0);
	glVertexArrayVertexBuffer(renderer->debug_layout, 0, renderer->debug_vertex_buffer, 0, sizeof(debug_vertex_t));

	glCreateBuffers(1, &renderer->ui_vertex_buffer);
	glCreateVertexArrays(1, &renderer->ui_layout);
	RendererLayoutAttribute(renderer->ui_layout, 0, 2, GL_FLOAT, false, OFFSET_OF(ui_vertex_t, x));
	RendererLayoutAttribute(renderer->ui_layout, 1, 2, GL_FLOAT, false, OFFSET_OF(ui_vertex_t, u));
	RendererLayoutAttribute(renderer->ui_layout, 2, 4, GL_UNSIGNED_BYTE, true, OFFSET_OF(ui_vertex_t, color));
	glVertexArrayVertexBuffer(renderer->ui_layout, 0, renderer->ui_vertex_buffer, 0, sizeof(ui_vertex_t));

	glCreateVertexArrays(1, &renderer->no_layout);
}

/** The images of the shadows. On failure no light casts them. */
internal_f void
RendererCreateShadowResources(renderer_t *renderer)
{
	GLuint maps = 0;
	glCreateTextures(GL_TEXTURE_CUBE_MAP_ARRAY, 1, &maps);
	glTextureStorage3D(maps, 1, GL_DEPTH_COMPONENT16, RENDERER_SHADOW_SIZE, RENDERER_SHADOW_SIZE, // 16 bits are enough for a few meters
	                   MAX_SHADOW_LIGHTS * LIGHT_SHADOW_FACES);
	b32 b_ok = (renderer->programs[RendererProgram_Depth] != 0);
	glCreateFramebuffers(ArrayCount(renderer->shadow_framebuffers), renderer->shadow_framebuffers);
	for(u32 idx = 0;
		b_ok && (idx < (ArrayCount(renderer->shadow_framebuffers)));
		++idx)
	{
		GLuint framebuffer = renderer->shadow_framebuffers[idx];
		glNamedFramebufferTextureLayer(framebuffer, GL_DEPTH_ATTACHMENT, maps, 0, (GLint)idx);
		glNamedFramebufferDrawBuffer(framebuffer, GL_NONE);
		glNamedFramebufferReadBuffer(framebuffer, GL_NONE);
		b_ok = (glCheckNamedFramebufferStatus(framebuffer, GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
	}
	if(!b_ok)
	{
		LOG(LogRenderer, Error, "The images of the shadows could not be created: no light casts them");
		RendererDeleteTexture(&maps);
	}
	renderer->shadow_maps = maps;
}

/** The images of what is painted on the level. */
internal_f void
RendererCreateAddonResources(renderer_t *renderer)
{
	glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &renderer->addon_masks);
	glTextureStorage3D(renderer->addon_masks, 1, GL_R8, ADDON_MASK_SIZE, ADDON_MASK_SIZE, ADDON_SHAPES_MAX);
	glBindTextureUnit(RENDERER_UNIT_ADDONS, renderer->addon_masks);
}

internal_f void
RendererCreatePickResources(renderer_t *renderer)
{
	for(u32 idx = 0;
		idx < RENDERER_PICK_SLOTS;
		++idx)
	{
		renderer_pick_slot_t *slot = &renderer->pick_slots[idx];
		*slot = {};
		glCreateBuffers(1, &slot->buffer);
		glNamedBufferStorage(slot->buffer, sizeof(u32), 0, GL_CLIENT_STORAGE_BIT); // in the memory of the CPU, which reads it
	}
	renderer->pick_next_slot = 0;
	renderer->pick_last_frame = 0;
	renderer->pick_result = 0;
}

/** What is the same in every frame. */
internal_f void
RendererInitState()
{
	glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE); // row 0 at the top and depth from 0 to 1, as in D3D
	glEnable(GL_FRAMEBUFFER_SRGB);                // writing in an sRGB image converts to it
	glEnable(GL_MULTISAMPLE);
	glDisable(GL_CULL_FACE);
	glDisable(GL_DITHER);
}

/////////////////////
//// Drawing

/** The images are drawn in target from now on, all of it. */
internal_f void
RendererSetTarget(renderer_target_t *target)
{
	glBindFramebuffer(GL_FRAMEBUFFER, target->framebuffer);
	glViewport(0, 0, (GLsizei)target->width, (GLsizei)target->height);
}

internal_f void
RendererSetState(enum_renderer_depth depth, enum_renderer_blend blend, b32 b_wireframe)
{
	if(depth == RendererDepth_None)
	{
		glDisable(GL_DEPTH_TEST); // without it nothing is written in the depth either
	}
	else
	{
		glEnable(GL_DEPTH_TEST);
		glDepthFunc((depth == RendererDepth_Over) ? GL_LEQUAL : GL_LESS);
		glDepthMask((depth == RendererDepth_Over) ? GL_FALSE : GL_TRUE);
	}

	if(blend == RendererBlend_None)
	{
		glDisable(GL_BLEND);
	}
	else
	{
		glEnable(GL_BLEND);
		if(blend == RendererBlend_Alpha)
		{
			glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ZERO);
		}
		else
		{
			glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ZERO);
		}
	}
	glPolygonMode(GL_FRONT_AND_BACK, b_wireframe ? GL_LINE : GL_FILL);
}

internal_f void
RendererClearColor(GLuint framebuffer)
{
	GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	glClearNamedFramebufferfv(framebuffer, GL_COLOR, 0, black);
}

/** Everything as far as it gets. */
internal_f void
RendererClearDepth(GLuint framebuffer)
{
	GLfloat far_away = 1.0f;
	glDepthMask(GL_TRUE); // clearing obeys it
	glClearNamedFramebufferfv(framebuffer, GL_DEPTH, 0, &far_away);
}

/** New data for one of the constant buffers, for the next draws. All of it: the driver gives it a fresh piece of memory, and does
 * not wait for the draws before that still read the old one (D3D11's WRITE_DISCARD). */
internal_f void
RendererSetConstants(renderer_t *renderer, enum_renderer_buffer buffer, void *data)
{
	glNamedBufferData(renderer->buffers[buffer], k_renderer_buffers[buffer].size, data, GL_STREAM_DRAW);
}

internal_f void
RendererSetTexture(renderer_t *renderer, u32 unit, GLuint texture, enum_renderer_sampler sampler)
{
	glBindTextureUnit(unit, texture);
	glBindSampler(unit, renderer->samplers[sampler]);
}

internal_f void
RenderFullscreenTriangle(renderer_t *renderer)
{
	glBindVertexArray(renderer->no_layout);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	RendererCountDraw(renderer, 1);
}

/////////////////////
//// Screenshot

/** Render thread, after the finished image of this frame: copies it to the CPU and hands it to the callback. */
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
	image.width = renderer->backbuffer_width;
	image.height = renderer->backbuffer_height;
	u64 pixels_size = (u64)image.width * image.height * 4;

	// push_size asserts when the arena is full, check first to fail softly.
	if(temp_arena->used + pixels_size > temp_arena->size)
	{
		LOG(LogRenderer, Error, "RendererCaptureScreenshot: not enough renderer memory for a %ux%u screenshot", image.width, image.height);
		return;
	}
	image.pixels = (u8*)push_size(temp_arena, pixels_size);

	// Waits until the GPU has finished the frame. It stalls the render thread for a moment, acceptable for a screenshot, never
	// do this every frame.
	glGetTextureImage(renderer->scene_resolved_bytes, 0, GL_RGBA, GL_UNSIGNED_BYTE, (GLsizei)pixels_size, image.pixels);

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

/////////////////////
//// GPU times

/** All the queries at once: making them in the first frame recorded would be seen in it. */
internal_f void
RendererGPUTimerInit(renderer_t *renderer)
{
	renderer_gpu_timer_t *timer = &renderer->gpu_timer;
	*timer = {};
	for(u32 idx = 0;
		idx < RENDERER_GPU_TIMER_FRAMES;
		++idx)
	{
		renderer_gpu_frame_t *frame = &timer->frames[idx];
		glCreateQueries(GL_TIMESTAMP, ArrayCount(frame->times), frame->times);
	}
	timer->b_ready = true;
}

/** Notes the GPU's clock here. Which of the frame's times it is. */
internal_f u32
RendererGPUTimestamp(renderer_t *renderer, renderer_gpu_frame_t *frame)
{
	u32 result = frame->time_count++;
	glQueryCounter(frame->times[result], GL_TIMESTAMP);
	return result;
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
	// The GPU waits for the window to give back an image the first time something is drawn in it. Done here, the wait stays out
	// of the measure (seen on Windows). What is cleared does not matter, the copy at the end covers all of it.
	RendererClearColor(0);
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
	frame->b_pending = true;
	renderer->gpu_timer.current = 0;
}

#define RENDERER_GPU_TIMER_FREQUENCY 1000000000 // OpenGL gives nanoseconds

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

		u64 times[ArrayCount(frame->times)] = {};
		for(u32 idx = 0;
			idx < frame->time_count;
			++idx)
		{
			GLuint b_available = 0;
			glGetQueryObjectuiv(frame->times[idx], GL_QUERY_RESULT_AVAILABLE, &b_available);
			if(!b_available)
			{
				return; // not yet, and the newer ones neither: the GPU works in order
			}
			GLuint64 time = 0;
			glGetQueryObjectui64v(frame->times[idx], GL_QUERY_RESULT, &time);
			times[idx] = time;
		}
		frame->b_pending = false;
		RendererGPUFrameToTrace(timer, frame, times, RENDERER_GPU_TIMER_FREQUENCY);
	}
}

/////////////////////
//// Commands (engine thread; what is inside runs in the render thread)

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
		if(!RendererUseContext(renderer))
		{
			return;
		}
		// sRGB like every colour texture: the shader reads linear values. White stays white; alpha (the glyph coverage) is
		// never converted. Drawn 1:1 (glyphs) or as flat colour (white block): no mipmaps.
		RendererDeleteTexture(&renderer->ui_atlas);
		renderer->ui_atlas = RendererCreateImage(GL_SRGB8_ALPHA8, 1, UI_ATLAS_WIDTH, UI_ATLAS_HEIGHT);
		glTextureSubImage2D(renderer->ui_atlas, 0, 0, 0, UI_ATLAS_WIDTH, UI_ATLAS_HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, args->pixels);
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

	command_t command = [](void *data)
	{
		set_addon_mask_t *args = (set_addon_mask_t*)data;
		renderer_t *renderer = &g_renderer;
		if(RendererUseContext(renderer))
		{
			glTextureSubImage3D(renderer->addon_masks, 0, 0, 0, (GLint)args->shape - 1, ADDON_MASK_SIZE, ADDON_MASK_SIZE, 1,
			                    GL_RED, GL_UNSIGNED_BYTE, args->pixels);
			renderer->addon_half_size[args->shape] = args->half_size;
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

/** Loads a PNG into a GPU texture with all its mipmaps. Render thread only. 0 if the file cannot be loaded. */
internal_f GLuint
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
	GLint max_size = 0;
	glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_size);
	if((image.width > (u32)max_size) || (image.height > (u32)max_size))
	{
		LOG(LogRenderer, Error, "Texture %s: this GPU takes %i pixels of side at most", path, max_size);
		return 0;
	}
	*out_width = image.width;
	*out_height = image.height;

	// PNGs are painted in sRGB: with an sRGB format the GPU turns them into linear colour when sampling, and when it makes the
	// smaller copies.
	GLuint texture = RendererCreateImage(GL_SRGB8_ALPHA8, RendererMipLevels(image.width, image.height), image.width, image.height);
	glTextureSubImage2D(texture, 0, 0, 0, (GLsizei)image.width, (GLsizei)image.height, GL_RGBA, GL_UNSIGNED_BYTE, image.pixels);
	glGenerateTextureMipmap(texture);
	return texture;
}

internal_f gpu_mesh_t
RendererCreateMeshFromasset(renderer_t *r, mesh_importer_data_t *importer_data)
{
	TRACE(RendererCreateMeshFromasset);
	gpu_mesh_t result = {};
	if(!RendererUseContext(r))
	{
		return result;
	}
	SCRATCH_ARENA(r->memory)

	renderer_mesh_geometry_t geometry = RendererBuildMeshGeometry(temp_arena, importer_data);
	if(geometry.indexes_count == 0)
	{
		return result; // OpenGL does not make empty buffers
	}
	glCreateBuffers(1, &result.vertex_buffer);
	glNamedBufferStorage(result.vertex_buffer, (GLsizeiptr)(geometry.vertex_count * sizeof(gpu_vertex_t)), geometry.verteces, 0);
	glCreateBuffers(1, &result.index_buffer);
	glNamedBufferStorage(result.index_buffer, (GLsizeiptr)(geometry.indexes_count * sizeof(u32)), geometry.indexes, 0);
	result.vertex_count = geometry.vertex_count;
	result.indexes_count = geometry.indexes_count;
	result.centre = geometry.centre;
	result.radius = geometry.radius;

	LOG(LogRenderer, Verbose, "Mesh: %u vertices, %u indexes", result.vertex_count, result.indexes_count);
	return result;
}

global_f void
RendererUnloadMesh(u32 mesh)
{
	// The driver frees the memory once the GPU has finished the frames that still read it.
	command_t command = [](void *data)
	{
		gpu_mesh_t *gpu_mesh = &g_renderer.meshes[*(u32*)data];
		if(gpu_mesh->vertex_buffer && RendererUseContext(&g_renderer))
		{
			glDeleteBuffers(1, &gpu_mesh->vertex_buffer);
			glDeleteBuffers(1, &gpu_mesh->index_buffer);
		}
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
		if(gpu_texture->texture && RendererUseContext(&g_renderer))
		{
			glDeleteTextures(1, &gpu_texture->texture);
		}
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
		if(!RendererUseContext(&g_renderer))
		{
			return;
		}
		SCRATCH_ARENA(g_renderer.memory);
		gpu_texture->texture = RendererCreateTextureFromPNG(&g_renderer, temp_arena, args->file->to_cstr(),
		                                                    &gpu_texture->width, &gpu_texture->height);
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
//// Init and resize

internal_f b32
RendererInitGL(renderer_t *renderer)
{
	if(!RendererCreateContext(renderer))
	{
		return false;
	}
	RendererInitState();
	if(!RendererCreatePrograms(renderer))
	{
		LOG(LogRenderer, Error, "Without these shaders nothing can be drawn");
		return false;
	}
	RendererCreateSamplers(renderer);
	RendererCreateConstantBuffers(renderer);
	RendererCreateLayouts(renderer);
	RendererCreateShadowResources(renderer);
	RendererCreateAddonResources(renderer);
	RendererCreatePickResources(renderer);
	RendererGPUTimerInit(renderer);

	u32 width = 0;
	u32 height = 0;
	WindowGetClientSize(&g_engine->main_window, &width, &height);
	renderer->msaa_samples = RendererChooseMSAASamples();
	if(!RendererCreateSizeDependentResources(renderer, width, height))
	{
		LOG(LogRenderer, Error, "The images of the size of the window could not be created");
		return false;
	}
	return true;
}

/** Engine thread. On failure everything else goes on without an image: the render thread finds no context. */
internal_f bool
RendererInitInternal(arena_t *render_arena)
{
	renderer_t *renderer = &g_renderer;
	renderer->memory = render_arena;
	renderer->screenshot_pending = false;
	b32 b_ok = RendererInitGL(renderer);
	if(renderer->context)
	{
		glXMakeCurrent(g_x11.display, None, 0); // let go: the render thread takes it
		if(!b_ok)
		{
			glXDestroyContext(g_x11.display, renderer->context);
			renderer->context = 0;
		}
	}
	return b_ok;
}

/** Render thread: new images for a new window client size. */
internal_f void
RendererResize(renderer_t *renderer, u32 width, u32 height)
{
	TRACE(RendererResize);
	if((width == 0) || (height == 0) || ((width == renderer->backbuffer_width) && (height == renderer->backbuffer_height)))
	{
		return;
	}
	RendererReleaseSizeDependentResources(renderer);
	if(!RendererCreateSizeDependentResources(renderer, width, height))
	{
		LOG(LogRenderer, Error, "RendererResize: could not create the images of %ux%u", width, height);
	}
}

/////////////////////
//// The frame

internal_f void
RenderGPUMesh(renderer_t *renderer, gpu_mesh_t *mesh, transform_t *transform, mat4_t *projTview, b32 b_clip_under_ground)
{
	if(mesh->indexes_count == 0)
	{
		return; // it did not load
	}

	// (Column major) World = Transform * Rotation * Scale, mvp = proj * view * world
	mat4_t world_matrix;
	mat4_t mvp;
	TransformToMatrix(&world_matrix, *transform);
	Mat4Mul(&mvp, projTview, &world_matrix);

	constant_buffer_mvp cb = {};
	bytes_copy(cb.mvp, mvp.d, sizeof(mvp.d));
	bytes_copy(cb.world, world_matrix.d, sizeof(world_matrix.d));
	cb.clip_under_ground = b_clip_under_ground ? 1.0f : 0.0f;
	RendererSetConstants(renderer, RendererBuffer_MVP, &cb);

	glVertexArrayVertexBuffer(renderer->mesh_layout, 0, mesh->vertex_buffer, 0, sizeof(gpu_vertex_t));
	glVertexArrayElementBuffer(renderer->mesh_layout, mesh->index_buffer);
	glDrawElements(GL_TRIANGLES, (GLsizei)mesh->indexes_count, GL_UNSIGNED_INT, 0);
	RendererCountDraw(renderer, mesh->indexes_count / 3);
}

internal_f void
RendererSetDebugColor(renderer_t *renderer, f32 r, f32 g, f32 b, f32 a, b32 b_use, f32 emissive, f32 wetness, u32 addon_count)
{
	constant_buffer_debug cb = {};
	cb.debugColor[0] = r;
	cb.debugColor[1] = g;
	cb.debugColor[2] = b;
	cb.debugColor[3] = a;
	cb.useDebugColor = b_use ? 1 : 0;
	cb.emissive = emissive;
	cb.wetness = wetness;
	cb.addon_count = addon_count;
	RendererSetConstants(renderer, RendererBuffer_Debug, &cb);
}

/** ID buffer pass: the entity id the next draws write. */
internal_f void
RendererSetDrawEntityId(renderer_t *renderer, u32 entity_id)
{
	constant_buffer_id cb = {};
	cb.entity_id = entity_id;
	RendererSetConstants(renderer, RendererBuffer_Id, &cb);
}

/** The light of this frame, for the meshes. */
internal_f void
RendererSetLighting(renderer_t *renderer, frame_data_t *frame, camera_t *camera)
{
	TRACE(RendererSetLighting);
	constant_buffer_lighting cb = {};
	RendererFillLighting(renderer, frame, camera, &cb);
	RendererSetConstants(renderer, RendererBuffer_Lighting, &cb);
}

/** What is painted on this entity, for its next draws. Returns how many addons. */
internal_f u32
RendererSetAddons(renderer_t *renderer, u32 entity_id)
{
	constant_buffer_addons addons = {};
	u32 count = RendererFillAddons(renderer, entity_id, &addons);
	if(count > 0)
	{
		RendererSetConstants(renderer, RendererBuffer_Addons, &addons);
	}
	return count;
}

/** Draws the meshes seen from camera (the copy of this frame, never the live engine camera), in the target and with the program
 * the caller has set.
 * pass: DrawPass_Ids, every mesh writes its entity id (or only its depth) and the wireframe overlay (a look, not a shape) is
 * skipped. Same geometry and matrices as on the screen. DrawPass_Reflection: upside down, only what is over the ground.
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

	glBindVertexArray(renderer->mesh_layout);
	RendererSetState(RendererDepth_Solid, RendererBlend_None, false);
	glBindSampler(RENDERER_UNIT_TEXTURE, renderer->samplers[RendererSampler_World]);

	// In slot order (creation order while nothing is destroyed); free slots are skipped.
	for(u32 slot = 0;
		slot < g_scene->current_scene_proxies;
		++slot)
	{
		scene_proxy_t *proxy = &g_scene->scene_proxies[slot];
		if(!proxy->b_in_use || ((only_entity_id != ENTITY_ID_NONE) && (proxy->entity_id != only_entity_id)))
		{
			continue;
		}
		gpu_mesh_t *mesh = &renderer->meshes[proxy->mesh];
		transform_t transform = proxy->transform;

		if(pass == DrawPass_Ids)
		{
			// A mesh without an entity still writes depth (and 0): it hides what is behind it, it just cannot be picked.
			RendererSetDrawEntityId(renderer, proxy->entity_id);
			RenderGPUMesh(renderer, mesh, &transform, &projTview, false);
			continue;
		}

		// SOLID PASS
		glBindTextureUnit(RENDERER_UNIT_TEXTURE, renderer->textures[proxy->texture].texture);
		u32 addon_count = RendererSetAddons(renderer, proxy->entity_id);
		RendererSetDebugColor(renderer, 0, 0, 0, 0, false, proxy->emissive, renderer->b_reflection ? proxy->wetness : 0.0f, addon_count); // its texture, lit
		RenderGPUMesh(renderer, mesh, &transform, &projTview, b_reflection);

		// WIREFRAME PASS
		if(HasFlag(proxy->render_flags, RendererFlag_WireFrame) && !b_reflection)
		{
			RendererSetState(RendererDepth_Over, RendererBlend_None, true);
			RendererSetDebugColor(renderer, 0, 0, 0, 1, true, 0, 0, 0);
			RenderGPUMesh(renderer, mesh, &transform, &projTview, b_reflection);
			RendererSetState(RendererDepth_Solid, RendererBlend_None, false);
		}
	}
}

/** Draws the sprites (sprite_component_t). After the meshes, with depth test and depth write on like a solid object:
 * the alpha cut in the fragment shader means there is nothing half transparent to sort.
 * pass, only_entity_id: as in RenderMeshes. With the ids each sprite writes its own (same quad, same alpha cut). */
internal_f void
RenderSprites(renderer_t *renderer, frame_data_t *frame, enum_draw_pass pass, u32 only_entity_id)
{
	TRACE(RenderSprites);
	b32 b_ids = (pass == DrawPass_Ids);
	b32 b_reflection = (pass == DrawPass_Reflection);
	GLuint program = renderer->programs[b_ids ? RendererProgram_SpriteId : RendererProgram_Sprite];
	if(!program || (g_scene->current_sprite_proxies == 0))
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

	glUseProgram(program);
	glBindVertexArray(renderer->no_layout);
	RendererSetState(RendererDepth_Solid, RendererBlend_None, false);

	for(u32 idx = 0;
		idx < g_scene->current_sprite_proxies;
		++idx)
	{
		sprite_proxy_t *sprite = &g_scene->sprite_proxies[idx];
		gpu_texture_t *texture = &renderer->textures[sprite->texture];
		if(!sprite->b_in_use || !texture->texture ||
		   ((only_entity_id != ENTITY_ID_NONE) && (sprite->entity_id != only_entity_id)))
		{
			continue;
		}

		RendererSetTexture(renderer, RENDERER_UNIT_TEXTURE, texture->texture, RendererSampler_Sprite);
		if(b_ids)
		{
			RendererSetDrawEntityId(renderer, sprite->entity_id);
		}
		constant_buffer_sprite cb = {};
		RendererFillSprite(renderer, frame, &camera, &view_projection, sprite, texture->width, texture->height, b_reflection, &cb);
		RendererSetConstants(renderer, RendererBuffer_Sprite, &cb);

		glDrawArrays(GL_TRIANGLE_STRIP, 0, enum_billboard_corner_num);
		RendererCountDraw(renderer, enum_billboard_corner_num - 2);
	}
}

/** Render thread, before the scene: what each light with shadows sees in each direction, only the depth. The isolated view
 * (editor) has no lights, so no shadows. */
internal_f void
RenderShadowMaps(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(RenderShadowMaps);
	TRACE_GPU(Shadow maps);
	renderer->shadow_light_count = 0;
	if((frame->isolated_entity_id == ENTITY_ID_NONE) && renderer->shadow_maps)
	{
		RendererChooseShadowLights(renderer);
	}

	// They were being read until the end of the last frame: an image cannot be read and written at once.
	glBindTextureUnit(RENDERER_UNIT_SHADOWS, 0);

	if(renderer->shadow_light_count > 0)
	{
		glViewport(0, 0, RENDERER_SHADOW_SIZE, RENDERER_SHADOW_SIZE);
		glUseProgram(renderer->programs[RendererProgram_Depth]);
		glBindVertexArray(renderer->mesh_layout);
		RendererSetState(RendererDepth_Solid, RendererBlend_None, false);
	}

	for(u32 shadow = 0;
		shadow < renderer->shadow_light_count;
		++shadow)
	{
		light_proxy_t *light = renderer->shadow_lights[shadow];
		for(u32 face = 0;
			face < LIGHT_SHADOW_FACES;
			++face)
		{
			GLuint framebuffer = renderer->shadow_framebuffers[shadow * LIGHT_SHADOW_FACES + face];
			glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
			RendererClearDepth(framebuffer);
			mat4_t view_projection = RendererShadowFaceViewProjection(light, face);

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
				transform_t transform = proxy->transform;
				if(RendererShadowFaceSees(light, face, &transform, mesh->centre, mesh->radius))
				{
					RenderGPUMesh(renderer, mesh, &transform, &view_projection, false);
				}
			}
		}
	}

	glBindTextureUnit(RENDERER_UNIT_SHADOWS, renderer->shadow_maps);
}

/** Render thread, before the scene: what the wet ground reflects, if there is any (not in the isolated view: it is dry). */
internal_f void
RenderReflection(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(RenderReflection);
	renderer->b_reflection = false; // while it is drawn nothing in it is wet: it cannot read itself
	if(!RendererSceneIsWet() || (frame->isolated_entity_id != ENTITY_ID_NONE))
	{
		return;
	}

	TRACE_GPU(Reflection);
	// It was being read until the end of the last frame: an image cannot be read and written at once.
	glBindTextureUnit(RENDERER_UNIT_SECOND, 0);
	RendererSetTarget(&renderer->reflection);
	RendererClearColor(renderer->reflection.framebuffer);
	RendererClearDepth(renderer->reflection.framebuffer);

	// The same shaders and the same lights as the scene, seen from under the ground. What is under it is cut.
	glEnable(GL_CLIP_DISTANCE0);
	glUseProgram(renderer->programs[RendererProgram_Triangle]);
	camera_t reflected = CameraReflected(&frame->camera);
	RendererSetLighting(renderer, frame, &reflected);
	RenderMeshes(renderer, &frame->camera, DrawPass_Reflection, ENTITY_ID_NONE);
	RenderSprites(renderer, frame, DrawPass_Reflection, ENTITY_ID_NONE);
	glDisable(GL_CLIP_DISTANCE0);

	glGenerateTextureMipmap(renderer->reflection.texture);
	renderer->b_reflection = true;
}

internal_f void
BeginFrame(renderer_t *renderer)
{
	TRACE(BeginFrame);
	// The scene is drawn into our multisampled image, the window is only touched by the copy at the end.
	RendererSetTarget(&renderer->scene_msaa);
	RendererClearColor(renderer->scene_msaa.framebuffer);
	RendererClearDepth(renderer->scene_msaa.framebuffer);
	glUseProgram(renderer->programs[RendererProgram_Triangle]);
}

internal_f void
RenderGrid(renderer_t *renderer, camera_t *camera, mat4_t *vp)
{
	TRACE(RenderGrid);
	if(!renderer->programs[RendererProgram_Grid])
	{
		return;
	}

	TRACE_GPU(Grid);
	constant_buffer_grid cb = {};
	RendererFillGrid(camera, vp, &cb);
	RendererSetConstants(renderer, RendererBuffer_Grid, &cb);

	RendererSetState(RendererDepth_Solid, RendererBlend_Alpha, false);
	glUseProgram(renderer->programs[RendererProgram_Grid]);
	glBindVertexArray(renderer->no_layout);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	RendererCountDraw(renderer, 2);
}

/** Debug shapes of this frame (debug_draw.h), last, on top of everything: no depth test, so a gizmo is never hidden
 * behind a crate. Inside the MSAA image, so their edges are smoothed like the rest of the scene.
 * b_ids: ID buffer pass, shapes write their pick id (0 = not pickable, discarded), no blending. */
internal_f void
RenderDebugDraw(renderer_t *renderer, frame_data_t *frame, b32 b_ids)
{
	TRACE(RenderDebugDraw);
	debug_draw_list_t *list = &frame->debug_draw;
	GLuint program = renderer->programs[b_ids ? RendererProgram_DebugId : RendererProgram_Debug];
	if((list->vertex_count == 0) || !program)
	{
		return;
	}
	TRACE_GPU(Debug shapes);

	glNamedBufferData(renderer->debug_vertex_buffer, (GLsizeiptr)(sizeof(debug_vertex_t) * list->vertex_count), list->vertices, GL_STREAM_DRAW);

	f32 aspect = (f32)renderer->backbuffer_width / (f32)renderer->backbuffer_height;
	mat4_t view_projection;
	CameraComputeViewProjection(&frame->camera, aspect, &view_projection);
	constant_buffer_debug_draw cb = {};
	bytes_copy(cb.view_projection, view_projection.d, sizeof(view_projection.d));
	RendererSetConstants(renderer, RendererBuffer_DebugDraw, &cb);

	RendererSetState(RendererDepth_None, b_ids ? RendererBlend_None : RendererBlend_Alpha, false); // integers cannot be blended
	glUseProgram(program);
	glBindVertexArray(renderer->debug_layout);
	glDrawArrays(GL_TRIANGLES, 0, (GLsizei)list->vertex_count);
	RendererCountDraw(renderer, list->vertex_count / 3);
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

		GLenum state = glClientWaitSync(slot->copied, 0, 0); // 0 of time: it only asks
		if(state == GL_TIMEOUT_EXPIRED)
		{
			// Not ready, and the newer ones are not either (the GPU works in order).
			return;
		}

		slot->b_pending = false;
		glDeleteSync(slot->copied);
		slot->copied = 0;
		if(state == GL_WAIT_FAILED)
		{
			continue;
		}

		u32 entity_id = ENTITY_ID_NONE;
		glGetNamedBufferSubData(slot->buffer, 0, sizeof(entity_id), &entity_id);
		RendererPublishPick(renderer, slot->frame_number, entity_id);
	}
}

/** The ID image is drawn only when something uses it this frame: a pick, the selection outline or the ID view. */
internal_f b32
RendererFrameNeedsIds(renderer_t *renderer, frame_data_t *frame)
{
	if(!renderer->programs[RendererProgram_Id])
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
	RendererSetTarget(&renderer->id_image);
	GLuint nothing[4] = {}; // 0 everywhere
	glClearNamedFramebufferuiv(renderer->id_image.framebuffer, GL_COLOR, 0, nothing);
	RendererClearDepth(renderer->id_image.framebuffer);

	glUseProgram(renderer->programs[RendererProgram_Id]);
	RenderMeshes(renderer, &frame->camera, DrawPass_Ids, frame->isolated_entity_id);
	RenderSprites(renderer, frame, DrawPass_Ids, frame->isolated_entity_id);
}

/** Render thread: the selected entity alone into the selection depth buffer, depth only (the fragment shader of the sprites runs
 * just for their alpha cut, what it writes goes nowhere). */
internal_f void
RenderSelectionDepth(renderer_t *renderer, frame_data_t *frame)
{
	RendererSetTarget(&renderer->selection_depth);
	RendererClearDepth(renderer->selection_depth.framebuffer);
	glUseProgram(renderer->programs[RendererProgram_Depth]);
	RenderMeshes(renderer, &frame->camera, DrawPass_Ids, frame->selected_entity_id);
	RenderSprites(renderer, frame, DrawPass_Ids, frame->selected_entity_id);
}

/** Render thread: the pickable debug shapes (gizmo) on top of the ID image, then the requested pixel is copied to the next free
 * slot. */
internal_f void
RenderIdShapesAndPick(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(RenderIdShapesAndPick);
	TRACE_GPU(Entity ids of shapes);
	RendererSetTarget(&renderer->id_image);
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
	if(slot->b_pending)
	{
		return;
	}

	// The requested pixel only. With a buffer in GL_PIXEL_PACK_BUFFER it is an order for the GPU, and the CPU goes on.
	glBindBuffer(GL_PIXEL_PACK_BUFFER, slot->buffer);
	glReadPixels(pick->x, pick->y, 1, 1, GL_RED_INTEGER, GL_UNSIGNED_INT, 0);
	glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	slot->copied = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0); // sent to the GPU with the rest of the frame, by the swap

	slot->frame_number = frame->frame_number;
	slot->b_pending = true;
	renderer->pick_next_slot = (renderer->pick_next_slot + 1) % RENDERER_PICK_SLOTS;
}

/** Render thread: a fullscreen triangle into the scene image (MSAA) that reads these images. No depth, no blending: the fragment
 * shader writes or discards. */
internal_f void
RenderFullscreenOverScene(renderer_t *renderer, enum_renderer_program program, GLuint first, GLuint second)
{
	RendererSetTarget(&renderer->scene_msaa);
	RendererSetState(RendererDepth_None, RendererBlend_None, false);
	glUseProgram(renderer->programs[program]);
	RendererSetTexture(renderer, RENDERER_UNIT_TEXTURE, first, RendererSampler_Sprite);
	RendererSetTexture(renderer, RENDERER_UNIT_SECOND, second, RendererSampler_Sprite);
	RenderFullscreenTriangle(renderer);

	// These images are drawn into again (later this frame or the next): they cannot stay bound for reading.
	glBindTextureUnit(RENDERER_UNIT_TEXTURE, 0);
	glBindTextureUnit(RENDERER_UNIT_SECOND, 0);
}

/** Render thread: orange line around the outside of the selected entity, where it is not behind something else
 * (outline_ps.glsl). Needs the ID pass drawn (its depth = what is visible). */
internal_f void
RenderSelectionOutline(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(RenderSelectionOutline);
	if((frame->selected_entity_id == ENTITY_ID_NONE) || !renderer->programs[RendererProgram_Outline] ||
	   !renderer->programs[RendererProgram_Depth])
	{
		return;
	}
	TRACE_GPU(Selection outline);

	RenderSelectionDepth(renderer, frame);

	constant_buffer_outline cb = {};
	RendererFillOutline(renderer, &frame->camera, &cb);
	RendererSetConstants(renderer, RendererBuffer_Outline, &cb);
	RenderFullscreenOverScene(renderer, RendererProgram_Outline, renderer->selection_depth.texture, renderer->id_depth);
}

/** Render thread: a fullscreen triangle into `target` with a shader of the glow (bloom_ps.glsl, compose_ps.glsl), reading `source`
 * and, if there is one, `bloom`. */
internal_f void
RenderBloomPass(renderer_t *renderer, enum_renderer_program program, enum_bloom_mode mode, renderer_target_t *target,
                renderer_target_t *source, GLuint bloom)
{
	constant_buffer_bloom cb = {};
	cb.texel[0] = 1.0f / (f32)source->width;
	cb.texel[1] = 1.0f / (f32)source->height;
	cb.mode = (s32)mode;
	cb.strength = RENDERER_BLOOM_STRENGTH;
	RendererSetConstants(renderer, RendererBuffer_Bloom, &cb);

	// What was read by the pass before is written by this one: an image cannot be both at once.
	RendererSetTexture(renderer, RENDERER_UNIT_TEXTURE, source->texture, RendererSampler_LinearClamp);
	RendererSetTexture(renderer, RENDERER_UNIT_SECOND, bloom, RendererSampler_LinearClamp);
	RendererSetTarget(target);
	glUseProgram(renderer->programs[program]);
	RenderFullscreenTriangle(renderer);
}

/** Render thread: the HDR scene and its glow -> the finished image (scene_resolved). */
internal_f void
RenderBloomAndCompose(renderer_t *renderer)
{
	TRACE(RenderBloomAndCompose);
	TRACE_GPU(Bloom);
	RendererSetState(RendererDepth_None, RendererBlend_None, false);

	// Down: each level from the one before, the first from the scene.
	renderer_target_t *levels = renderer->bloom;
	RenderBloomPass(renderer, RendererProgram_Bloom, BloomMode_Bright, &levels[0], &renderer->scene_hdr, 0);
	for(u32 idx = 1;
		idx < RENDERER_BLOOM_LEVELS;
		++idx)
	{
		RenderBloomPass(renderer, RendererProgram_Bloom, BloomMode_Down, &levels[idx], &levels[idx - 1], 0);
	}

	// Up: each level added to the bigger one.
	RendererSetState(RendererDepth_None, RendererBlend_Add, false);
	for(u32 idx = RENDERER_BLOOM_LEVELS - 1;
		idx > 0;
		--idx)
	{
		RenderBloomPass(renderer, RendererProgram_Bloom, BloomMode_Up, &levels[idx - 1], &levels[idx], 0);
	}

	RendererSetState(RendererDepth_None, RendererBlend_None, false);
	RenderBloomPass(renderer, RendererProgram_Compose, BloomMode_Bright, &renderer->scene_resolved, &renderer->scene_hdr, levels[0].texture);
	glBindTextureUnit(RENDERER_UNIT_TEXTURE, 0);
	glBindTextureUnit(RENDERER_UNIT_SECOND, 0);
}

/** The UI of the frame (ui_draw.h) on top of the finished image, batch by batch with its scissor. */
internal_f void
RenderUI(renderer_t *renderer, ui_draw_list_t *list)
{
	TRACE(RenderUI);
	if((list->vertex_count == 0) || !renderer->programs[RendererProgram_UI] || !renderer->ui_atlas)
	{
		return;
	}
	TRACE_GPU(UI);

	glNamedBufferData(renderer->ui_vertex_buffer, (GLsizeiptr)(sizeof(ui_vertex_t) * list->vertex_count), list->vertices, GL_STREAM_DRAW);
	constant_buffer_ui cb = {};
	cb.screen_size[0] = (f32)renderer->backbuffer_width;
	cb.screen_size[1] = (f32)renderer->backbuffer_height;
	RendererSetConstants(renderer, RendererBuffer_UI, &cb);

	RendererSetTarget(&renderer->scene_resolved);
	RendererSetState(RendererDepth_None, RendererBlend_Alpha, false);
	glUseProgram(renderer->programs[RendererProgram_UI]);
	glBindVertexArray(renderer->ui_layout);
	glBindSampler(RENDERER_UNIT_TEXTURE, renderer->samplers[RendererSampler_Sprite]); // point: pixel art font
	glEnable(GL_SCISSOR_TEST);
	GLuint bound = 0;

	for(u32 batch_idx = 0;
		batch_idx < list->batch_count;
		++batch_idx)
	{
		ui_draw_batch_t *batch = &list->batches[batch_idx];
		renderer_pixels_t pixels;
		if((batch->vertex_count == 0) || !RendererClipToPixels(renderer, batch->clip, &pixels))
		{
			continue;
		}
		glScissor(pixels.left, pixels.top, pixels.right - pixels.left, pixels.bottom - pixels.top);

		GLuint texture = renderer->ui_atlas;
		if(batch->texture != 0)
		{
			texture = (batch->texture < ASSET_MANAGER_MAX_TEXTURES) ? renderer->textures[batch->texture].texture : 0;
		}
		if(!texture)
		{
			continue; // an image that could not be loaded (it is in the log)
		}
		if(texture != bound)
		{
			glBindTextureUnit(RENDERER_UNIT_TEXTURE, texture);
			bound = texture;
		}

		glDrawArrays(GL_TRIANGLES, (GLint)batch->first_vertex, (GLsizei)batch->vertex_count);
		RendererCountDraw(renderer, batch->vertex_count / 3);
	}

	glDisable(GL_SCISSOR_TEST); // the clears and the copies obey it too
}

/** Copies the finished image to the window. Same size: a 1:1 copy. */
internal_f void
BlitSceneToBackBuffer(renderer_t *renderer)
{
	TRACE(BlitSceneToBackBuffer);
	TRACE_GPU(Copy to window);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glViewport(0, 0, (GLsizei)renderer->backbuffer_width, (GLsizei)renderer->backbuffer_height);

	// The row 0 of a window is always the bottom one: this time with OpenGL's own way up.
	glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
	glDisable(GL_FRAMEBUFFER_SRGB); // the bytes as they are
	RendererSetState(RendererDepth_None, RendererBlend_None, false);
	glUseProgram(renderer->programs[RendererProgram_Blit]);
	RendererSetTexture(renderer, RENDERER_UNIT_TEXTURE, renderer->scene_resolved_bytes, RendererSampler_Sprite);
	RenderFullscreenTriangle(renderer);

	glBindTextureUnit(RENDERER_UNIT_TEXTURE, 0);
	glEnable(GL_FRAMEBUFFER_SRGB);
	glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE);
}

internal_f void
EndFrame(renderer_t *renderer, frame_data_t *frame)
{
	TRACE(EndFrame);
	/* Resolve: average the 4 MSAA samples of every pixel into the 1 sample HDR image, the only one shaders can read.
	 * Then its glow, and all of it into the finished image (0..1). */
	{
		TRACE_GPU(Resolve MSAA);
		GLint width = (GLint)renderer->backbuffer_width;
		GLint height = (GLint)renderer->backbuffer_height;
		glBlitNamedFramebuffer(renderer->scene_msaa.framebuffer, renderer->scene_hdr.framebuffer, 0, 0, width, height, 0, 0, width, height,
		                       GL_COLOR_BUFFER_BIT, GL_NEAREST);
	}
	RenderBloomAndCompose(renderer);

	// UI after the resolve, straight on the 1-sample image: no MSAA averaging on text, and the screenshot has it.
	RenderUI(renderer, &frame->ui_draw);

	if(renderer->screenshot_pending)
	{
		RendererCaptureScreenshot(renderer);
	}

	BlitSceneToBackBuffer(renderer);
	RendererGPUFrameEnd(renderer);
	RendererTraceCounters(renderer);
	{
		// Until the screen is ready for another image: the GPU still drawing the last ones is in here too.
		TRACE_WAIT(Present);
		glXSwapBuffers(g_x11.display, g_x11.window);
	}
}

global_f void
RendererUpdate(engine_shared_data_t *engine_data)
{
	renderer_t *renderer = &g_renderer;
	if(!RendererUseContext(renderer))
	{
		if(renderer->screenshot_pending)
		{
			// Without an image, but answered: whoever asked may be waiting for it to quit.
			renderer->screenshot_pending = false;
			image_t nothing = {};
			renderer->screenshot_callback(&nothing, renderer->screenshot_user_data);
		}
		return;
	}

	// Does nothing unless the window client size changed.
	u32 client_width = 0;
	u32 client_height = 0;
	WindowGetClientSize(&g_engine->main_window, &client_width, &client_height);
	RendererResize(renderer, client_width, client_height);

	// The frame the engine thread handed over: its data stays untouched while we draw it.
	frame_pipeline_t *pipeline = g_engine->frame_pipeline;
	frame_data_t *frame = &pipeline->buffers[pipeline->render_index];

	renderer->draw_calls = 0;
	renderer->triangles = 0;
	RendererGPUTimerRead(renderer);
	RendererGPUFrameBegin(renderer, frame->frame_number);

	RenderShadowMaps(renderer, frame);
	RenderReflection(renderer, frame);
	BeginFrame(renderer);
	RendererSetLighting(renderer, frame, &frame->camera);
	if(renderer->b_reflection)
	{
		RendererSetTexture(renderer, RENDERER_UNIT_SECOND, renderer->reflection.texture, RendererSampler_LinearClamp);
	}

	// The isolated view (editor): only that entity, and the grid to see it against.
	RenderMeshes(renderer, &frame->camera, DrawPass_Screen, frame->isolated_entity_id);
	RenderSprites(renderer, frame, DrawPass_Screen, frame->isolated_entity_id);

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

	// The ID passes leave their own image bound: back to the scene image for the debug shapes.
	RendererSetTarget(&renderer->scene_msaa);
	RenderDebugDraw(renderer, frame, false);

	if(b_ids)
	{
		RenderIdShapesAndPick(renderer, frame);

		// ID view: the scene image is replaced by the ID image in colours (before the resolve: screenshots show it).
		if((frame->view == RenderView_Ids) && renderer->programs[RendererProgram_IdView])
		{
			RenderFullscreenOverScene(renderer, RendererProgram_IdView, renderer->id_image.texture, 0);
		}
	}

	EndFrame(renderer, frame);
}
