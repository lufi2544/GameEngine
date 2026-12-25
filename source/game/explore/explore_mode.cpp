/* date = December 20th 2026 */

#include "game/explore/explore_floor.cpp"
#include "game/explore/explore_near.cpp"
#include "game/explore/explore_hud.cpp"

/** The possessed actor's frame: moves "as the screen", jumps, shoots, and its animation says so. Uses the one-shot controls. */
internal_f void
ExplorePlayerUpdate(engine_shared_data_t *shared_data, player_t *player, explore_floor_t *floor, game_controls_t *controls, f32 dt)
{
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	animations_manager_t *animations_manager = SUBSYSTEM(shared_data, AnimationsManager);
	actor_t *actor = ActorManagerFindActor(actor_manager, player->actor);
	if(!actor)
	{
		return;
	}
	transform_t transform = actor->transform;

	vec3_t right = {};
	vec3_t up = {};
	PlayerControllerScreenAxes(SUBSYSTEM(shared_data, PlayerController), &right, &up);
	vec3_t direction = { right.x * controls->move_x + up.x * controls->move_y, 0.0f, right.z * controls->move_x + up.z * controls->move_y };
	f32 length = F32Sqrt(direction.x * direction.x + direction.z * direction.z);
	b32 b_moving = (length > 0.0f);
	if(length > 1.0f)
	{
		direction.x /= length; // diagonals as fast as the rest
		direction.z /= length;
	}
	transform.position = ExploreFloorStep(floor, transform.position, direction.x * PLAYER_SPEED * dt, direction.z * PLAYER_SPEED * dt);

	if(controls->b_jump && (player->jump_time == 0.0f))
	{
		player->ground_y = transform.position.y;
		player->jump_time = 0.0001f;
	}
	controls->b_jump = false;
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
	if(b_moving)
	{
		CharacterFaceDirection(shared_data, player->actor, direction);
	}
	if(b_moving || (transform.position.y != actor->transform.position.y))
	{
		ActorManagerActorSetTransform(actor_manager, player->actor, &transform);
	}

	// The animation: shooting until it ends (it goes back to idle by itself), then walking or standing.
	u32 state_now = 0;
	b32 b_finished = false;
	AnimationsManagerActorState(animations_manager, actor_manager, player->actor, &state_now, &b_finished);
	if(controls->b_shoot)
	{
		AnimationsManagerActorSetState(animations_manager, actor_manager, player->actor, CharacterState_Shoot);
		controls->b_shoot = false;
	}
	else if((state_now != CharacterState_Shoot) || b_finished)
	{
		AnimationsManagerActorSetState(animations_manager, actor_manager, player->actor, b_moving ? CharacterState_Walk : CharacterState_Idle);
	}
}

/* Everybody one can talk to looks at the player. */
internal_f void
ExploreEverybodyFacePlayer(engine_shared_data_t *shared_data, arena_t *arena, actor_handle_t player)
{
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	actor_t *player_actor = ActorManagerFindActor(actor_manager, player);
	if(!player_actor)
	{
		return;
	}
	SCRATCH_ARENA(arena);
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &count);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
		b32 b_somebody = GAME_ACTOR_FIND_COMPONENT(actor, DialogTrigger) || GAME_ACTOR_FIND_COMPONENT(actor, Unit);
		if(b_somebody && (alive[idx].value != player.value))
		{
			CharacterFacePoint(shared_data, alive[idx], player_actor->transform.position);
		}
	}
}

internal_f void
ExploreModeOnBegin(game_mode_frame_t *frame, explore_state_t *explore)
{
	game_state_t *state = GameState(frame->memory);
	// A jump asked in another mode is not this one's.
	state->controls.b_jump = false;
	state->controls.b_shoot = false;

	// In by a door: the player is at it, not where the level's player start says.
	actor_manager_t *actor_manager = SUBSYSTEM(frame->shared_data, ActorManager);
	actor_handle_t possessed = PlayerControllerPossessed(SUBSYSTEM(frame->shared_data, PlayerController));
	actor_t *actor = ActorManagerFindActor(actor_manager, possessed);
	if(actor && (state->progress.arrive_door != 0))
	{
		actor_t *door = ActorManagerFindActor(actor_manager, ExploreFindDoor(frame->shared_data, &frame->memory->transient, state->progress.arrive_door));
		if(door)
		{
			transform_t transform = actor->transform;
			transform.position.x = door->transform.position.x;
			transform.position.z = door->transform.position.z;
			ActorManagerActorSetTransform(actor_manager, possessed, &transform);
		}
		else
		{
			LOG(LogGame, Warning, "The level has no door %u to come in by: at its player start", state->progress.arrive_door);
		}
	}
	state->progress.arrive_door = 0;
	if(!NameIsNone(state->progress.arrive_level))
	{
		QuestManagerHappened(&state->quest_manager, frame->shared_data, Happened_Entered, state->progress.arrive_level, possessed);
		state->progress.arrive_level = NAME_NONE;
	}
	ExploreFloorRead(&explore->floor, frame->shared_data, &frame->memory->transient, possessed);
	ExploreEverybodyFacePlayer(frame->shared_data, &frame->memory->transient, possessed);
}

internal_f void
ExploreModeOnEnd(game_mode_frame_t *frame, explore_state_t *explore)
{
	ExploreHudEnd(&explore->hud, frame->shared_data);
	CardsScreenClose(&explore->cards_screen, frame->shared_data);
}

/* A dialog begins, with what happens when it has been said. */
internal_f void
ExploreSay(game_state_t *state, explore_state_t *explore, engine_shared_data_t *shared_data, soft_asset_t dialog, enum_story sets, u32 outcome)
{
	// One that cannot be said (the engine says why) leads to the same: a missing file does not stop the story.
	DialogStart(shared_data, &state->dialog_player, dialog);
	explore->b_talking = true;
	explore->sets = sets;
	explore->outcome = outcome;
}

/* The dialog is over: what it led to. */
internal_f void
ExploreAfterDialog(game_state_t *state, explore_state_t *explore, engine_shared_data_t *shared_data)
{
	explore->b_talking = false;
	StorySet(&state->progress, explore->sets);
	if(explore->outcome == DialogOutcome_Battle)
	{
		GameModeManagerRequest(SUBSYSTEM(shared_data, GameModeManager), GameModeType_Battle); // the next frame, in this level
	}
	else if(explore->outcome == DialogOutcome_Shop)
	{
		CardsScreenOpen(&explore->cards_screen, shared_data, CardsPage_Buy);
	}
}

/** Through a door: its level is asked for, and the player will come in by the door it says. False (logged) if there is no such level. */
internal_f b32
ExploreGoThroughDoor(game_state_t *state, engine_shared_data_t *shared_data, door_component_t *door)
{
	if(!LevelRequestChange(shared_data, NameText(door->level))) // it says why not
	{
		return false;
	}
	state->progress.arrive_door = door->target_door;
	state->progress.arrive_level = door->level;
	return true;
}

/* Talking to who is near: what they usually say, or what a quest has for them. */
internal_f void
ExploreTalk(game_state_t *state, explore_state_t *explore, engine_shared_data_t *shared_data, actor_handle_t near, dialog_trigger_component_t *trigger)
{
	// They look at each other.
	actor_manager_t *actor_manager = SUBSYSTEM(shared_data, ActorManager);
	actor_t *player = ActorManagerFindActor(actor_manager, explore->player.actor);
	actor_t *speaker = ActorManagerFindActor(actor_manager, near);
	if(player && speaker)
	{
		CharacterFacePoint(shared_data, player->handle, speaker->transform.position);
		CharacterFacePoint(shared_data, speaker->handle, player->transform.position);
	}
	// A quest was waiting for this and has something to say: what they usually say is for the next time.
	if(speaker && QuestManagerHappened(&state->quest_manager, shared_data, Happened_Talked, speaker->name, near))
	{
		return;
	}
	b32 b_after = (trigger->after != Story_None) && StoryHas(&state->progress, trigger->after) && !NameIsNone(trigger->dialog_after.path);
	ExploreSay(state, explore, shared_data, b_after ? trigger->dialog_after : trigger->dialog, trigger->sets, trigger->outcome);
}

/** A door used: closed, what it says; open, through it. */
internal_f void
ExploreUseDoor(game_state_t *state, explore_state_t *explore, engine_shared_data_t *shared_data, door_component_t *door)
{
	if(StoryHas(&state->progress, door->needs))
	{
		ExploreGoThroughDoor(state, shared_data, door);
	}
	else if(!NameIsNone(door->locked_dialog.path))
	{
		ExploreSay(state, explore, shared_data, door->locked_dialog, Story_None, DialogOutcome_None);
	}
}

/* The interact action on what is near: said to all that listens on that actor (its blueprint, its dialog, its door), none before another.
 * If its blueprint says a dialog too, that is the one seen: the blueprints go after the mode, and a dialog begins over the one there was. */
internal_f void
ExploreInteract(game_state_t *state, explore_state_t *explore, engine_shared_data_t *shared_data, explore_near_t *near)
{
	actor_t *used = ActorManagerFindActor(SUBSYSTEM(shared_data, ActorManager), near->actor);
	OnInteract(shared_data, used, explore->player.actor);
	if(near->interactable)
	{
		QuestManagerHappened(&state->quest_manager, shared_data, Happened_Used, used ? used->name : NAME_NONE, near->actor);
	}
	if(near->trigger)
	{
		ExploreTalk(state, explore, shared_data, near->actor, near->trigger);
	}
	if(near->door)
	{
		ExploreUseDoor(state, explore, shared_data, near->door);
	}
}

/* What Explore does in a frame (its controls are let go of after it, ExploreModeUpdate). */
internal_f void
ExploreModeFrame(game_state_t *state, game_mode_frame_t *frame, explore_state_t *explore)
{
	TRACE(ExploreModeUpdate);

	// Who to move is the engine's: the one the player controller possesses.
	engine_shared_data_t *shared_data = frame->shared_data;
	actor_handle_t possessed = PlayerControllerPossessed(SUBSYSTEM(shared_data, PlayerController));
	actor_t *actor = ActorManagerFindActor(SUBSYSTEM(shared_data, ActorManager), possessed);
	if(!actor)
	{
		return;
	}
	player_t *player = &explore->player;
	if(player->actor.value != possessed.value)
	{
		// Another one (or the first): what the last one was doing (a jump) is not this one's. What the axes say still holds.
		*player = {};
		player->actor = possessed;
		LOG(LogGame, Log, "Moving the possessed actor %08x", possessed.value);
	}

	// What was being said is over: what it led to. Then what waits to be said (after a fight).
	b32 b_in_dialog = DialogIsActive(&state->dialog_player);
	if(!b_in_dialog && explore->b_talking)
	{
		ExploreAfterDialog(state, explore, shared_data);
	}
	else if(!b_in_dialog && !NameIsNone(state->progress.next_dialog.path))
	{
		soft_asset_t next_dialog = state->progress.next_dialog;
		state->progress.next_dialog = SOFT_ASSET_NONE;
		ExploreSay(state, explore, shared_data, next_dialog, Story_None, DialogOutcome_None);
	}

	// A blueprint opened the shop.
	if(state->b_shop_asked && !b_in_dialog && !CardsScreenIsOpen(&explore->cards_screen))
	{
		CardsScreenOpen(&explore->cards_screen, shared_data, CardsPage_Buy);
	}
	state->b_shop_asked = false;

	// The player's cards: open and closed with the deck action, never in the middle of a jump or a dialog.
	b32 b_on_ground = (player->jump_time == 0.0f);
	if(CardsScreenIsOpen(&explore->cards_screen))
	{
		CardsScreenUpdate(&explore->cards_screen, shared_data, &state->progress,
		                  state->controls.b_deck || state->controls.b_interact || state->controls.b_cancel);
	}
	else if(b_on_ground && !explore->b_talking && (state->controls.b_deck || (state->progress.card_waiting != Card_None)))
	{
		CardsScreenOpen(&explore->cards_screen, shared_data, CardsPage_Deck);
	}
	else if(b_on_ground && !explore->b_talking && state->controls.b_interact)
	{
		explore_near_t to_use = ExploreFindNear(shared_data, &frame->memory->transient, actor->transform.position, possessed);
		if(!ActorHandleIsNone(to_use.actor))
		{
			ExploreInteract(state, explore, shared_data, &to_use);
		}
	}

	b32 b_free = !DialogIsActive(&state->dialog_player) && !CardsScreenIsOpen(&explore->cards_screen);
	if(b_free)
	{
		ExplorePlayerUpdate(shared_data, player, &explore->floor, &state->controls, frame->dt);
	}
	else
	{
		// Listening, or looking at the cards: still (a dialog ends with a press, which is not a jump).
		AnimationsManagerActorSetState(SUBSYSTEM(shared_data, AnimationsManager), SUBSYSTEM(shared_data, ActorManager), possessed,
		                               CharacterState_Idle);
	}
	explore_near_t near = ExploreFindNear(shared_data, &frame->memory->transient, actor->transform.position, possessed);
	ExploreHudUpdate(&explore->hud, shared_data, &state->progress, &state->quest_manager, &near, b_free);
}

internal_f void
ExploreModeOnUpdate(game_mode_frame_t *frame, explore_state_t *explore)
{
	game_state_t *state = GameState(frame->memory);
	ExploreModeFrame(state, frame, explore);
	GameControlsEndFrame(&state->controls);
}
