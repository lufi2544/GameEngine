/* date = December 18th 2026 */

// The state is always at the start of the permanent memory: GameInit puts it there.
internal_f game_state_t*
GameState(game_memory_t *memory)
{
	return (game_state_t*)memory->permanent.data;
}

GAME_EXPORT GAME_API_INFO(GameApiInfo)
{
	*info = GameApiInfoOfThisBuild();
}

GAME_EXPORT GAME_INIT(GameInit)
{
	push_struct(&memory->permanent, game_state_t); // already zero
	GAME_LOG(api, Log, "Game started");
}

struct character_key_t
{
	u32 key;   // InputKey
	u32 state; // enum_character_state
};

static const character_key_t k_character_keys[] =
{
	{ InputKey_Num1, CharacterState_Idle  },
	{ InputKey_Num2, CharacterState_Walk  },
	{ InputKey_Num3, CharacterState_Shoot },
};

/** PROVISIONAL, until there is somebody to move: 1, 2 and 3 put every character in a state. */
internal_f void
GameUpdateCharacterKeys(engine_api_t *api, input_t *input)
{
	for(u32 idx = 0;
		idx < (ArrayCount(k_character_keys));
		++idx)
	{
		if(!InputIsKeyJustPressed(input, (InputKey)k_character_keys[idx].key))
		{
			continue;
		}
		u32 count = api->ActorCount();
		for(u32 at = 0;
			at < count;
			++at)
		{
			u32 actor = 0;
			u32 state = 0;
			if(api->ActorAt(at, &actor) && api->ActorAnimationState(actor, &state, 0))
			{
				api->ActorSetAnimationState(actor, k_character_keys[idx].state);
			}
		}
	}
}

GAME_EXPORT GAME_UPDATE(GameUpdate)
{
	GAME_TRACE(api, UpdateGameState);
	game_state_t *state = GameState(memory);
	state->seconds_played += dt;
	GameUpdateCharacterKeys(api, input);
}

GAME_EXPORT GAME_LEVEL_LOADED(GameLevelLoaded)
{
}

GAME_EXPORT GAME_SHUTDOWN(GameShutdown)
{
	game_state_t *state = GameState(memory);
	GAME_LOG(api, Log, "Game over after %u seconds", (u32)state->seconds_played);
}
