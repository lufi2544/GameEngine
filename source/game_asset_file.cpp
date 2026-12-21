/* date = December 21st 2026 */

/** The list whose elements are called this in the file, its index; type->list_count if there is none. */
internal_f u32
GameAssetFindList(game_asset_type_t *type, serializer_token_t key)
{
	u32 idx = 0;
	while((idx < type->list_count) && !SerializerTokenEquals(key, type->lists[idx].element_name))
	{
		++idx;
	}
	return idx;
}

/** A member of the struct that is a list's buffer_t. */
internal_f b32
GameAssetIsListMember(game_asset_type_t *type, member_definition *member)
{
	for(u32 idx = 0;
		idx < type->list_count;
		++idx)
	{
		if(type->lists[idx].offset == member->offset)
		{
			return true;
		}
	}
	return false;
}

global_f b32
GameAssetRead(serializer_reader_t *reader, game_asset_type_t *type, void *data, arena_t *arena)
{
	type_definition *struct_type = type ? SerializerFindType(type->desc.meta_type) : 0;
	if(!struct_type)
	{
		SerializerReaderFail(reader, "not a class of asset of the game", SerializerPeekToken(reader));
		return false;
	}

	// First: how many elements each list has, on a copy of the reader (only its position moves).
	u32 counts[GAME_ASSET_TYPE_LISTS_MAX] = {};
	serializer_reader_t counter = *reader;
	if(SerializerReadBlockBegin(&counter))
	{
		serializer_token_t key;
		while(SerializerReadKey(&counter, &key))
		{
			u32 list = GameAssetFindList(type, key);
			if(list < type->list_count)
			{
				++counts[list];
			}
			SerializerSkipValue(&counter);
		}
	}

	u8 *elements[GAME_ASSET_TYPE_LISTS_MAX] = {};
	for(u32 list_idx = 0;
		list_idx < type->list_count;
		++list_idx)
	{
		game_asset_list_t *list = &type->lists[list_idx];
		u64 size = (u64)counts[list_idx] * list->element_size;
		if(arena->used + size > arena->size)
		{
			SerializerReaderFail(reader, "its lists do not fit in its memory", SerializerPeekToken(reader));
			return false;
		}
		elements[list_idx] = (size > 0) ? (u8*)push_size_zeroed(arena, size) : 0;
		buffer_t *buffer = (buffer_t*)((u8*)data + list->offset);
		buffer->data = elements[list_idx];
		buffer->size = size;
	}

	// Then the text, for real.
	if(!SerializerReadBlockBegin(reader))
	{
		return false;
	}
	u32 filled[GAME_ASSET_TYPE_LISTS_MAX] = {};
	serializer_token_t key;
	while(SerializerReadKey(reader, &key))
	{
		u32 list_idx = GameAssetFindList(type, key);
		if(list_idx < type->list_count)
		{
			game_asset_list_t *list = &type->lists[list_idx];
			if(filled[list_idx] >= counts[list_idx])
			{
				SerializerReaderFail(reader, "more elements than counted", key);
				return false;
			}
			u8 *element = elements[list_idx] + (u64)filled[list_idx] * list->element_size;
			++filled[list_idx];
			if(!SerializerReadValue(reader, list->element_meta_type, element))
			{
				return false;
			}
			continue;
		}

		member_definition *member = 0;
		for(u32 idx = 0;
			idx < struct_type->member_count;
			++idx)
		{
			if(SerializerTokenEquals(key, (char*)struct_type->members[idx].name))
			{
				member = (member_definition*)&struct_type->members[idx];
			}
		}
		if(!member || GameAssetIsListMember(type, member))
		{
			// Not a member (any more), or the buffer_t of a list by its member name: skipped, so old files still load.
			LOG(LogSerializer, Warning, "Line %u: '%.*s' is not a member of %s, skipped", key.line, (int)key.length, key.text,
			    type->desc.name);
			reader->warning_count += 1;
			SerializerSkipValue(reader);
			continue;
		}
		if(!SerializerReadValue(reader, member->meta_type, (u8*)data + member->offset))
		{
			return false;
		}
	}
	return SerializerReadBlockEnd(reader);
}

global_f void
GameAssetWriteBlock(serializer_writer_t *writer, game_asset_type_t *type, void *data)
{
	type_definition *struct_type = type ? SerializerFindType(type->desc.meta_type) : 0;
	if(!struct_type)
	{
		LOG(LogAssetFile, Warning, "Not a class of asset of the game: it cannot be written");
		writer->b_error = true;
		return;
	}
	for(u32 idx = 0;
		idx < struct_type->member_count;
		++idx)
	{
		member_definition *member = (member_definition*)&struct_type->members[idx];
		if(GameAssetIsListMember(type, member))
		{
			continue;
		}
		SerializerWriteValue(writer, (char*)member->name, member->meta_type, (u8*)data + member->offset);
	}
	for(u32 list_idx = 0;
		list_idx < type->list_count;
		++list_idx)
	{
		game_asset_list_t *list = &type->lists[list_idx];
		buffer_t *buffer = (buffer_t*)((u8*)data + list->offset);
		u64 count = buffer->size / list->element_size;
		for(u64 element = 0;
			element < count;
			++element)
		{
			SerializerWriteValue(writer, list->element_name, list->element_meta_type, buffer->data + element * list->element_size);
		}
	}
}
