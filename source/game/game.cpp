/* date = December 18th 2026 */

#include "game/game_actions.h"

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

/////////////
/// What each action does: the callbacks only write what it said (context: the game's state); GameUpdate does it

internal_f void
PlayerOnMoveX(void *context, void *payload)
{
	((game_state_t*)context)->player.move_x = ((action_value_t*)payload)->value;
}

internal_f void
PlayerOnMoveY(void *context, void *payload)
{
	((game_state_t*)context)->player.move_y = ((action_value_t*)payload)->value;
}

internal_f void
PlayerOnJump(void *context, void *payload)
{
	((game_state_t*)context)->player.b_jump = true;
}

internal_f void
PlayerOnShoot(void *context, void *payload)
{
	((game_state_t*)context)->player.b_shoot = true;
}

static const action_callback_desc_t k_player_actions[] =
{
	{ GameAction_MoveX, PlayerOnMoveX },
	{ GameAction_MoveY, PlayerOnMoveY },
	{ GameAction_Jump,  PlayerOnJump  },
	{ GameAction_Shoot, PlayerOnShoot },
};

/////////////
/// The player

/** The possessed actor's frame: moves "as the screen" (W up the screen), jumps, shoots, and its animation says so. */
internal_f void
PlayerUpdate(engine_shared_data_t *shared_data, player_t *player, f32 dt)
{
	actor_manager_t *actors = SUBSYSTEM(shared_data, ActorManager);
	animations_manager_t *animations = SUBSYSTEM(shared_data, AnimationsManager);
	actor_t *actor = ActorManagerFindActor(actors, player->actor);
	if(!actor)
	{
		return;
	}
	transform_t transform = actor->transform;

	vec3_t right = {};
	vec3_t up = {};
	PlayerControllerScreenAxes(SUBSYSTEM(shared_data, PlayerController), &right, &up);
	vec3_t direction = { right.x * player->move_x + up.x * player->move_y, 0.0f, right.z * player->move_x + up.z * player->move_y };
	f32 length = F32Sqrt(direction.x * direction.x + direction.z * direction.z);
	b32 b_moving = (length > 0.0f);
	if(length > 1.0f)
	{
		direction.x /= length; // diagonals as fast as the rest
		direction.z /= length;
	}
	transform.position.x += direction.x * PLAYER_SPEED * dt;
	transform.position.z += direction.z * PLAYER_SPEED * dt;

	if(player->b_jump && (player->jump_time == 0.0f))
	{
		player->ground_y = transform.position.y;
		player->jump_time = 0.0001f;
	}
	player->b_jump = false;
	if(player->jump_time > 0.0f)
	{
		player->jump_time += dt;
		f32 t = player->jump_time / PLAYER_JUMP_TIME;
		t = (t < 1.0f) ? t : 1.0f;
		transform.position.y = player->ground_y + F32Sin(t * PI) * PLAYER_JUMP_HEIGHT;
		if(t >= 1.0f)
		{
			player->jump_time = 0.0f;
		}
	}
	if(b_moving || (transform.position.y != actor->transform.position.y))
	{
		ActorManagerActorSetTransform(actors, player->actor, &transform);
	}

	// The animation: shooting until it ends (it goes back to idle by itself), then walking or standing.
	u32 state_now = 0;
	b32 b_finished = false;
	AnimationsManagerActorState(animations, actors, player->actor, &state_now, &b_finished);
	if(player->b_shoot)
	{
		AnimationsManagerActorSetState(animations, actors, player->actor, CharacterState_Shoot);
		player->b_shoot = false;
	}
	else if((state_now != CharacterState_Shoot) || b_finished)
	{
		AnimationsManagerActorSetState(animations, actors, player->actor, b_moving ? CharacterState_Walk : CharacterState_Idle);
	}
}

/////////////
/// The game

GAME_EXPORT GAME_INIT(GameInit)
{
	GAME_ENTRY(api);
	game_state_t *state = push_struct(&memory->permanent, game_state_t); // already zero
	event_manager_t *event_manager = SUBSYSTEM(shared_data, EventManager);
	action_manager_t *action_manager = SUBSYSTEM(shared_data, ActionManager);
	action_set_t *character = ActionManagerRegisterSet(action_manager, event_manager, (action_set_desc_t*)&k_character_set);
	PlayerControllerSetActionSet(SUBSYSTEM(shared_data, PlayerController), action_manager, event_manager,
	                             SUBSYSTEM(shared_data, InputManager), character);
	ActionSetBindActions(character, event_manager, (action_callback_desc_t*)k_player_actions, ArrayCount(k_player_actions), state,
	                     EventOwner_Game);
	LOG(LogGame, Log, "Game started");
}

GAME_EXPORT GAME_UPDATE(GameUpdate)
{
	GAME_ENTRY(api);
	TRACE(UpdateGameState);
	game_state_t *state = GameState(memory);
	state->seconds_played += dt;

	// Who to move is the engine's: the one the player controller possesses.
	actor_handle_t possessed = PlayerControllerPossessed(SUBSYSTEM(shared_data, PlayerController));
	if(ActorHandleIsNone(possessed))
	{
		return;
	}
	player_t *player = &state->player;
	if(player->actor.value != possessed.value)
	{
		// Another one (or the first): what the last one was doing (a jump) is not this one's. What the axes say still holds.
		f32 move_x = player->move_x;
		f32 move_y = player->move_y;
		*player = {};
		player->actor = possessed;
		player->move_x = move_x;
		player->move_y = move_y;
		LOG(LogGame, Log, "Moving the possessed actor %08x", possessed.value);
	}
	PlayerUpdate(shared_data, player, dt);
}

GAME_EXPORT GAME_LEVEL_LOADED(GameLevelLoaded)
{
	GAME_ENTRY(api);
	// The actors of before are gone: the engine possesses the new player right after this, GameUpdate sees it.
}

GAME_EXPORT GAME_SHUTDOWN(GameShutdown)
{
	GAME_ENTRY(api);
	game_state_t *state = GameState(memory);
	LOG(LogGame, Log, "Game over after %u seconds", (u32)state->seconds_played);
}
