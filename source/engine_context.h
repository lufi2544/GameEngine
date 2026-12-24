/* date = December 24th 2026 */

/* What the engine calls of the game's components, only while the game runs. A component asks for it in its struct and somebody writes the
 * body; the prototype, the row and the cast are generated (game_callbacks_generated.cpp):
 *
 *     MY_STRUCT(Component=Trap, Callbacks=(Begin, Update))
 *     struct trap_component_t { ... };
 *
 *     internal_f void
 *     TrapOnUpdate(engine_context_t *context, trap_component_t *trap)
 *     {
 *         trap->seconds += context->dt;
 *     }
 *
 *   Begin:  once, before anything else: the game starts, its level is loaded, its actor is born or it is added.
 *   Update: every frame, after the game mode and before the blueprints.
 *   End:    its actor is destroyed, it is removed, another level comes or the game stops. Only if it had its Begin.
 *
 * Any of them can create and destroy actors, its own too. Only types: game.dll includes it. */

struct engine_shared_data_t;
struct game_memory_t; // game_api.h
struct actor_t;

/* What each one gets: good during the call only. */
struct engine_context_t
{
	engine_shared_data_t *shared_data; // the subsystems: SUBSYSTEM(context->shared_data, ActorManager)
	game_memory_t *memory;             // the game's: permanent lasts until the game stops (not until the actor or the level goes: what is taken
	                                   // in each Begin adds up), transient until the end of the call (SCRATCH_ARENA(&context->memory->transient))
	actor_t *owner;                    // the actor that has the component
	f32 dt;                            // 0 in Begin and End
};

typedef void component_play_callback_t(engine_context_t *context, void *component);

/* A row of the table the game registers (ComponentManagerRegister). 0 = it does not have that one. */
struct component_play_callbacks_t
{
	u32 type; // the component's number
	component_play_callback_t *begin;
	component_play_callback_t *update;
	component_play_callback_t *end;
};
