/* What the engine calls of the game (game_api.h). What it says when it is loaded, and GameModuleRegister, are generated from the marks of its headers
 * (generated/game_module_generated.cpp): a component, a blueprint function or a game mode more needs nothing here. */

/* It starts: Play in the editor, or the game by itself. */
NEW_PROJECT_API GAME_INIT(GameInit)
{
	GAME_ENTRY(api);
	new_project_state_t *state = push_struct(&memory->permanent, new_project_state_t); // already zero
	GameModuleRegister(memory, shared_data, state);
	LOG(LogGame, Log, "Game started");
}

/* Every frame. */
NEW_PROJECT_API GAME_UPDATE(GameUpdate)
{
	GAME_ENTRY(api);
	new_project_state_t *state = (new_project_state_t*)memory->permanent.data;
	state->seconds_played += dt;
}

/* Another level is on screen: the actors of the one before are gone. */
NEW_PROJECT_API GAME_LEVEL_LOADED(GameLevelLoaded)
{
	GAME_ENTRY(api);
}

/* It stops. */
NEW_PROJECT_API GAME_SHUTDOWN(GameShutdown)
{
	GAME_ENTRY(api);
	LOG(LogGame, Log, "Game over");
}
