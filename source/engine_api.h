/* date = December 18th 2026 */

/* What the engine lends the game (game.dll): the engine functions it may call. The engine fills it (GameModuleInit)
 * and passes it on every call (game_api.h). Only what needs the engine's own state is a function (the log, the actors);
 * what is plain data goes as data (the input, in GameUpdate). The camera is not the game's: the engine moves it.
 *
 * A new member = filled in GameModuleInit, and GAME_API_VERSION + 1 (game_api.h): a DLL built against another version
 * is refused.
 *
 * Whoever includes this has included mayorana.h, math_lib.h (transform_t), log_categories.h, trace_scope.h and
 * addon_effects.h before. */

typedef b32 engine_log_is_enabled_t(u32 category, u32 verbosity);
typedef void engine_log_write_t(u32 category, u32 verbosity, char *format, ...);

typedef u32 engine_actor_count_t();
typedef b32 engine_actor_at_t(u32 index, u32 *out_actor);
typedef b32 engine_actor_transform_t(u32 actor, transform_t *out);
typedef b32 engine_actor_set_transform_t(u32 actor, transform_t *transform);
typedef b32 engine_actor_set_animation_state_t(u32 actor, u32 state);
typedef b32 engine_actor_animation_state_t(u32 actor, u32 *out_state, b32 *out_finished);
typedef f32 engine_addon_at_t(vec3_t position, u32 effect);

typedef void engine_trace_begin_t(trace_scope_data_t *scope, u32 name, char *text, u64 value, u32 kind);
typedef void engine_trace_end_t(trace_scope_data_t *scope);

struct engine_api_t
{
	// log.h, the engine functions of the same name. Through GAME_LOG, which writes in LogGame.
	engine_log_is_enabled_t *LogIsEnabled;
	engine_log_write_t *LogWrite;

	/* The actors of the level. The game knows them by id, never by pointer: an id can be kept from frame to frame, until
	 * GameLevelLoaded. They return false, and do nothing, if that actor is not there or the game is stopping. */
	engine_actor_count_t *ActorCount;                // alive
	engine_actor_at_t *ActorAt;                      // the id of the index-th one, in the order of the level file
	engine_actor_transform_t *ActorTransform;        // where it is
	engine_actor_set_transform_t *ActorSetTransform; // moves it, and what is drawn for it

	/* The actor's animation (animation.h): its states are the numbers that its asset says. False if it plays none.
	 * Setting: from the first drawing of that state; one that is already in it goes on as it was. False too if it has no
	 * such state.
	 * Asking: the state it is in, which may be the one after the last one asked for, and if it ended (it does not loop and
	 * nothing comes after it). Either can be 0. */
	engine_actor_set_animation_state_t *ActorSetAnimationState;
	engine_actor_animation_state_t *ActorAnimationState;

	// What is painted on the level (addon.h): how much of an effect (enum_addon_effect) there is where something stands,
	// 0 = none .. 1. "Is this character on water?" = AddonAt(its position, AddonEffect_Water) > 0.5f.
	engine_addon_at_t *AddonAt;

	// trace.h, the engine functions of the same name. Through GAME_TRACE.
	volatile u32 *trace_recording; // 0 while nobody records: then the functions are not even called
	engine_trace_begin_t *TraceBegin;
	engine_trace_end_t *TraceEnd;
};

/* LOG for the game: GAME_LOG(api, Warning, "%u enemies", count). In the category LogGame. */
#define GAME_LOG(api, verbosity, format, ...)                                                   \
	do                                                                                          \
	{                                                                                           \
		if((api)->LogIsEnabled(LogGame, LogVerbosity_##verbosity))                              \
		{                                                                                       \
			(api)->LogWrite(LogGame, LogVerbosity_##verbosity, (char*)format, ##__VA_ARGS__);   \
		}                                                                                       \
	} while(0)

/* TRACE for the game: GAME_TRACE(api, UpdateEnemies), from there to the end of the scope. The DLL counts its TRACEs from
 * the start again: its names go after the engine's. */
struct game_trace_scope_t
{
	engine_api_t *api;
	trace_scope_data_t data;

	game_trace_scope_t(engine_api_t *engine_api, u32 name, char *text, u64 value)
	{
		api = engine_api;
		data.thread = 0;
		if(*api->trace_recording)
		{
			api->TraceBegin(&data, name, text, value, TraceKind_Work);
		}
	}

	~game_trace_scope_t()
	{
		if(data.thread)
		{
			api->TraceEnd(&data);
		}
	}
};

#define GAME_TRACE_SCOPE(api, text, value) \
	game_trace_scope_t TRACE_JOIN(trace_scope_, __LINE__)((api), TRACE_GAME_FIRST_NAME + __COUNTER__, (char*)(text), (value))

#define GAME_TRACE(api, Name)                  GAME_TRACE_SCOPE(api, #Name, 0)
#define GAME_TRACE_BANDWIDTH(api, Name, Bytes) GAME_TRACE_SCOPE(api, #Name, (Bytes))
