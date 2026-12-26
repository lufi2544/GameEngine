/* date = December 26th 2026 */

/* gameplay_tags.h. */

internal_f void
TagsOnChanged(engine_shared_data_t *shared_data, actor_t *actor, tags_component_t *tags)
{
	// Nothing to show (not 0, so the editor lets it be edited).
}

/////////////////////
//// Their text

global_f b32
GameplayTagIsValid(char *text)
{
	u32 length = cstr_size(text);
	if((length == 0) || (length >= GAMEPLAY_TAG_LENGTH_MAX))
	{
		return false;
	}
	for(u32 idx = 0;
		idx < length;
		++idx)
	{
		char it = text[idx];
		if(it == '.')
		{
			// Only between two levels.
			if((idx == 0) || (idx + 1 == length) || (text[idx - 1] == '.'))
			{
				return false;
			}
			continue;
		}
		b32 b_letter = ((it >= 'a') && (it <= 'z')) || ((it >= 'A') && (it <= 'Z'));
		if(!b_letter && !((it >= '0') && (it <= '9')) && (it != '_'))
		{
			return false;
		}
	}
	return true;
}

global_f b32
GameplayTagIsUnder(char *tag, char *asked)
{
	u32 length = cstr_size(asked);
	if((length == 0) || (cstr_size(tag) < length) || !bytes_compare(tag, asked, length))
	{
		return false;
	}
	return (tag[length] == 0) || (tag[length] == '.');
}

/** Which goes first: below 0 a, above 0 b. A dot goes before any letter: what is under a tag comes right after it. */
internal_f s32
GameplayTagCompare(char *a, char *b)
{
	u32 idx = 0;
	while(a[idx] && (a[idx] == b[idx]))
	{
		++idx;
	}
	return (s32)(u8)a[idx] - (s32)(u8)b[idx];
}

/////////////////////
//// The list

global_f gameplay_tag_t*
GameplayTagsFind(gameplay_tags_t *gameplay_tags, name_t name)
{
	for(u32 idx = 0;
		gameplay_tags && !NameIsNone(name) && (idx < gameplay_tags->count);
		++idx)
	{
		if(NameEquals(gameplay_tags->list.tags[idx].name, name))
		{
			return &gameplay_tags->list.tags[idx];
		}
	}
	return 0;
}

/** One in its place of the list. There is room, and it is not there. */
internal_f void
GameplayTagsInsert(gameplay_tags_t *gameplay_tags, gameplay_tag_t tag)
{
	u32 at = gameplay_tags->count;
	while((at > 0) && (GameplayTagCompare(NameText(gameplay_tags->list.tags[at - 1].name), NameText(tag.name)) > 0))
	{
		gameplay_tags->list.tags[at] = gameplay_tags->list.tags[at - 1];
		--at;
	}
	gameplay_tags->list.tags[at] = tag;
	++gameplay_tags->count;
}

global_f name_t
GameplayTagsAdd(gameplay_tags_t *gameplay_tags, char *text, char *reason)
{
	if(!GameplayTagIsValid(text))
	{
		text_format(reason, GAMEPLAY_TAGS_REASON_MAX, "\"%s\" is not a tag: letters, numbers and _, with a dot between levels (Enemy.Boss)", text);
		return NAME_NONE;
	}

	// The levels above it first, from the outside in, and it the last.
	name_t added = NAME_NONE;
	u32 length = cstr_size(text);
	for(u32 idx = 1;
		idx <= length;
		++idx)
	{
		if((idx < length) && (text[idx] != '.'))
		{
			continue;
		}
		char level[GAMEPLAY_TAG_LENGTH_MAX];
		text_format(level, sizeof(level), "%.*s", (s32)idx, text);
		added = NameFromText(gameplay_tags->string_table, level);
		if(GameplayTagsFind(gameplay_tags, added))
		{
			continue;
		}
		if(gameplay_tags->count == GAMEPLAY_TAGS_MAX)
		{
			text_format(reason, GAMEPLAY_TAGS_REASON_MAX, "there is no room for %s: %u tags at most", level, GAMEPLAY_TAGS_MAX);
			return NAME_NONE;
		}
		gameplay_tag_t tag = {};
		tag.name = added;
		GameplayTagsInsert(gameplay_tags, tag);
	}
	return added;
}

global_f b32
GameplayTagsRemove(gameplay_tags_t *gameplay_tags, name_t name, char *reason)
{
	gameplay_tag_t *tag = GameplayTagsFind(gameplay_tags, name);
	if(!tag)
	{
		text_format(reason, GAMEPLAY_TAGS_REASON_MAX, "it is not there any more");
		return false;
	}

	// What is under it comes right after it.
	u32 at = (u32)(tag - gameplay_tags->list.tags);
	if((at + 1 < gameplay_tags->count) && GameplayTagIsUnder(NameText(tag[1].name), NameText(name)))
	{
		text_format(reason, GAMEPLAY_TAGS_REASON_MAX, "it has others under it: %s", NameText(tag[1].name));
		return false;
	}
	for(u32 idx = at + 1;
		idx < gameplay_tags->count;
		++idx)
	{
		gameplay_tags->list.tags[idx - 1] = gameplay_tags->list.tags[idx];
	}
	gameplay_tags->list.tags[--gameplay_tags->count] = {};
	return true;
}

global_f b32
GameplayTagsRename(gameplay_tags_t *gameplay_tags, name_t name, char *new_text, char *reason)
{
	if(!GameplayTagsFind(gameplay_tags, name))
	{
		text_format(reason, GAMEPLAY_TAGS_REASON_MAX, "it is not there any more");
		return false;
	}
	if(!GameplayTagIsValid(new_text))
	{
		text_format(reason, GAMEPLAY_TAGS_REASON_MAX, "\"%s\" is not a tag: letters, numbers and _, with a dot between levels (Enemy.Boss)", new_text);
		return false;
	}
	if(GameplayTagIsUnder(new_text, NameText(name)))
	{
		text_format(reason, GAMEPLAY_TAGS_REASON_MAX, "%s is under itself", new_text);
		return false;
	}
	if(GameplayTagsFind(gameplay_tags, NameFromText(gameplay_tags->string_table, new_text)))
	{
		text_format(reason, GAMEPLAY_TAGS_REASON_MAX, "there is a %s already", new_text);
		return false;
	}

	// Made again in a list of its own, so that one that does not fit changes nothing.
	SCRATCH_ARENA(&g_memory.transient);
	gameplay_tags_t *renamed = push_struct_zeroed(temp_arena, gameplay_tags_t);
	renamed->string_table = gameplay_tags->string_table;
	u32 length = cstr_size(NameText(name));
	for(u32 idx = 0;
		idx < gameplay_tags->count;
		++idx)
	{
		gameplay_tag_t *tag = &gameplay_tags->list.tags[idx];
		char *text = NameText(tag->name);
		char whole[GAMEPLAY_TAG_LENGTH_MAX * 2];
		text_format(whole, sizeof(whole), "%s", text);
		if(GameplayTagIsUnder(text, NameText(name)))
		{
			text_format(whole, sizeof(whole), "%s%s", new_text, text + length);
		}
		name_t added = GameplayTagsAdd(renamed, whole, reason);
		if(NameIsNone(added))
		{
			return false; // it says why
		}
		GameplayTagsFind(renamed, added)->description = tag->description;
	}
	gameplay_tags->list = renamed->list;
	gameplay_tags->count = renamed->count;
	return true;
}

/////////////////////
//// Its file

global_f b32
GameplayTagsWriteText(gameplay_tags_t *gameplay_tags, serializer_writer_t *writer)
{
	u32 version = GAMEPLAY_TAGS_VERSION;
	SerializerWriteValue(writer, "version", MetaType_u32, &version);
	SerializerWriteBlockBegin(writer, "gameplay_tags", 0);
	SerializerWriteMembers(writer, MetaType_gameplay_tag_list_t, &gameplay_tags->list);
	SerializerWriteBlockEnd(writer);
	return !writer->b_error;
}

global_f b32
GameplayTagsReadText(gameplay_tags_t *gameplay_tags, buffer_t text, char *error)
{
	SCRATCH_ARENA(&g_memory.transient);
	gameplay_tag_list_t *read = push_struct_zeroed(temp_arena, gameplay_tag_list_t);
	serializer_reader_t reader = SerializerReaderBegin(text, gameplay_tags->string_table);
	serializer_token_t key;
	u32 version = 0;
	b32 b_read = false;
	while(!reader.b_error && SerializerReadKey(&reader, &key))
	{
		if(SerializerTokenEquals(key, "version"))
		{
			SerializerReadValue(&reader, MetaType_u32, &version);
		}
		else if(!SerializerTokenEquals(key, "gameplay_tags") || (version != GAMEPLAY_TAGS_VERSION))
		{
			SerializerReaderFail(&reader, "expected: version 1, and then gameplay_tags { ... }", key);
		}
		else
		{
			b_read = SerializerReadValue(&reader, MetaType_gameplay_tag_list_t, read);
		}
	}
	if(reader.b_error || !b_read)
	{
		SerializerCopyError(error, reader.b_error ? reader.error : (char*)"it has no gameplay_tags block");
		return false;
	}

	// One by one: in order, each one once, and with the ones above it, however the file was written.
	gameplay_tags->list = {};
	gameplay_tags->count = 0;
	for(u32 idx = 0;
		idx < ArrayCount(read->tags);
		++idx)
	{
		gameplay_tag_t *tag = &read->tags[idx];
		if(NameIsNone(tag->name))
		{
			continue;
		}
		char reason[GAMEPLAY_TAGS_REASON_MAX];
		name_t added = GameplayTagsAdd(gameplay_tags, NameText(tag->name), reason);
		if(NameIsNone(added))
		{
			LOG(LogActor, Warning, "Gameplay tags: %s", reason);
		}
		else if(!NameIsNone(tag->description))
		{
			GameplayTagsFind(gameplay_tags, added)->description = tag->description;
		}
	}
	return true;
}

global_f b32
GameplayTagsLoad(gameplay_tags_t *gameplay_tags)
{
	PlatformFileWriteTime(gameplay_tags->path, &gameplay_tags->write_time); // also when it is wrong: read again only when it changes
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t text = {};
	if(!SerializerDiskRead(temp_arena, gameplay_tags->path, &text))
	{
		LOG(LogActor, Log, "No %s: there are no gameplay tags", gameplay_tags->path);
		return false;
	}
	char error[SERIALIZER_ERROR_MAX];
	if(!GameplayTagsReadText(gameplay_tags, text, error))
	{
		LOG(LogActor, Error, "%s could not be read, the tags stay as they were: %s", gameplay_tags->path, error);
		return false;
	}
	LOG(LogActor, Log, "%u gameplay tags read from %s", gameplay_tags->count, gameplay_tags->path);
	return true;
}

global_f b32
GameplayTagsSave(gameplay_tags_t *gameplay_tags)
{
	SCRATCH_ARENA(&g_memory.transient);
	serializer_writer_t writer = SerializerWriterBegin(temp_arena, GAMEPLAY_TAGS_FILE_SIZE);
	if(!GameplayTagsWriteText(gameplay_tags, &writer) || !SerializerDiskWrite(gameplay_tags->path, SerializerWriterResult(&writer)))
	{
		LOG(LogActor, Error, "Could NOT write %s", gameplay_tags->path);
		return false;
	}
	PlatformFileWriteTime(gameplay_tags->path, &gameplay_tags->write_time);
	return true;
}

global_f b32
GameplayTagsUpdate(gameplay_tags_t *gameplay_tags, f32 dt)
{
	gameplay_tags->watch_seconds += dt;
	if(gameplay_tags->watch_seconds < GAMEPLAY_TAGS_WATCH_SECONDS)
	{
		return false;
	}
	gameplay_tags->watch_seconds = 0.0f;
	u64 write_time = 0;
	if(!PlatformFileWriteTime(gameplay_tags->path, &write_time) || (write_time == gameplay_tags->write_time))
	{
		return false;
	}
	return GameplayTagsLoad(gameplay_tags);
}

global_f b32
GameplayTagsInit(gameplay_tags_t *gameplay_tags, arena_t *memory, engine_shared_data_t *shared_data)
{
	gameplay_tags->string_table = SUBSYSTEM(shared_data, StringTable);
	if(!PathsJoin(gameplay_tags->path, sizeof(gameplay_tags->path), AssetsDir(), (char*)GAMEPLAY_TAGS_FILE))
	{
		return false;
	}
	GameplayTagsLoad(gameplay_tags); // none, or a wrong one: a project without tags
	return true;
}

/////////////////////
//// The actors

global_f b32
ActorHasTag(actor_t *actor, name_t tag)
{
	tags_component_t *component = actor ? ACTOR_FIND_COMPONENT(actor, Tags) : 0;
	for(u32 idx = 0;
		component && (idx < ArrayCount(component->tags));
		++idx)
	{
		if(GameplayTagIsUnder(NameText(component->tags[idx]), NameText(tag)))
		{
			return true;
		}
	}
	return false;
}

global_f actor_handle_t
ActorManagerFindActorByTag(actor_manager_t *actor_manager, name_t tag)
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	actor_handle_t *alive = ActorManagerAliveActors(temp_arena, actor_manager, &count);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		if(ActorHasTag(ActorManagerFindActor(actor_manager, alive[idx]), tag))
		{
			return alive[idx];
		}
	}
	return ACTOR_HANDLE_NONE;
}

global_f b32
ActorManagerActorAddTag(actor_manager_t *actor_manager, actor_handle_t handle, name_t tag)
{
	actor_t *actor = ActorManagerFindActor(actor_manager, handle);
	if(!actor || NameIsNone(tag))
	{
		LOG(LogActor, Warning, "ActorManagerActorAddTag: %s", actor ? "no tag" : "no actor");
		return false;
	}

	// Its first one brings the component.
	tags_component_t *component = ACTOR_FIND_COMPONENT(actor, Tags);
	if(!component)
	{
		tags_component_t first = {};
		first.tags[0] = tag;
		return ActorManagerActorAddComponent(actor_manager, handle, ComponentType_Tags, &first);
	}

	// Once, in the first place that is free.
	u32 free_place = ArrayCount(component->tags);
	for(u32 idx = 0;
		idx < ArrayCount(component->tags);
		++idx)
	{
		if(NameEquals(component->tags[idx], tag))
		{
			return true;
		}
		if(NameIsNone(component->tags[idx]) && (free_place == ArrayCount(component->tags)))
		{
			free_place = idx;
		}
	}
	if(free_place == ArrayCount(component->tags))
	{
		LOG(LogActor, Warning, "%s cannot have the tag %s: it has %u already (ACTOR_TAGS_MAX)", NameText(actor->name), NameText(tag), ACTOR_TAGS_MAX);
		return false;
	}
	component->tags[free_place] = tag;
	return true;
}

global_f b32
ActorManagerActorRemoveTag(actor_manager_t *actor_manager, actor_handle_t handle, name_t tag)
{
	actor_t *actor = ActorManagerFindActor(actor_manager, handle);
	tags_component_t *component = actor ? ACTOR_FIND_COMPONENT(actor, Tags) : 0;
	if(!component)
	{
		return false;
	}

	// The rest close up, in their order.
	u32 left = 0;
	b32 b_removed = false;
	for(u32 idx = 0;
		idx < ArrayCount(component->tags);
		++idx)
	{
		name_t it = component->tags[idx];
		if(NameIsNone(it))
		{
			continue;
		}
		if(GameplayTagIsUnder(NameText(it), NameText(tag)))
		{
			b_removed = true;
			continue;
		}
		component->tags[left++] = it;
	}
	for(u32 idx = left;
		idx < ArrayCount(component->tags);
		++idx)
	{
		component->tags[idx] = NAME_NONE;
	}
	return b_removed;
}
