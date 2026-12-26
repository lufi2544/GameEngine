/* date = December 17th 2026 */

internal_f void
LevelFileWarnUnknownKey(serializer_reader_t *reader, serializer_token_t key, char *where)
{
	LOG(LogLevel, Warning, "Line %u: unknown '%.*s' in %s, skipped", key.line, (int)key.length, key.text, where);
	reader->warning_count += 1;
	SerializerSkipValue(reader);
}

/** b_read: which of its components are of the file already; the others are its type's, and wait for what it has different. */
internal_f b32
LevelFileReadComponent(serializer_reader_t *reader, level_actor_desc_t *actor, b32 *b_read)
{
	serializer_token_t name;
	if(!SerializerReadWord(reader, &name))
	{
		return false;
	}

	component_type_desc_t *type = ComponentFindTypeByName(name.text, name.length);
	if(!type)
	{
		SerializerReaderFail(reader, "unknown component", name);
		return false;
	}

	// The next one of its type: only what the file says changes.
	for(u32 idx = 0;
		idx < actor->component_count;
		++idx)
	{
		if(!b_read[idx] && (actor->components[idx].type == type->type))
		{
			b_read[idx] = true;
			return SerializerReadValue(reader, type->meta_type, actor->components[idx].data);
		}
	}

	if(actor->component_count >= LEVEL_MAX_COMPONENTS_PER_ACTOR)
	{
		SerializerReaderFail(reader, "too many components in this actor (LEVEL_MAX_COMPONENTS_PER_ACTOR)", name);
		return false;
	}

	// Defaults first: whatever the file does not say keeps the value the component starts with.
	level_component_desc_t *component = &actor->components[actor->component_count];
	component->type = type->type;
	ComponentTypeInit(type, component->data);

	if(!SerializerReadValue(reader, type->meta_type, component->data))
	{
		return false;
	}

	b_read[actor->component_count] = true;
	actor->component_count += 1;
	return true;
}

/** "without Obstacle": the last one of those that comes from its type goes. */
internal_f b32
LevelFileReadWithout(serializer_reader_t *reader, level_actor_desc_t *actor, b32 *b_read)
{
	serializer_token_t name;
	if(!SerializerReadWord(reader, &name))
	{
		return false;
	}
	component_type_desc_t *type = ComponentFindTypeByName(name.text, name.length);
	if(!type)
	{
		SerializerReaderFail(reader, "unknown component", name);
		return false;
	}
	for(u32 idx = actor->component_count;
		idx > 0;
		--idx)
	{
		if(b_read[idx - 1] || (actor->components[idx - 1].type != type->type))
		{
			continue;
		}
		for(u32 next = idx;
			next < actor->component_count;
			++next)
		{
			actor->components[next - 1] = actor->components[next];
			b_read[next - 1] = b_read[next];
		}
		actor->component_count -= 1;
		b_read[actor->component_count] = false;
		return true;
	}
	return true; // its type does not have it any more: nothing to take away
}

/** "based_on" and its asset: from here on the actor is what the type says, and the rest of the block is what it has different. */
internal_f b32
LevelFileReadBasedOn(serializer_reader_t *reader, level_actor_desc_t *actor, actor_types_t *actor_types, b32 *b_missing_type)
{
	if(!SerializerReadNameValue(reader, &actor->type))
	{
		return false;
	}
	if(actor->component_count > 0)
	{
		SerializerReaderFail(reader, "based_on goes before the components", SerializerPeekToken(reader));
		return false;
	}
	level_actor_desc_t *actor_type = ActorTypesFind(actor_types, actor->type);
	if(!actor_type)
	{
		if(b_missing_type)
		{
			*b_missing_type = true;
		}
		return true; // logged: only what the file says is left of it
	}
	actor->component_count = actor_type->component_count;
	bytes_copy(actor->components, actor_type->components, (u32)(sizeof(level_component_desc_t) * actor_type->component_count));
	return true;
}

global_f b32
LevelActorRead(serializer_reader_t *reader, level_actor_desc_t *actor, actor_types_t *actor_types, b32 *b_missing_type)
{
	b32 b_read[LEVEL_MAX_COMPONENTS_PER_ACTOR] = {};
	actor->name = NAME_NONE;
	actor->type = NAME_NONE;
	actor->transform = TransformIdentity();
	actor->component_count = 0;

	if(!SerializerReadBlockBegin(reader))
	{
		return false;
	}

	serializer_token_t key;
	while(SerializerReadKey(reader, &key))
	{
		if(SerializerTokenEquals(key, "name"))
		{
			if(!SerializerReadNameValue(reader, &actor->name))
			{
				return false;
			}
		}
		else if(SerializerTokenEquals(key, "type"))
		{
			if(!SerializerReadNameValue(reader, &actor->type))
			{
				return false;
			}
		}
		else if(actor_types && SerializerTokenEquals(key, "based_on"))
		{
			if(!LevelFileReadBasedOn(reader, actor, actor_types, b_missing_type))
			{
				return false;
			}
		}
		else if(actor_types && SerializerTokenEquals(key, "without"))
		{
			if(!LevelFileReadWithout(reader, actor, b_read))
			{
				return false;
			}
		}
		else if(SerializerTokenEquals(key, "transform"))
		{
			if(!SerializerReadValue(reader, MetaType_transform_t, &actor->transform))
			{
				return false;
			}
		}
		else if(SerializerTokenEquals(key, "component"))
		{
			if(!LevelFileReadComponent(reader, actor, b_read))
			{
				return false;
			}
		}
		else
		{
			LevelFileWarnUnknownKey(reader, key, "actor");
		}
	}

	return SerializerReadBlockEnd(reader);
}

internal_f b32
LevelFileReadActor(serializer_reader_t *reader, level_desc_t *level, serializer_token_t actor_key, actor_types_t *actor_types)
{
	if(level->actor_count >= level->actor_capacity)
	{
		SerializerReaderFail(reader, "too many actors (limits.max_actors of the configuration)", actor_key);
		return false;
	}
	b32 b_missing_type = false;
	if(!LevelActorRead(reader, &level->actors[level->actor_count], actor_types, &b_missing_type))
	{
		return false;
	}
	level->missing_type_count += b_missing_type ? 1 : 0;
	level->actor_count += 1;
	return true;
}

global_f u64
LevelDescMemoryFor(u32 actor_capacity)
{
	return sizeof(level_desc_t) + (u64)actor_capacity * sizeof(level_actor_desc_t) + 64; // and what aligning may take
}

global_f level_desc_t*
LevelDescCreate(arena_t *arena, u32 actor_capacity)
{
	// push_size asserts when the arena is full: checked first, it fails softly.
	if(arena->used + LevelDescMemoryFor(actor_capacity) > arena->size)
	{
		LOG(LogLevel, Error, "No room for a level of %u actors (%llu bytes)", actor_capacity, LevelDescMemoryFor(actor_capacity));
		return 0;
	}
	level_desc_t *level = push_struct_zeroed(arena, level_desc_t);
	level->actors = push_array(arena, actor_capacity, level_actor_desc_t);
	level->actor_capacity = actor_capacity;
	CameraIsometricInit(&level->camera, { 0.0f, 0.0f, 0.0f });
	level->lighting = LightingDefault();
	return level;
}

global_f b32
LevelDescCopy(level_desc_t *dest, level_desc_t *src)
{
	if(src->actor_count > dest->actor_capacity)
	{
		LOG(LogLevel, Error, "LevelDescCopy: %u actors and room for %u", src->actor_count, dest->actor_capacity);
		return false;
	}
	dest->camera = src->camera;
	dest->lighting = src->lighting;
	dest->game_mode = src->game_mode;
	dest->actor_count = src->actor_count;
	dest->warning_count = src->warning_count;
	dest->missing_type_count = src->missing_type_count;
	bytes_copy(dest->actors, src->actors, (u32)(sizeof(level_actor_desc_t) * src->actor_count));
	return true;
}

global_f b32
LevelFileRead(serializer_reader_t *reader, level_desc_t *level, actor_types_t *actor_types)
{
	CameraIsometricInit(&level->camera, { 0.0f, 0.0f, 0.0f });
	level->lighting = LightingDefault();
	level->game_mode = NAME_NONE;
	level->actor_count = 0;
	level->missing_type_count = 0;

	serializer_token_t key;
	while(SerializerReadKey(reader, &key))
	{
		if(SerializerTokenEquals(key, "camera"))
		{
			if(!SerializerReadValue(reader, MetaType_camera_t, &level->camera))
			{
				return false;
			}
		}
		else if(SerializerTokenEquals(key, "lighting"))
		{
			if(!SerializerReadValue(reader, MetaType_lighting_t, &level->lighting))
			{
				return false;
			}
			LightingClamp(&level->lighting);
		}
		else if(SerializerTokenEquals(key, "game_mode"))
		{
			if(!SerializerReadNameValue(reader, &level->game_mode))
			{
				return false;
			}
		}
		else if(SerializerTokenEquals(key, "actor"))
		{
			if(!LevelFileReadActor(reader, level, key, actor_types))
			{
				return false;
			}
		}
		else
		{
			LevelFileWarnUnknownKey(reader, key, "the level");
		}
	}

	if(reader->b_error)
	{
		return false;
	}

	// SerializerReadKey also stops at a '}': at the top level that one has no '{'.
	if(!SerializerReaderAtEnd(reader))
	{
		SerializerReaderFail(reader, "'}' without its '{'", SerializerPeekToken(reader));
		return false;
	}

	// The file only has target and zoom: position and the rest come from them.
	CameraUpdate(&level->camera);
	level->warning_count = reader->warning_count;
	return true;
}

global_f void
LevelActorWriteMembers(serializer_writer_t *writer, level_actor_desc_t *actor)
{
	// Only if it has them: actors without a name or a type stay as they were.
	if(!NameIsNone(actor->name))
	{
		SerializerWriteNameValue(writer, "name", actor->name);
	}
	if(!NameIsNone(actor->type))
	{
		SerializerWriteNameValue(writer, "type", actor->type);
	}
	SerializerWriteValue(writer, "transform", MetaType_transform_t, &actor->transform);

	for(u32 component_idx = 0;
		component_idx < actor->component_count;
		++component_idx)
	{
		level_component_desc_t *component = &actor->components[component_idx];
		component_type_desc_t *type = ComponentFindType(component->type);
		SerializerWriteBlockBegin(writer, "component", type->name);
		SerializerWriteMembers(writer, type->meta_type, component->data);
		SerializerWriteBlockEnd(writer);
	}
}

global_f void
LevelFileWrite(serializer_writer_t *writer, level_desc_t *level, actor_types_t *actor_types)
{
	SerializerWriteValue(writer, "camera", MetaType_camera_t, &level->camera);
	// Only if it has one: levels without it stay as they were.
	if(!LightingIsDefault(&level->lighting))
	{
		SerializerWriteValue(writer, "lighting", MetaType_lighting_t, &level->lighting);
	}
	if(!NameIsNone(level->game_mode))
	{
		SerializerWriteNameValue(writer, "game_mode", level->game_mode);
	}

	for(u32 actor_idx = 0;
		actor_idx < level->actor_count;
		++actor_idx)
	{
		level_actor_desc_t *actor = &level->actors[actor_idx];
		level_actor_desc_t *actor_type = (actor_types && !NameIsNone(actor->type)) ? ActorTypesFind(actor_types, actor->type) : 0;
		SerializerWriteBlockBegin(writer, "actor", 0);
		if(actor_type)
		{
			if(!NameIsNone(actor->name))
			{
				SerializerWriteNameValue(writer, "name", actor->name);
			}
			SerializerWriteNameValue(writer, "based_on", actor->type);
			SerializerWriteValue(writer, "transform", MetaType_transform_t, &actor->transform);
			ActorDescWriteDifferences(writer, actor, actor_type);
		}
		else
		{
			LevelActorWriteMembers(writer, actor);
		}
		SerializerWriteBlockEnd(writer);
	}
}

global_f b32
LevelFileLoad(arena_t *scratch_arena, char *path, engine_shared_data_t *shared_data, level_desc_t *level, char *error)
{
	error[0] = 0;

	// The file text is only needed while parsing: strings end up in the string table, the rest in level.
	SCRATCH_ARENA(scratch_arena);

	buffer_t file = {};
	if(!SerializerDiskRead(temp_arena, path, &file))
	{
		SerializerCopyError(error, "could not read the file");
		return false;
	}

	serializer_reader_t reader = SerializerReaderBegin(file, SUBSYSTEM(shared_data, StringTable));
	actor_types_t actor_types = { shared_data, temp_arena };
	if(!LevelFileRead(&reader, level, &actor_types))
	{
		SerializerCopyError(error, reader.error);
		return false;
	}

	return true;
}

global_f b32
LevelFileSave(arena_t *scratch_arena, char *path, level_desc_t *level, engine_shared_data_t *shared_data)
{
	SCRATCH_ARENA(scratch_arena);

	serializer_writer_t writer = SerializerWriterBegin(temp_arena, LEVEL_FILE_MAX_SIZE);
	actor_types_t actor_types = { shared_data, temp_arena };
	LevelFileWrite(&writer, level, shared_data ? &actor_types : 0);
	if(writer.b_error)
	{
		return false;
	}

	return SerializerDiskWrite(path, SerializerWriterResult(&writer));
}

global_f b32
LevelInstantiate(level_desc_t *level, actor_manager_t *actor_manager, camera_t *camera, lighting_t *lighting, name_t *game_mode)
{
	for(u32 actor_idx = 0;
		actor_idx < level->actor_count;
		++actor_idx)
	{
		level_actor_desc_t *desc = &level->actors[actor_idx];

		actor_t *actor = ActorManagerFindActor(actor_manager, ActorManagerCreateActor(actor_manager, &desc->transform));
		if(!actor)
		{
			LOG(LogLevel, Error, "LevelInstantiate: out of actors at actor %u", actor_idx);
			return false;
		}
		LevelActorApply(actor_manager, actor->handle, desc);
	}

	*camera = level->camera;
	*lighting = level->lighting;
	if(game_mode)
	{
		*game_mode = level->game_mode;
	}
	return true;
}

global_f b32
LevelActorCapture(actor_t *actor, level_actor_desc_t *desc)
{
	desc->name = actor->name;
	desc->type = actor->type;
	desc->transform = actor->transform;
	desc->component_count = 0;

	for(u32 component_idx = 0;
		component_idx < actor->components_num;
		++component_idx)
	{
		component_memory_t *component = &actor->components[component_idx];
		component_type_desc_t *type = ComponentFindType(component->type);
		if(!type || (type->meta_type == MetaType_none))
		{
			// Not a component that can live in a file.
			continue;
		}

		if(desc->component_count >= LEVEL_MAX_COMPONENTS_PER_ACTOR)
		{
			LOG(LogLevel, Warning, "LevelCapture: actor %u has more than LEVEL_MAX_COMPONENTS_PER_ACTOR components", actor->id);
			return false;
		}

		// Only what is saved: the runtime fields (proxies) stay at their defaults, so instantiating this again
		// (Play / Stop snapshot, undo) never points at the live actor's proxies.
		level_component_desc_t *out = &desc->components[desc->component_count++];
		out->type = type->type;
		ComponentCopySaved(type, out->data, component->component);
	}
	return true;
}

global_f b32
LevelCapture(actor_manager_t *actor_manager, camera_t *camera, lighting_t *lighting, name_t game_mode, level_desc_t *level)
{
	level->camera = *camera;
	level->lighting = *lighting;
	level->game_mode = game_mode;
	level->actor_count = 0;

	SCRATCH_ARENA(&g_memory.transient);
	u32 live_count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &live_count);
	for(u32 actor_idx = 0;
		actor_idx < live_count;
		++actor_idx)
	{
		actor_t *actor = ActorManagerFindActor(actor_manager, alive[actor_idx]);
		if(ActorManagerActorFlags(actor_manager, alive[actor_idx]) & ActorFlag_Spawned)
		{
			continue; // the game's: made again each time
		}
		if(level->actor_count >= level->actor_capacity)
		{
			LOG(LogLevel, Error, "LevelCapture: more actors than the level has room for (%u)", level->actor_capacity);
			return false;
		}
		if(!LevelActorCapture(actor, &level->actors[level->actor_count++]))
		{
			return false;
		}
	}
	return true;
}

global_f actor_handle_t
ActorManagerSpawnActor(actor_manager_t *actor_manager, char *asset, transform_t *transform)
{
	static level_actor_desc_t desc; // big for the stack; engine thread only
	char error[SERIALIZER_ERROR_MAX];
	b32 b_read = asset && ActorAssetLoad(actor_manager->shared_data, asset, &desc, error);
	if(!b_read)
	{
		LOG(LogActor, Error, "Could not spawn %s: %s", asset ? asset : "(no asset)", asset ? error : "");
		return ACTOR_HANDLE_NONE;
	}
	Vec3Add(desc.transform.position, transform->position, &desc.transform.position);
	Vec3Add(desc.transform.rotation, transform->rotation, &desc.transform.rotation);
	desc.type = NameFromText(SUBSYSTEM(actor_manager->shared_data, StringTable), asset);
	actor_handle_t handle = ActorManagerCreateActor(actor_manager, &desc.transform);
	if(ActorHandleIsNone(handle))
	{
		LOG(LogActor, Error, "Could not spawn %s: no free actor (limits.max_actors %u)", asset, actor_manager->max_actors);
		return ACTOR_HANDLE_NONE;
	}
	LevelActorApply(actor_manager, handle, &desc);
	ActorManagerActorAddFlags(actor_manager, handle, ActorFlag_Spawned);
	return handle;
}

global_f void
LevelActorApply(actor_manager_t *actor_manager, actor_handle_t handle, level_actor_desc_t *desc)
{
	actor_t *actor = ActorManagerFindActor(actor_manager, handle);
	if(!actor)
	{
		LOG(LogLevel, Warning, "LevelActorApply: the handle names no actor (0x%08x)", handle.value);
		return;
	}
	actor->name = desc->name;
	actor->type = desc->type;
	if(!bytes_compare(&actor->transform, &desc->transform, sizeof(transform_t)))
	{
		ActorManagerActorSetTransform(actor_manager, handle, &desc->transform);
	}

	// The components that are still the same type in the same place.
	u32 keep = 0;
	while((keep < actor->components_num) && (keep < desc->component_count) &&
	      (actor->components[keep].type == desc->components[keep].type))
	{
		++keep;
	}

	while(actor->components_num > keep)
	{
		ActorManagerActorRemoveComponent(actor_manager, handle, actor->components_num - 1);
	}

	for(u32 idx = 0;
		idx < keep;
		++idx)
	{
		component_type_desc_t *type = ComponentFindType(desc->components[idx].type);
		void *live = actor->components[idx].component;
		if(!type || (type->meta_type == MetaType_none) ||
		   SerializerMembersEqual(type->meta_type, live, desc->components[idx].data))
		{
			continue;
		}
		SerializerCopyMembers(type->meta_type, live, desc->components[idx].data);
		if(type->on_changed)
		{
			type->on_changed(actor_manager->shared_data, actor, live);
		}
	}

	for(u32 idx = keep;
		idx < desc->component_count;
		++idx)
	{
		ActorManagerActorAddComponent(actor_manager, handle, desc->components[idx].type, desc->components[idx].data);
	}
}

global_f b32
LiveLevelLoad(live_level_t *live, char *path, arena_t *scratch_arena, engine_shared_data_t *shared_data,
			  actor_manager_t *actor_manager, camera_t *camera, lighting_t *lighting, name_t *game_mode)
{
	live->path = path;
	live->state = LiveLevel_Failed;
	CameraIsometricInit(camera, { 0.0f, 0.0f, 0.0f });
	*lighting = LightingDefault();
	if(game_mode)
	{
		*game_mode = NAME_NONE;
	}

	// level_desc_t holds every actor slot: too big for the stack, and only needed until the actors exist.
	SCRATCH_ARENA(scratch_arena);
	level_desc_t *level = LevelDescCreate(temp_arena, actor_manager->max_actors);
	if(!level)
	{
		return false;
	}

	char error[SERIALIZER_ERROR_MAX];
	if(!LevelFileLoad(temp_arena, path, shared_data, level, error))
	{
		// Nothing was created: an empty map and the default camera, and the log says why.
		LOG(LogLevel, Error, "Could not load %s: %s", path, error);
		return false;
	}

	return LiveLevelMake(live, path, level, actor_manager, camera, lighting, game_mode);
}

global_f b32
LiveLevelMake(live_level_t *live, char *path, level_desc_t *level, actor_manager_t *actor_manager, camera_t *camera,
              lighting_t *lighting, name_t *game_mode)
{
	live->path = path;
	live->state = LiveLevel_Failed;
	if(!LevelInstantiate(level, actor_manager, camera, lighting, game_mode))
	{
		LOG(LogLevel, Error, "%s has more actors than fit, some are missing", path ? path : "The new level");
		return false;
	}

	if(!path)
	{
		live->state = LiveLevel_New;
	}
	else if(level->warning_count > 0)
	{
		live->state = LiveLevel_LoadedWithWarnings;
		LOG(LogLevel, Warning, "%s has %u unknown keys (skipped, see above): it will not be saved over, they would be lost",
					 path, level->warning_count);
	}
	else if(level->missing_type_count > 0)
	{
		live->state = LiveLevel_LoadedWithoutTypes;
		LOG(LogLevel, Warning, "%s has %u actors whose type could not be read (see above): it will not be saved over, what comes from it would be lost",
		    path, level->missing_type_count);
	}
	else
	{
		live->state = LiveLevel_Loaded;
	}
	return true;
}

global_f b32
LiveLevelSave(live_level_t *live, arena_t *scratch_arena, actor_manager_t *actor_manager, camera_t *camera, lighting_t *lighting,
              name_t game_mode, char **reason)
{
	char *unused_reason;
	reason = reason ? reason : &unused_reason;
	*reason = 0;
	if(live->state != LiveLevel_Loaded)
	{
		*reason = "it did not load: saving would replace the file with what is on screen";
		if(live->state == LiveLevel_LoadedWithWarnings)
		{
			*reason = "it has unknown keys that would be lost: fix the file by hand";
		}
		else if(live->state == LiveLevel_LoadedWithoutTypes)
		{
			*reason = "the type of an actor could not be read, and what comes from it would be lost: see the log (F1)";
		}
		else if(live->state == LiveLevel_New)
		{
			*reason = "the level has no file yet: with nothing selected, write its Name and press Save as";
		}
		LOG(LogLevel, Error, "NOT saved, %s (%s)", *reason, live->path ? live->path : "no file");
		return false;
	}

	SCRATCH_ARENA(scratch_arena);
	level_desc_t *level = LevelDescCreate(temp_arena, actor_manager->max_actors);
	if(!level || !LevelCapture(actor_manager, camera, lighting, game_mode, level) || 
	   !LevelFileSave(temp_arena, live->path, level, actor_manager->shared_data))
	{
		*reason = "the file could not be written";
		LOG(LogLevel, Error, "Could NOT save %s", live->path);
		return false;
	}
	LOG(LogLevel, Log, "Saved %s", live->path);
	return true;
}
