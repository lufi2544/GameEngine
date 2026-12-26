/* date = May 14th 2026 7:20 pm */


/* Divides a block of memory into sandboxes, one per module, each one an arena of the size its table says. The table is
 * passed in: the engine divides its memory with k_memory_sandboxes, and a tool divides the editor sandbox with its own
 * (editor_tool.h). Each row has its id (an enum of whoever owns the table), in enum order: the id is the index.
 */

#define MEMORY_MANAGER_MAX_SANDBOXES 32

enum enum_memory_sandbox
{
	enum_memory_sandbox_renderer,
	enum_memory_sandbox_string_table,
	enum_memory_sandbox_geometry,
	enum_memory_sandbox_actor_manager,
	enum_memory_sandbox_asset_registry,
	enum_memory_sandbox_asset_manager,
	enum_memory_sandbox_editor,
	enum_memory_sandbox_ui,
	enum_memory_sandbox_game_module,
	enum_memory_sandbox_game,
	enum_memory_sandbox_trace,
	enum_memory_sandbox_addon_shapes,
	enum_memory_sandbox_animations_manager,
	enum_memory_sandbox_level,
	enum_memory_sandbox_event_manager,
	enum_memory_sandbox_input_manager,
	enum_memory_sandbox_action_manager,
	enum_memory_sandbox_player_controller,
	enum_memory_sandbox_game_mode_manager,
	enum_memory_sandbox_game_ui,
	enum_memory_sandbox_widget_manager,
	enum_memory_sandbox_blueprint_manager,
	enum_memory_sandbox_component_manager,
	enum_memory_sandbox_gameplay_tags,
	enum_memory_sandbox_object_manager,

	enum_memory_sandbox_num
};

struct memory_sandbox_desc_t
{
	u32 type;         // its id: enum_memory_sandbox in the engine's table, the tool's own enum in a tool's
	u32 size;
	u32 trace_name;   // its counter in the telemetry (TRACE_NAME: name and text), KB taken; 0 = not counted
	char *trace_text;
};

struct memory_manager_t
{
	memory_sandbox_desc_t table[MEMORY_MANAGER_MAX_SANDBOXES]; // a copy: whoever passed it may have it on the stack
	arena_t sandboxes[MEMORY_MANAGER_MAX_SANDBOXES];           // indexed by id, like the table
	u32 count;
};

/* Predefined sandbox sizes. Measured on 2026-12-16 with the test level (2 meshes): geometry peak ~0.5 MB,
 * the rest a few KB. They have a big margin on purpose, textures and maps will land here in the next versions.
 * A subsystem (subsystem.h) has its struct at the start of its own sandbox, and the rest is for it.
 * Each one is a counter of the telemetry, but the game's (all given to the DLL from the start: what it uses of it is counted
 * apart) and the trace's (its buffers are always whole). */
static const memory_sandbox_desc_t k_memory_sandboxes[] =
{
	{ enum_memory_sandbox_renderer,           Megabyte(64), TRACE_NAME("Memory renderer KB")           },
	{ enum_memory_sandbox_string_table,       Megabyte(4),  TRACE_NAME("Memory string table KB")       },
	// What the mesh importer reads into: emptied when no import is in flight (MeshImporterTryFreeGeometryMemory).
	{ enum_memory_sandbox_geometry,           Megabyte(64), TRACE_NAME("Memory geometry KB")           },
	{ enum_memory_sandbox_actor_manager,      Megabyte(16), TRACE_NAME("Memory actor manager KB")      },
	// The project's assets (assets.h): the list is in its struct.
	{ enum_memory_sandbox_asset_registry,     Megabyte(4),  TRACE_NAME("Memory asset registry KB")     },
	// The meshes and textures loaded (asset_manager.h): the list is in its struct; and the reflected assets the game asks for (a dialog):
	// REFLECTED_ASSETS_MAX of REFLECTED_ASSET_SIZE_MAX, 8 MB.
	{ enum_memory_sandbox_asset_manager,      Megabyte(9),  TRACE_NAME("Memory asset manager KB")      },
	// The editor's copy of the level for Play / Stop (a level_desc_t, ~60 KB today), its history and its tabs (editor_tab.h). Reserved in
	// the game build too: address space nobody touches is not worth an #if in the engine. A tool runs in a process of its own, and there this
	// sandbox is the size its table asks for (EditorAsToolInit).
	{ enum_memory_sandbox_editor,             Megabyte(40),  TRACE_NAME("Memory editor KB")             },
	// UI (ui_draw.h, font.h): the atlas (1 MB) and the scratch for rasterizing fonts. The editor and the tools.
	{ enum_memory_sandbox_ui,                 Megabyte(8),  TRACE_NAME("Memory ui KB")                 },
	// The engine's side of game.dll (game_module.h): its struct and the two copies of what the DLL declares (game_module_data.h), ~230 KB.
	{ enum_memory_sandbox_game_module,        Kilobyte(576), TRACE_NAME("Memory game module KB")       },
	// game.dll's only memory (game_memory_t: memory.game_transient of the configuration transient, the rest permanent). The game module gives it.
	{ enum_memory_sandbox_game,               Megabyte(64) },
	// Telemetry: the calls of each thread while it records (trace.h).
	{ enum_memory_sandbox_trace,              Megabyte(64) },
	// What is painted on the level (addon_shape.h): the strokes, their masks and the copies on their way to the GPU (~14 MB).
	{ enum_memory_sandbox_addon_shapes,       Megabyte(16), TRACE_NAME("Memory addon shapes KB")       },
	// The 2D animations in use (animation.h), ~200 KB.
	{ enum_memory_sandbox_animations_manager, Megabyte(1),  TRACE_NAME("Memory animations manager KB") },
	// The level on screen (level.h): the level_desc_t of a change of level (~60 KB).
	{ enum_memory_sandbox_level,              Megabyte(1),  TRACE_NAME("Memory level KB")              },
	// The events and their listeners (event_manager.h): all in its struct, ~220 KB.
	{ enum_memory_sandbox_event_manager,      Kilobyte(512), TRACE_NAME("Memory event manager KB")     },
	// The input manager (input_manager.h): only its struct.
	{ enum_memory_sandbox_input_manager,      Kilobyte(4),  TRACE_NAME("Memory input manager KB")      },
	// The registered action sets (action_manager.h): all in its struct, ~20 KB.
	{ enum_memory_sandbox_action_manager,     Kilobyte(64), TRACE_NAME("Memory action manager KB")     },
	// The player (player_controller.h): only its struct.
	{ enum_memory_sandbox_player_controller,  Kilobyte(4),  TRACE_NAME("Memory player controller KB")  },
	// The game modes (game_mode.h): only its struct (their states are the game's memory).
	{ enum_memory_sandbox_game_mode_manager,  Kilobyte(4),  TRACE_NAME("Memory game mode manager KB")  },
	// The game's UI (engine_ui.h): its ui_state_t (box pool, hits, 1 MB of frame memory), ~1.7 MB.
	{ enum_memory_sandbox_game_ui,            Megabyte(4),  TRACE_NAME("Memory game ui KB")            },
	// The game's widgets and the widget assets they use (widget_manager.h): all in its struct, ~800 KB.
	{ enum_memory_sandbox_widget_manager,     Megabyte(2),  TRACE_NAME("Memory widget manager KB")     },
	// The blueprints going on (blueprint.h): all in its struct, ~20 KB (who has begun, by actor slot).
	{ enum_memory_sandbox_blueprint_manager,  Kilobyte(2048), TRACE_NAME("Memory blueprint manager KB")  },
	// What the engine calls of the game's components (component_manager.h): all in its struct, ~45 KB (who has begun, by actor slot).
	{ enum_memory_sandbox_component_manager,  Kilobyte(64), TRACE_NAME("Memory component manager KB")  },
	// The gameplay tags there are (gameplay_tags.h): only its struct, ~9 KB.
	{ enum_memory_sandbox_gameplay_tags,      Kilobyte(64), TRACE_NAME("Memory gameplay tags KB")      },
	// The objects there are while the game plays (object_manager.h): only its struct, ~140 KB.
	{ enum_memory_sandbox_object_manager,     Kilobyte(192), TRACE_NAME("Memory object manager KB")     },
};
static_assert((ArrayCount(k_memory_sandboxes)) == enum_memory_sandbox_num, "Every sandbox needs an entry in k_memory_sandboxes");
static_assert(enum_memory_sandbox_num <= MEMORY_MANAGER_MAX_SANDBOXES, "Raise MEMORY_MANAGER_MAX_SANDBOXES");

/** What a table needs from the arena it divides: its sizes, and the byte push_arena never gives. */
global_f u64
MemoryManagerSizeFor(memory_sandbox_desc_t *table, u32 count);

/** Cuts a sandbox of each row's size from parent, for good. False (logged) if a row is not in id order, there are more
 * than MEMORY_MANAGER_MAX_SANDBOXES, or they do not fit: then the manager has no sandboxes. */
global_f b32
MemoryManagerInit(memory_manager_t *manager, arena_t *parent, memory_sandbox_desc_t *table, u32 count);

/** The sandbox of this id, 0 if the table has none. */
global_f arena_t*
MemoryManagerRequest(memory_manager_t *manager, u32 type);

/** How much of a sandbox is taken, also what push_arena cut off its end (that makes the sandbox smaller, not fuller). Any
 * thread, only to show it: its owner may be changing it. */
global_f u64
MemoryManagerTaken(memory_manager_t *manager, u32 type);

/** The engine's sandboxes, divided at start (EngineInitCore) with k_memory_sandboxes, or with a tool's copy of it. */
global memory_manager_t g_engine_memory;

global_f b32
EngineMemoryInit(arena_t *memory, memory_sandbox_desc_t *table);

global_f arena_t*
EngineRequestMemory(u32 type);

global_f u64
EngineMemoryTaken(u32 type);
