/* date = December 18th 2026 */

// The state is always at the start of the permanent memory: GameInit put it there, and a reload finds it there.
internal_f game_state_t*
GameState(game_memory_t *memory)
{
	return (game_state_t*)memory->permanent.data;
}

GAME_EXPORT GAME_API_VERSION_FUNCTION(GameApiVersion)
{
	return GAME_API_VERSION;
}

GAME_EXPORT GAME_STATE_SIZE_FUNCTION(GameStateSize)
{
	return sizeof(game_state_t);
}

GAME_EXPORT GAME_INIT(GameInit)
{
	game_state_t *state = push_struct(&memory->permanent, game_state_t);
	*state = {};
	GAME_LOG(api, Log, "Game started");
}

GAME_EXPORT GAME_UPDATE(GameUpdate)
{
	game_state_t *state = GameState(memory);
	state->seconds_played += dt;
}

GAME_EXPORT GAME_SHUTDOWN(GameShutdown)
{
	game_state_t *state = GameState(memory);
	GAME_LOG(api, Log, "Game over after %u seconds", (u32)state->seconds_played);
}
