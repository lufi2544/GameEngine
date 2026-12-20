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
/// The player: what drives a Controllable actor

internal_f void
PlayerOnMoveX(void *context, void *payload)
{
	((player_t*)context)->move_x = ((action_value_t*)payload)->value;
}

internal_f void
PlayerOnMoveY(void *context, void *payload)
{
	((player_t*)context)->move_y = ((action_value_t*)payload)->value;
}

internal_f void
PlayerOnJump(void *context, void *payload)
{
	player_t *player = (player_t*)context;
	if(player->jump_time > 0.0f)
	{
		return; // already in the air
	}
	actor_t *actor = ActorManagerFindActor(SUBSYSTEM(player->game->shared_data, ActorManager), player->actor);
	if(actor)
	{
		player->ground_y = actor->transform.position.y;
		player->jump_time = 0.0001f;
	}
}

internal_f void
PlayerOnShoot(void *context, void *payload)
{
	((player_t*)context)->b_shoot = true;
}

struct player_action_desc_t
{
	u32 action;               // enum_player_action
	char *name;               // in k_character_set
	event_callback_t *callback;
};

static const player_action_desc_t k_player_actions[] =
{
	{ PlayerAction_MoveX, "move_x", PlayerOnMoveX },
	{ PlayerAction_MoveY, "move_y", PlayerOnMoveY },
	{ PlayerAction_Jump,  "jump",   PlayerOnJump  },
	{ PlayerAction_Shoot, "shoot",  PlayerOnShoot },
};
static_assert((ArrayCount(k_player_actions)) == PlayerAction_Num, "Every player action needs its row, in enum order");

/** Its actor is possessed: it binds to the actions, the only one that does. */
internal_f void
PlayerOnPossessed(void *context, void *payload)
{
	player_t *player = (player_t*)context;
	event_manager_t *event_manager = SUBSYSTEM(player->game->shared_data, EventManager);
	player->b_possessed = true;
	for(u32 idx = 0;
		idx < ArrayCount(k_player_actions);
		++idx)
	{
		player_action_desc_t *desc = (player_action_desc_t*)&k_player_actions[idx]; // k_ tables are the only const
		action_t *action = ActionSetFindAction(player->game->character, desc->name);
		if(action)
		{
			player->action_binds[desc->action] = EventManagerBind(event_manager, action->on_action, desc->callback, player,
			                                                      EventOwner_Game);
		}
	}
	LOG(LogGame, Log, "Player %08x possessed", player->actor.value);
}

/** Not possessed any more: it lets go of the actions and stops. */
internal_f void
PlayerOnUnpossessed(void *context, void *payload)
{
	player_t *player = (player_t*)context;
	event_manager_t *event_manager = SUBSYSTEM(player->game->shared_data, EventManager);
	for(u32 idx = 0;
		idx < PlayerAction_Num;
		++idx)
	{
		EventManagerUnbind(event_manager, player->action_binds[idx]);
		player->action_binds[idx] = EVENT_HANDLE_NONE;
	}
	player->b_possessed = false;
	player->move_x = 0.0f;
	player->move_y = 0.0f;
	player->b_shoot = false;
}

/** A player for each Controllable actor, listening to its actor's possession. */
internal_f void
GameMakePlayers(game_state_t *state)
{
	actor_manager_t *actors = SUBSYSTEM(state->shared_data, ActorManager);
	event_manager_t *event_manager = SUBSYSTEM(state->shared_data, EventManager);
	state->player_count = 0;
	u32 count = ActorManagerLiveCount(actors);
	for(u32 idx = 0;
		(idx < count) && (state->player_count < GAME_MAX_PLAYERS);
		++idx)
	{
		actor_handle_t actor = ActorHandleOf(ActorManagerLiveActor(actors, idx));
		u32 on_possessed = 0;
		u32 on_unpossessed = 0;
		if(!ActorManagerActorPossessionEvents(actors, actor, &on_possessed, &on_unpossessed))
		{
			continue;
		}
		player_t *player = &state->players[state->player_count++];
		*player = {};
		player->game = state;
		player->actor = actor;
		EventManagerBind(event_manager, on_possessed, PlayerOnPossessed, player, EventOwner_Game);
		EventManagerBind(event_manager, on_unpossessed, PlayerOnUnpossessed, player, EventOwner_Game);
	}
}

/** The possessed player's frame: moves "as the screen" (W up the screen), jumps, shoots, and its animation says so. */
internal_f void
PlayerUpdate(game_state_t *state, player_t *player, f32 dt)
{
	engine_shared_data_t *shared_data = state->shared_data;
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
	if(b_moving || (player->jump_time > 0.0f) || (transform.position.y != actor->transform.position.y))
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
	state->shared_data = shared_data;
	event_manager_t *event_manager = SUBSYSTEM(shared_data, EventManager);
	action_manager_t *action_manager = SUBSYSTEM(shared_data, ActionManager);
	state->character = ActionManagerRegisterSet(action_manager, event_manager, (action_set_desc_t*)&k_character_set);
	PlayerControllerSetActionSet(SUBSYSTEM(shared_data, PlayerController), action_manager, event_manager,
	                             SUBSYSTEM(shared_data, InputManager), state->character);
	GameMakePlayers(state); // the engine spawned the player at the player start; it possesses it right after this
	LOG(LogGame, Log, "Game started");
}

GAME_EXPORT GAME_UPDATE(GameUpdate)
{
	GAME_ENTRY(api);
	TRACE(UpdateGameState);
	game_state_t *state = GameState(memory);
	state->shared_data = shared_data;
	state->seconds_played += dt;
	for(u32 idx = 0;
		idx < state->player_count;
		++idx)
	{
		if(state->players[idx].b_possessed)
		{
			PlayerUpdate(state, &state->players[idx], dt);
		}
	}
}

GAME_EXPORT GAME_LEVEL_LOADED(GameLevelLoaded)
{
	GAME_ENTRY(api);
	game_state_t *state = GameState(memory);
	state->shared_data = shared_data;
	// The actors of before are gone, and their listeners with their events: new players for the new level.
	GameMakePlayers(state);
}

GAME_EXPORT GAME_SHUTDOWN(GameShutdown)
{
	GAME_ENTRY(api);
	game_state_t *state = GameState(memory);
	LOG(LogGame, Log, "Game over after %u seconds", (u32)state->seconds_played);
}
