/* date = December 18th 2026 */

#define ANIMATION_MAX_CELL 16384 // the side of the biggest picture: more than that is a mistake

global_f animation_state_t
AnimationStateDefault()
{
	animation_state_t state = {};
	state.cell_width = 48;
	state.cell_height = 64;
	state.frame_count = 1;
	state.fps = ANIMATION_DEFAULT_FPS;
	state.directions = 1;
	state.b_loop = true;
	return state;
}

global_f b32
AnimationEqual(animation_t *a, animation_t *b)
{
	if((a->type != b->type) || (a->initial != b->initial) || (a->state_count != b->state_count))
	{
		return false;
	}
	for(u32 idx = 0;
		idx < a->state_count;
		++idx)
	{
		if(!SerializerMembersEqual(MetaType_animation_state_t, &a->states[idx], &b->states[idx]))
		{
			return false;
		}
	}
	return true;
}

global_f animation_state_t*
AnimationFindState(animation_t *animation, u32 id)
{
	for(u32 idx = 0;
		idx < animation->state_count;
		++idx)
	{
		if(animation->states[idx].id == id)
		{
			return &animation->states[idx];
		}
	}
	return 0;
}

internal_f char*
AnimationStateName(animation_state_t *state)
{
	return !NameIsNone(state->name) ? NameText(state->name) : (char*)"(no name)";
}

/** What is wrong with this state, in error. */
internal_f b32
AnimationCheckState(animation_t *animation, animation_state_t *state, char *error)
{
	char *name = AnimationStateName(state);
	if(state->id == 0)
	{
		text_format(error, SERIALIZER_ERROR_MAX, "state %s has no id (from 1)", name);
		return false;
	}
	animation_state_t *same = AnimationFindState(animation, state->id); // the first one with it
	if(same != state)
	{
		text_format(error, SERIALIZER_ERROR_MAX, "states %s and %s have the same id, %u", AnimationStateName(same), name, state->id);
		return false;
	}
	if((state->cell_width == 0) || (state->cell_height == 0) || (state->cell_width > ANIMATION_MAX_CELL) ||
	   (state->cell_height > ANIMATION_MAX_CELL))
	{
		text_format(error, SERIALIZER_ERROR_MAX, "state %s: a cell of %u x %u", name, state->cell_width, state->cell_height);
		return false;
	}
	if(state->frame_count == 0)
	{
		text_format(error, SERIALIZER_ERROR_MAX, "state %s has no drawings (frame_count 0)", name);
		return false;
	}
	if(!((state->fps > 0.0f) && (state->fps <= ANIMATION_MAX_FPS))) // written so that nan is wrong too
	{
		text_format(error, SERIALIZER_ERROR_MAX, "state %s: its fps has to be more than 0 and at most %u", name, (u32)ANIMATION_MAX_FPS);
		return false;
	}
	if(state->directions != 1)
	{
		text_format(error, SERIALIZER_ERROR_MAX, "state %s: only 1 direction is supported", name);
		return false;
	}
	if((state->next != 0) && state->b_loop)
	{
		text_format(error, SERIALIZER_ERROR_MAX, "state %s loops: it never gets to the next one", name);
		return false;
	}
	if((state->next != 0) && !AnimationFindState(animation, state->next))
	{
		text_format(error, SERIALIZER_ERROR_MAX, "state %s: the next one, %u, does not exist", name, state->next);
		return false;
	}
	return true;
}

global_f b32
AnimationCheck(animation_t *animation, char *error, u32 *bad_state)
{
	for(u32 idx = 0;
		idx < animation->state_count;
		++idx)
	{
		if(!AnimationCheckState(animation, &animation->states[idx], error))
		{
			if(bad_state)
			{
				*bad_state = idx;
			}
			return false;
		}
	}
	// Without states it is a new one: nothing to play, but nothing wrong.
	if((animation->state_count > 0) && !AnimationFindState(animation, animation->initial))
	{
		text_format(error, SERIALIZER_ERROR_MAX, "the initial state, %u, does not exist", animation->initial);
		if(bad_state)
		{
			*bad_state = 0;
		}
		return false;
	}
	return true;
}

global_f b32
AnimationStateFit(animation_state_t *state, name_t source, u32 width, u32 height, char *error)
{
	u32 columns = width / state->cell_width;
	u32 cells = columns * (height / state->cell_height);
	if((state->first_cell >= cells) || (state->frame_count > cells - state->first_cell))
	{
		text_format(error, SERIALIZER_ERROR_MAX, "state %s: %u drawings from cell %u do not fit in the %u cells of %s",
		            AnimationStateName(state), state->frame_count, state->first_cell, cells, NameText(source));
		state->columns = 0;
		state->source = NAME_NONE;
		return false;
	}
	state->columns = columns;
	state->source = source;
	return true;
}

global_f b32
AnimationFindSheets(animation_t *animation, asset_registry_t *asset_registry, arena_t *scratch_arena, char *error)
{
	name_t measured = NAME_NONE; // most of the time every state is in the same sheet: it is read once
	u32 width = 0;
	u32 height = 0;
	for(u32 idx = 0;
		idx < animation->state_count;
		++idx)
	{
		animation_state_t *state = &animation->states[idx];
		char *name = AnimationStateName(state);
		state->columns = 0;
		state->source = NAME_NONE;
		if(NameIsNone(state->texture))
		{
			continue;
		}
		name_t source = AssetRegistrySource(asset_registry, state->texture, AssetType_Texture);
		if(NameIsNone(source))
		{
			text_format(error, SERIALIZER_ERROR_MAX, "state %s: %s is not a texture", name, NameText(state->texture));
			return false;
		}
		if(!NameEquals(source, measured))
		{
			char *why = ImagePNGSize(scratch_arena, NameText(source), &width, &height);
			if(why)
			{
				text_format(error, SERIALIZER_ERROR_MAX, "state %s: %s: %s", name, NameText(source), why);
				return false;
			}
			measured = source;
		}
		if(!AnimationStateFit(state, source, width, height, error))
		{
			return false;
		}
	}
	return true;
}

global_f animation_cell_t
AnimationCell(animation_state_t *state, u32 frame)
{
	animation_cell_t cell = {};
	if(state->columns == 0)
	{
		return cell;
	}
	u32 last = state->frame_count - 1;
	u32 at = state->first_cell + ((frame < last) ? frame : last);
	cell.x = (at % state->columns) * state->cell_width;
	cell.y = (at / state->columns) * state->cell_height;
	cell.width = state->cell_width;
	cell.height = state->cell_height;
	return cell;
}

/////////////////////////////
/// ITS FILE

global_f b32
AnimationRead(serializer_reader_t *reader, animation_t *animation)
{
	*animation = {};
	serializer_token_t state_keys[ANIMATION_MAX_STATES + 1] = {}; // to say the line of a state that is wrong
	if(!SerializerReadBlockBegin(reader))
	{
		return false;
	}
	serializer_token_t key;
	while(SerializerReadKey(reader, &key))
	{
		if(SerializerTokenEquals(key, "type"))
		{
			serializer_token_t type = SerializerPeekToken(reader);
			if(!SerializerReadValue(reader, MetaType_enum_animation_type, &animation->type))
			{
				return false;
			}
			if(animation->type >= AnimationType_Num)
			{
				SerializerReaderFail(reader, "unknown animation type", type);
				return false;
			}
		}
		else if(SerializerTokenEquals(key, "initial"))
		{
			if(!SerializerReadValue(reader, MetaType_u32, &animation->initial))
			{
				return false;
			}
		}
		else if(SerializerTokenEquals(key, "state"))
		{
			if(animation->state_count >= ANIMATION_MAX_STATES)
			{
				SerializerReaderFail(reader, "too many states in this animation (ANIMATION_MAX_STATES)", key);
				return false;
			}
			animation_state_t *state = &animation->states[animation->state_count];
			*state = AnimationStateDefault();
			if(!SerializerReadValue(reader, MetaType_animation_state_t, state))
			{
				return false;
			}
			state_keys[animation->state_count++] = key;
		}
		else
		{
			LOG(LogAnimation, Warning, "Line %u: unknown '%.*s' in an animation, skipped", key.line, (int)key.length, key.text);
			++reader->warning_count;
			SerializerSkipValue(reader);
		}
	}
	if(!SerializerReadBlockEnd(reader))
	{
		return false;
	}

	char error[SERIALIZER_ERROR_MAX];
	u32 bad_state = 0;
	if(!AnimationCheck(animation, error, &bad_state))
	{
		SerializerReaderFail(reader, error, state_keys[bad_state]);
		return false;
	}
	return true;
}

global_f void
AnimationWriteMembers(serializer_writer_t *writer, animation_t *animation)
{
	SerializerWriteValue(writer, "type", MetaType_enum_animation_type, &animation->type);
	SerializerWriteValue(writer, "initial", MetaType_u32, &animation->initial);
	for(u32 idx = 0;
		idx < animation->state_count;
		++idx)
	{
		SerializerWriteValue(writer, "state", MetaType_animation_state_t, &animation->states[idx]);
	}
}

/////////////////////////////
/// ALL OF THEM

global_f b32
AnimationsManagerInit(animations_manager_t *animations_manager, arena_t *memory, engine_shared_data_t *shared_data)
{
	*animations_manager = {};
	animations_manager->scratch = &g_memory.transient;
	animations_manager->string_table = SUBSYSTEM(shared_data, StringTable);
	animations_manager->shared_data = shared_data;
	u32 needed = (u32)sizeof(animation_t) * (ANIMATIONS_MAX + 1);
	if(memory->used + needed > memory->size)
	{
		LOG(LogAnimation, Error, "No memory for the animations: %u bytes needed", needed);
		return false;
	}
	animations_manager->animations = push_array_zeroed(memory, ANIMATIONS_MAX + 1, animation_t);
	return true;
}

global_f animation_t*
AnimationsManagerAnimationOf(animations_manager_t *animations_manager, u32 handle)
{
	if(!animations_manager || !animations_manager->animations || (handle == 0) || (handle > ANIMATIONS_MAX) ||
	   NameIsNone(animations_manager->animations[handle].file))
	{
		return 0;
	}
	return &animations_manager->animations[handle];
}

/** The file, read and ready to play. False (logged): animation is then half written. */
internal_f b32
AnimationsManagerRead(animations_manager_t *animations_manager, asset_registry_t *asset_registry, name_t file, animation_t *animation)
{
	char error[SERIALIZER_ERROR_MAX];
	u64 write_time = 0;
	PlatformFileWriteTime(NameText(file), &write_time); // before: if it is written while it is read, it is read again
	if(!AnimationAssetLoad(animations_manager->scratch, NameText(file), animations_manager->string_table, animation, error) ||
	   !AnimationFindSheets(animation, asset_registry, animations_manager->scratch, error))
	{
		LOG(LogAnimation, Error, "%s cannot be played: %s", NameText(file), error);
		return false;
	}
	animation->file = file;
	animation->write_time = write_time;
	return true;
}

/** Its states' drawings, taken (b_take) or let go: they are held while somebody holds the animation. */
internal_f void
AnimationTakeSheets(animations_manager_t *animations_manager, animation_t *animation, b32 b_take)
{
	asset_manager_t *asset_manager = SUBSYSTEM(animations_manager->shared_data, AssetManager);
	for(u32 idx = 0;
		asset_manager && (idx < animation->state_count);
		++idx)
	{
		name_t source = animation->states[idx].source;
		if(NameIsNone(source))
		{
			continue;
		}
		if(b_take)
		{
			AssetManagerTexture(asset_manager, source);
		}
		else
		{
			AssetManagerRelease(animations_manager->shared_data, AssetType_Texture, AssetManagerTextureFind(asset_manager, source));
		}
	}
}

/** One more who holds it: the first one takes its drawings. */
internal_f void
AnimationTake(animations_manager_t *animations_manager, animation_t *animation)
{
	if(animation->ref_count == 0)
	{
		AnimationTakeSheets(animations_manager, animation, true);
	}
	++animation->ref_count;
}

global_f u32
AnimationsManagerGet(animations_manager_t *animations_manager, asset_registry_t *asset_registry, name_t file)
{
	if(!animations_manager || !animations_manager->animations || NameIsNone(file))
	{
		return 0;
	}
	u32 handle = 0;
	for(u32 idx = ANIMATIONS_MAX;
		idx > 0;
		--idx)
	{
		if(NameEquals(animations_manager->animations[idx].file, file))
		{
			AnimationTake(animations_manager, &animations_manager->animations[idx]);
			return idx;
		}
		if(NameIsNone(animations_manager->animations[idx].file))
		{
			handle = idx; // the first free one, at the end
		}
	}
	if(handle == 0)
	{
		LOG(LogAnimation, Error, "No room for another animation (%u at most), %s is not played", ANIMATIONS_MAX, NameText(file));
		return 0;
	}
	if(!AnimationsManagerRead(animations_manager, asset_registry, file, &animations_manager->animations[handle]))
	{
		animations_manager->animations[handle].file = NAME_NONE;
		return 0;
	}
	animations_manager->animations[handle].ref_count = 0;
	AnimationTake(animations_manager, &animations_manager->animations[handle]);
	return handle;
}

/////////////////////////////
/// PLAYING IT

global_f b32
AnimationPlayerSet(animation_t *animation, animation_player_t *player, u32 state)
{
	if(!AnimationFindState(animation, state))
	{
		return false;
	}
	*player = {};
	player->state = state;
	return true;
}

global_f void
AnimationPlayerReset(animation_t *animation, animation_player_t *player)
{
	*player = {};
	AnimationPlayerSet(animation, player, animation->initial);
}

global_f b32
AnimationPlayerAdvance(animation_t *animation, animation_player_t *player, f32 dt)
{
	animation_state_t *state = AnimationFindState(animation, player->state);
	if(!state || player->b_finished)
	{
		return false;
	}
	u32 state_before = player->state;
	u32 frame_before = player->frame;
	player->time += dt;

	// One that ends can be so short that the next one ends in this frame too. Bounded: two of them can go round for ever.
	for(u32 step = 0;
		step < ANIMATION_MAX_STATES;
		++step)
	{
		f32 length = (f32)state->frame_count / state->fps;
		if(player->time < length)
		{
			break;
		}
		if(state->b_loop)
		{
			player->time -= F32Floor(player->time / length) * length;
			break;
		}
		if(state->next == 0)
		{
			player->time = length;
			player->b_finished = true;
			break;
		}
		player->time -= length; // the time left is the next one's
		player->state = state->next;
		state = AnimationFindState(animation, state->next); // it exists: AnimationCheck
	}

	u32 frame = (player->time > 0.0f) ? (u32)(player->time * state->fps) : 0;
	player->frame = (frame < state->frame_count) ? frame : (state->frame_count - 1);
	return (player->state != state_before) || (player->frame != frame_before);
}

/////////////////////////////
/// THE COMPONENT

global_f void
AnimationComponentInit(void *component)
{
	*(animation_component_t*)component = {};
}

global_f b32
AnimationsManagerActorDrawing(animations_manager_t *animations_manager, actor_t *actor, name_t *out_source, animation_cell_t *out_cell)
{
	animation_component_t *component = ACTOR_FIND_COMPONENT(actor, Animation);
	animation_t *animation = (component && animations_manager) ? AnimationsManagerAnimationOf(animations_manager, component->handle) : 0;
	animation_state_t *state = animation ? AnimationFindState(animation, component->player.state) : 0;
	if(!state || NameIsNone(state->source))
	{
		return false;
	}
	*out_source = state->source;
	*out_cell = AnimationCell(state, component->player.frame);
	return true;
}

/** Takes the animation the component names (and lets go of the one it held), from its start; its sprites show it. */
internal_f void
AnimationComponentTake(engine_shared_data_t *shared_data, actor_t *actor, animation_component_t *component)
{
	u32 held = component->handle; // let go of after taking the new one: the same animation does not drop to 0 between
	component->handle = 0;
	component->player = {};
	if(!NameIsNone(component->animation))
	{
		asset_t *asset = SUBSYSTEM(shared_data, AssetRegistry) ? AssetRegistryFind(SUBSYSTEM(shared_data, AssetRegistry), component->animation) : 0;
		if(asset && (asset->type == AssetType_Animation))
		{
			component->handle = AnimationsManagerGet(SUBSYSTEM(shared_data, AnimationsManager), SUBSYSTEM(shared_data, AssetRegistry), component->animation);
		}
		else
		{
			LOG(LogAnimation, Warning, "%s is not an animation: it is not played", NameText(component->animation));
		}
	}
	AssetManagerRelease(shared_data, AssetType_Animation, held);
	animation_t *animation = AnimationsManagerAnimationOf(SUBSYSTEM(shared_data, AnimationsManager), component->handle);
	if(animation)
	{
		AnimationPlayerReset(animation, &component->player);
	}
	SpritesRefresh(shared_data, actor);
}

callback_f void
animation_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	AnimationComponentTake(shared_data, actor, (animation_component_t*)component);
}

callback_f void
animation_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	AnimationComponentTake(shared_data, actor, (animation_component_t*)component);
}

callback_f void
animation_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
	// Only its animation: the proxies are its Sprite's.
	animation_component_t *animation = (animation_component_t*)component;
	AssetManagerRelease(shared_data, AssetType_Animation, animation->handle);
	animation->handle = 0;
}

global_f b32
AnimationsManagerActorSetState(animations_manager_t *animations_manager, actor_manager_t *actor_manager, actor_handle_t handle, u32 state)
{
	actor_t *actor = actor_manager ? ActorManagerFindActor(actor_manager, handle) : 0;
	if(!actor)
	{
		LOG(LogAnimation, Warning, "AnimationsManagerActorSetState: the handle names no actor (0x%08x)", handle.value);
		return false;
	}
	animation_component_t *component = ACTOR_FIND_COMPONENT(actor, Animation);
	animation_t *animation = (component && animations_manager) ? AnimationsManagerAnimationOf(animations_manager, component->handle) : 0;
	if(!animation)
	{
		return false;
	}
	if(component->player.state == state)
	{
		return true;
	}
	if(!AnimationPlayerSet(animation, &component->player, state))
	{
		return false;
	}
	SpritesRefresh(actor_manager->shared_data, actor);
	return true;
}

global_f b32
AnimationsManagerActorState(animations_manager_t *animations_manager, actor_manager_t *actor_manager, actor_handle_t handle, u32 *out_state,
                            b32 *out_finished)
{
	actor_t *actor = actor_manager ? ActorManagerFindActor(actor_manager, handle) : 0;
	animation_component_t *component = actor ? ACTOR_FIND_COMPONENT(actor, Animation) : 0;
	if(!component || !animations_manager || !AnimationsManagerAnimationOf(animations_manager, component->handle))
	{
		return false; // not logged: it is how the caller knows who has one
	}
	if(out_state)
	{
		*out_state = component->player.state;
	}
	if(out_finished)
	{
		*out_finished = component->player.b_finished;
	}
	return true;
}

global_f void
AnimationsManagerUpdate(animations_manager_t *animations_manager, actor_manager_t *actor_manager, f32 dt)
{
	TRACE(AnimationsManagerUpdate);
	SCRATCH_ARENA(&g_memory.transient);
	u32 actor_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &actor_count);
	for(u32 idx = 0;
		idx < actor_count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
		animation_component_t *component = ACTOR_FIND_COMPONENT(actor, Animation);
		animation_t *animation = component ? AnimationsManagerAnimationOf(animations_manager, component->handle) : 0;
		// Most frames nothing changes: the renderer is only told when there is another drawing to show.
		if(animation && AnimationPlayerAdvance(animation, &component->player, dt))
		{
			SpritesRefresh(actor_manager->shared_data, actor);
		}
	}
}

global_f void
AnimationsManagerRestart(animations_manager_t *animations_manager, actor_manager_t *actor_manager)
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 actor_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &actor_count);
	for(u32 idx = 0;
		idx < actor_count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
		animation_component_t *component = ACTOR_FIND_COMPONENT(actor, Animation);
		animation_t *animation = component ? AnimationsManagerAnimationOf(animations_manager, component->handle) : 0;
		if(animation)
		{
			AnimationPlayerReset(animation, &component->player);
			SpritesRefresh(actor_manager->shared_data, actor);
		}
	}
}

/** The time of the file, if it is not the one that was read. One that is not there any more did not change. */
internal_f b32
AnimationFileChanged(animation_t *animation, u64 *write_time)
{
	return !NameIsNone(animation->file) && PlatformFileWriteTime(NameText(animation->file), write_time) &&
		(*write_time != animation->write_time);
}

global_f b32
AnimationsManagerChanged(animations_manager_t *animations_manager)
{
	for(u32 handle = 1;
		animations_manager->animations && (handle <= ANIMATIONS_MAX);
		++handle)
	{
		u64 write_time = 0;
		if(AnimationFileChanged(&animations_manager->animations[handle], &write_time))
		{
			return true;
		}
	}
	return false;
}

/** The actors that play it, after it changed: what they were doing may not be there any more. */
internal_f void
AnimationRefreshActors(animation_t *animation, u32 handle, actor_manager_t *actor_manager)
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 actor_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &actor_count);
	for(u32 idx = 0;
		idx < actor_count;
		++idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[idx]);
		animation_component_t *component = ACTOR_FIND_COMPONENT(actor, Animation);
		if(!component || (component->handle != handle))
		{
			continue;
		}
		if(AnimationFindState(animation, component->player.state))
		{
			component->player.b_finished = false;
			AnimationPlayerAdvance(animation, &component->player, 0.0f); // within the drawings it has now
		}
		else
		{
			AnimationPlayerReset(animation, &component->player);
		}
		SpritesRefresh(actor_manager->shared_data, actor);
	}
}

global_f u32
AnimationsManagerReload(animations_manager_t *animations_manager, asset_registry_t *asset_registry, actor_manager_t *actor_manager, u32 *failed)
{
	u32 reloaded = 0;
	*failed = 0;
	for(u32 handle = 1;
		animations_manager->animations && (handle <= ANIMATIONS_MAX);
		++handle)
	{
		animation_t *animation = &animations_manager->animations[handle];
		u64 write_time = 0;
		if(!AnimationFileChanged(animation, &write_time))
		{
			continue;
		}
		animation_t read;
		if(!AnimationsManagerRead(animations_manager, asset_registry, animation->file, &read))
		{
			animation->write_time = write_time; // not again until it is written again
			++*failed;
			continue;
		}
		// Its drawings may be others now: the held ones change with it.
		u32 ref_count = animation->ref_count;
		if(ref_count > 0)
		{
			AnimationTakeSheets(animations_manager, animation, false);
		}
		*animation = read;
		animation->ref_count = ref_count;
		if(ref_count > 0)
		{
			AnimationTakeSheets(animations_manager, animation, true);
		}
		AnimationRefreshActors(animation, handle, actor_manager);
		LOG(LogAnimation, Log, "%s changed: read again", NameText(animation->file));
		++reloaded;
	}
	return reloaded;
}

global_f void
AnimationAssetRelease(engine_shared_data_t *shared_data, u32 handle)
{
	animations_manager_t *animations_manager = SUBSYSTEM(shared_data, AnimationsManager);
	animation_t *animation = AnimationsManagerAnimationOf(animations_manager, handle);
	if(!animation)
	{
		return;
	}
	if(animation->ref_count == 0)
	{
		LOG(LogAnimation, Warning, "Let go of %s more times than it was taken", NameText(animation->file));
		return;
	}
	--animation->ref_count;
	if(animation->ref_count == 0)
	{
		AnimationTakeSheets(animations_manager, animation, false); // its drawings go with the level change too, if nobody else holds them
	}
}

global_f u32
AnimationAssetUnloadUnused(engine_shared_data_t *shared_data)
{
	animations_manager_t *animations_manager = SUBSYSTEM(shared_data, AnimationsManager);
	u32 unloaded = 0;
	for(u32 handle = 1;
		animations_manager && animations_manager->animations && (handle <= ANIMATIONS_MAX);
		++handle)
	{
		animation_t *animation = &animations_manager->animations[handle];
		if(!NameIsNone(animation->file) && (animation->ref_count == 0))
		{
			animation->file = NAME_NONE;
			++unloaded;
		}
	}
	return unloaded;
}
