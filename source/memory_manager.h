/* date = May 14th 2026 7:20 pm */


/* In charge of dividing the engine memory through the different sandboxes for the
 * for the different engine modules.
 */

enum enum_memory_sandbox
{
	enum_memory_sandbox_renderer,
	enum_memory_sandbox_string_table,	
	enum_memory_sandbox_geometry,
	enum_memory_sandbox_actors,
	enum_memory_sandbox_ai,
	enum_memory_sandbox_editor,
	enum_memory_sandbox_ui,
	enum_memory_sandbox_game,
	enum_memory_sandbox_trace,
	enum_memory_sandbox_addons,
	enum_memory_sandbox_animation,
	
	enum_memory_sandbox_num
};

struct memory_sandbox_t
{
	enum_memory_sandbox type;
	arena_t memory;
};

struct memory_sandbox_desc_t
{
	enum_memory_sandbox type;
	u32 size;
};

/* Predefined sandbox sizes. Measured on 2026-12-16 with the test level (2 meshes): geometry peak ~0.5 MB,
 * the rest a few KB. They have a big margin on purpose, textures and maps will land here in the next versions. */
static const memory_sandbox_desc_t k_memory_sandboxes[] =
{
	{ enum_memory_sandbox_renderer,     Megabyte(64) },
	{ enum_memory_sandbox_string_table, Megabyte(4)  },
	{ enum_memory_sandbox_geometry,     Megabyte(64) },
	{ enum_memory_sandbox_actors,       Megabyte(16) },
	{ enum_memory_sandbox_ai,           Megabyte(8)  },
	// The editor's copy of the level for Play / Stop (a level_desc_t, ~60 KB today). Reserved in the game build too:
	// 4 MB of address space is not worth an #if in the engine.
	{ enum_memory_sandbox_editor,       Megabyte(4)  },
	// UI (ui_draw.h, font.h): the atlas (1 MB) and the scratch for rasterizing fonts. Only the editor uses it today.
	{ enum_memory_sandbox_ui,           Megabyte(8)  },
	// game.dll's only memory (game_memory_t: GAME_TRANSIENT_SIZE transient, the rest permanent).
	{ enum_memory_sandbox_game,         Megabyte(64) },
	// Telemetry: the calls of each thread while it records (trace.h); in the tool, the file it shows (telemetry.h).
	{ enum_memory_sandbox_trace,        Megabyte(64) },
	// What is painted on the level (addon_shape.h): the strokes, their masks and the copies on their way to the GPU (~14 MB).
	{ enum_memory_sandbox_addons,       Megabyte(16) },
	// The 2D animations in use (animation.h), ~200 KB.
	{ enum_memory_sandbox_animation,    Megabyte(1)  },
};
static_assert((ArrayCount(k_memory_sandboxes)) == enum_memory_sandbox_num, "Every sandbox needs an entry in k_memory_sandboxes");

// Indexed by enum_memory_sandbox.
global_f memory_sandbox_t g_sandboxes[enum_memory_sandbox_num];


global_f void
EngineMemoryInit(arena_t *memory)
{
	for(u32 idx = 0; idx < ArrayCount(k_memory_sandboxes); ++idx)
	{
		const memory_sandbox_desc_t *desc = &k_memory_sandboxes[idx];
		memory_sandbox_t *sandbox = &g_sandboxes[desc->type];
		
		sandbox->type = desc->type;
		sandbox->memory = push_arena(memory, desc->size);
		
		if(!sandbox->memory.data)
		{
			LOG(LogMemory, Error, "EngineMemoryInit: not enough permanent memory for sandbox %u", (u32)desc->type);
		}
	}
}


global_f arena_t* 
EngineRequestMemory(enum_memory_sandbox type)
{		
	if(type == enum_memory_sandbox_num)
	{
		return 0;
	}
	
	return &g_sandboxes[type].memory;
}

/** How much of a sandbox is taken, also what push_arena cut off its end (that makes the sandbox smaller, not fuller). Any
 * thread, only to show it: its owner may be changing it. */
global_f u64
EngineMemoryTaken(enum_memory_sandbox type)
{
	arena_t *memory = &g_sandboxes[type].memory;
	return (u64)k_memory_sandboxes[type].size - ((u64)memory->size - (u64)memory->used);
}
