/* date = December 17th 2026 */

#define SCENE_FILE_MAX_SIZE Kilobyte(256) // text of the biggest scene we write

internal_f void
SceneFileWarnUnknownKey(serializer_reader_t *reader, serializer_token_t key, char *where)
{
	MAYORANA_LOG("Scene file: line %u: unknown '%.*s' in %s, skipped", key.line, (int)key.length, key.text, where);
	reader->warning_count += 1;
	SerializerSkipValue(reader);
}

internal_f b32
SceneFileReadComponent(serializer_reader_t *reader, scene_actor_desc_t *actor)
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

	if(actor->component_count >= SCENE_MAX_COMPONENTS_PER_ACTOR)
	{
		SerializerReaderFail(reader, "too many components in this actor (SCENE_MAX_COMPONENTS_PER_ACTOR)", name);
		return false;
	}

	// Defaults first: whatever the file does not say keeps the value the component starts with.
	scene_component_desc_t *component = &actor->components[actor->component_count];
	component->type = type->type;
	type->init(component->data);

	if(!SerializerReadValue(reader, type->meta_type, component->data))
	{
		return false;
	}

	actor->component_count += 1;
	return true;
}

internal_f b32
SceneFileReadActor(serializer_reader_t *reader, scene_desc_t *scene, serializer_token_t actor_key)
{
	if(scene->actor_count >= SCENE_MAX_ACTORS)
	{
		SerializerReaderFail(reader, "too many actors (SCENE_MAX_ACTORS)", actor_key);
		return false;
	}

	scene_actor_desc_t *actor = &scene->actors[scene->actor_count];
	actor->transform = TransformIdentity();
	actor->component_count = 0;

	if(!SerializerReadBlockBegin(reader))
	{
		return false;
	}

	serializer_token_t key;
	while(SerializerReadKey(reader, &key))
	{
		if(SerializerTokenEquals(key, "transform"))
		{
			if(!SerializerReadValue(reader, MetaType_transform_t, &actor->transform))
			{
				return false;
			}
		}
		else if(SerializerTokenEquals(key, "component"))
		{
			if(!SceneFileReadComponent(reader, actor))
			{
				return false;
			}
		}
		else
		{
			SceneFileWarnUnknownKey(reader, key, "actor");
		}
	}

	if(!SerializerReadBlockEnd(reader))
	{
		return false;
	}

	scene->actor_count += 1;
	return true;
}

global_f b32
SceneFileRead(serializer_reader_t *reader, scene_desc_t *scene)
{
	CameraIsometricInit(&scene->camera, { 0.0f, 0.0f, 0.0f });
	scene->actor_count = 0;

	serializer_token_t key;
	while(SerializerReadKey(reader, &key))
	{
		if(SerializerTokenEquals(key, "camera"))
		{
			if(!SerializerReadValue(reader, MetaType_camera_t, &scene->camera))
			{
				return false;
			}
		}
		else if(SerializerTokenEquals(key, "actor"))
		{
			if(!SceneFileReadActor(reader, scene, key))
			{
				return false;
			}
		}
		else
		{
			SceneFileWarnUnknownKey(reader, key, "the scene");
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
	CameraUpdate(&scene->camera);
	scene->warning_count = reader->warning_count;
	return true;
}

global_f void
SceneFileWrite(serializer_writer_t *writer, scene_desc_t *scene)
{
	SerializerWriteValue(writer, "camera", MetaType_camera_t, &scene->camera);

	for(u32 actor_idx = 0;
		actor_idx < scene->actor_count;
		++actor_idx)
	{
		scene_actor_desc_t *actor = &scene->actors[actor_idx];
		SerializerWriteBlockBegin(writer, "actor", 0);
		SerializerWriteValue(writer, "transform", MetaType_transform_t, &actor->transform);

		for(u32 component_idx = 0;
			component_idx < actor->component_count;
			++component_idx)
		{
			scene_component_desc_t *component = &actor->components[component_idx];
			component_type_desc_t *type = ComponentFindType(component->type);
			SerializerWriteBlockBegin(writer, "component", type->name);
			SerializerWriteMembers(writer, type->meta_type, component->data);
			SerializerWriteBlockEnd(writer);
		}

		SerializerWriteBlockEnd(writer);
	}
}

internal_f void
SceneFileCopyError(char *error, char *message)
{
	u32 idx = 0;
	while(message[idx] && (idx + 1 < SERIALIZER_ERROR_MAX))
	{
		error[idx] = message[idx];
		++idx;
	}
	error[idx] = 0;
}

global_f b32
SceneFileLoad(arena_t *scratch_arena, char *path, string_table_t *strings, scene_desc_t *scene, char *error)
{
	error[0] = 0;

	// The file text is only needed while parsing: strings end up in the string table, the rest in scene.
	SCRATCH_ARENA(scratch_arena);

	buffer_t file = {};
	if(!SerializerDiskRead(temp_arena, path, &file))
	{
		SceneFileCopyError(error, "could not read the file");
		return false;
	}

	serializer_reader_t reader = SerializerReaderBegin(file, strings);
	if(!SceneFileRead(&reader, scene))
	{
		SceneFileCopyError(error, reader.error);
		return false;
	}

	return true;
}

global_f b32
SceneFileSave(arena_t *scratch_arena, char *path, scene_desc_t *scene)
{
	SCRATCH_ARENA(scratch_arena);

	serializer_writer_t writer = SerializerWriterBegin(temp_arena, SCENE_FILE_MAX_SIZE);
	SceneFileWrite(&writer, scene);
	if(writer.b_error)
	{
		return false;
	}

	return SerializerDiskWrite(path, SerializerWriterResult(&writer));
}

global_f b32
SceneInstantiate(scene_desc_t *scene, actor_manager_t *manager, camera_t *camera)
{
	for(u32 actor_idx = 0;
		actor_idx < scene->actor_count;
		++actor_idx)
	{
		scene_actor_desc_t *desc = &scene->actors[actor_idx];

		// +1: ActorAttachComponent always keeps one slot free.
		actor_t *actor = ActorManagerCreateActor(manager, &desc->transform, SCENE_MAX_COMPONENTS_PER_ACTOR + 1);
		if(!actor)
		{
			MAYORANA_LOG("SceneInstantiate: out of actors at actor %u", actor_idx);
			return false;
		}

		for(u32 component_idx = 0;
			component_idx < desc->component_count;
			++component_idx)
		{
			scene_component_desc_t *component = &desc->components[component_idx];
			component_type_desc_t *type = ComponentFindType(component->type);
			ActorAttachComponent(actor, component->data, type->size, type->type, type->on_attached);
		}
	}

	*camera = scene->camera;
	return true;
}

global_f b32
SceneCapture(actor_manager_t *manager, camera_t *camera, scene_desc_t *scene)
{
	scene->camera = *camera;
	scene->actor_count = 0;

	u32 live_count = ActorManagerLiveCount(manager);
	for(u32 actor_idx = 0;
		actor_idx < live_count;
		++actor_idx)
	{
		actor_t *actor = ActorManagerLiveActor(manager, actor_idx);
		scene_actor_desc_t *desc = &scene->actors[scene->actor_count++];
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

			if(desc->component_count >= SCENE_MAX_COMPONENTS_PER_ACTOR)
			{
				MAYORANA_LOG("SceneCapture: actor %u has more than SCENE_MAX_COMPONENTS_PER_ACTOR components", actor->id);
				return false;
			}

			// The whole struct, runtime fields included: the writer only saves the reflected ones.
			scene_component_desc_t *out = &desc->components[desc->component_count++];
			out->type = type->type;
			bytes_copy(out->data, component->component, type->size);
		}
	}
	return true;
}

global_f b32
LiveSceneLoad(live_scene_t *live, char *path, arena_t *scratch_arena, string_table_t *strings,
			  actor_manager_t *actors, camera_t *camera)
{
	live->path = path;
	live->state = LiveScene_Failed;
	CameraIsometricInit(camera, { 0.0f, 0.0f, 0.0f });

	// scene_desc_t holds every actor slot: too big for the stack, and only needed until the actors exist.
	SCRATCH_ARENA(scratch_arena);
	scene_desc_t *scene = push_struct(temp_arena, scene_desc_t);

	char error[SERIALIZER_ERROR_MAX];
	if(!SceneFileLoad(temp_arena, path, strings, scene, error))
	{
		// Nothing was created: an empty map and the default camera, and the log says why.
		MAYORANA_LOG("Scene: could not load %s: %s", path, error);
		return false;
	}

	if(!SceneInstantiate(scene, actors, camera))
	{
		MAYORANA_LOG("Scene: %s has more actors than fit, some are missing", path);
		return false;
	}

	if(scene->warning_count > 0)
	{
		live->state = LiveScene_LoadedWithWarnings;
		MAYORANA_LOG("Scene: %s has %u unknown keys (skipped, see above): it will not be saved over, they would be lost",
					 path, scene->warning_count);
	}
	else
	{
		live->state = LiveScene_Loaded;
	}
	return true;
}

global_f b32
LiveSceneSave(live_scene_t *live, arena_t *scratch_arena, actor_manager_t *actors, camera_t *camera)
{
	if(live->state != LiveScene_Loaded)
	{
		char *reason = (live->state == LiveScene_LoadedWithWarnings) ?
			"it has unknown keys that would be lost: fix the file by hand" :
			"it did not load: saving would replace the file with what is on screen";
		MAYORANA_LOG("Scene: NOT saved, %s (%s)", reason, live->path ? live->path : "no file");
		return false;
	}

	SCRATCH_ARENA(scratch_arena);
	scene_desc_t *scene = push_struct(temp_arena, scene_desc_t);
	if(!SceneCapture(actors, camera, scene) || !SceneFileSave(temp_arena, live->path, scene))
	{
		MAYORANA_LOG("Scene: could NOT save %s", live->path);
		return false;
	}
	MAYORANA_LOG("Scene: saved %s", live->path);
	return true;
}
