/* date = December 20th 2026 */

/** The possessed actor's frame: moves "as the screen", jumps, shoots, and its animation says so. Uses the one-shot controls. */
internal_f void
ExplorePlayerUpdate(engine_shared_data_t *shared_data, player_t *player, game_controls_t *controls, f32 dt)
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
	transform.position.x += direction.x * PLAYER_SPEED * dt;
	transform.position.z += direction.z * PLAYER_SPEED * dt;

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

internal_f void
ExploreModeBegin(void *context, game_mode_frame_t *frame)
{
	game_state_t *state = (game_state_t*)context;
	// A jump asked in another mode is not this one's.
	state->controls.b_jump = false;
	state->controls.b_shoot = false;
}

/* What Explore does in a frame (its controls are let go of after it, ExploreModeUpdate). */
internal_f void
ExploreModeFrame(game_state_t *state, game_mode_frame_t *frame)
{
	explore_state_t *explore = GAME_MODE_STATE(frame, explore_state_t);
	if(!explore)
	{
		return;
	}
	TRACE(ExploreModeUpdate);

	// Who to move is the engine's: the one the player controller possesses.
	actor_handle_t possessed = PlayerControllerPossessed(SUBSYSTEM(frame->shared_data, PlayerController));
	if(ActorHandleIsNone(possessed))
	{
		return;
	}
	player_t *player = &explore->player;
	if(DialogIsActive(&state->dialog_player))
	{
		// Listening: still (a dialog ends with a press, which is not a jump).
		AnimationsManagerActorSetState(SUBSYSTEM(frame->shared_data, AnimationsManager), SUBSYSTEM(frame->shared_data, ActorManager),
		                               possessed, CharacterState_Idle);
		return;
	}
	// Talking to whoever is near: the dialog takes over from this frame (it ends with its own presses).
	actor_t *actor = ActorManagerFindActor(SUBSYSTEM(frame->shared_data, ActorManager), possessed);
	if(state->controls.b_interact && actor)
	{
		dialog_trigger_component_t *trigger = DialogTriggerNear(frame->shared_data, frame->scratch, actor->transform.position, possessed);
		if(trigger && DialogStart(frame->shared_data, &state->dialog_player, trigger->dialog))
		{
			return;
		}
	}
	if(player->actor.value != possessed.value)
	{
		// Another one (or the first): what the last one was doing (a jump) is not this one's. What the axes say still holds.
		*player = {};
		player->actor = possessed;
		LOG(LogGame, Log, "Moving the possessed actor %08x", possessed.value);
	}
	ExplorePlayerUpdate(frame->shared_data, player, &state->controls, frame->dt);
}

internal_f void
ExploreModeUpdate(void *context, game_mode_frame_t *frame)
{
	game_state_t *state = (game_state_t*)context;
	ExploreModeFrame(state, frame);
	GameControlsEndFrame(&state->controls);
}
