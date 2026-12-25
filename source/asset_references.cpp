/* asset_references.h. */

#if WITH_EDITOR

/** The asset this text is the path of, or the level it is the name of (*b_by_name); 0 if it is neither. */
internal_f asset_t*
AssetReferencesFindAsset(asset_registry_t *asset_registry, char *text, u32 length, b32 *b_by_name)
{
	*b_by_name = false;
	asset_t *level = 0;
	for(u32 idx = 0;
		idx < asset_registry->count;
		++idx)
	{
		asset_t *asset = &asset_registry->assets[idx];
		if((NameSize(asset->path) == length) && bytes_compare(NameText(asset->path), text, length))
		{
			return asset;
		}

		// A level's name is its file's, without the extension.
		if(!level && (asset->type == AssetType_Level) && (length > 0) && (length < cstr_size(asset->name)) && (asset->name[length] == '.') &&
		   bytes_compare(asset->name, text, length))
		{
			level = asset;
		}
	}
	*b_by_name = (level != 0);
	return level;
}

/** One more in a list, or once more if this file (its references start at first) has it already. False if there is no room. */
internal_f b32
AssetReferencesAdd(asset_reference_t *references, u32 capacity, u32 *count, u32 first, name_t from, name_t to, b32 b_by_name)
{
	for(u32 idx = first;
		idx < *count;
		++idx)
	{
		if(NameEquals(references[idx].to, to))
		{
			references[idx].count += 1;
			references[idx].b_by_name = references[idx].b_by_name && b_by_name;
			return true;
		}
	}
	if(*count == capacity)
	{
		return false;
	}
	references[(*count)++] = { from, to, 1, b_by_name };
	return true;
}

/** If this text is the path of something of the project that is not there. */
internal_f b32
AssetReferencesIsBroken(char *text, u32 length)
{
	char *root = AssetsDir();
	u32 root_length = cstr_size(root);
	if((length <= root_length) || (length >= PLATFORM_MAX_PATH) || !bytes_compare(text, root, root_length))
	{
		return false;
	}
	char path[PLATFORM_MAX_PATH];
	text_format(path, sizeof(path), "%.*s", (s32)length, text);
	return !PlatformFileExists(path);
}

/** What this file said is forgotten: the others close the gap. */
internal_f void
AssetReferencesForget(asset_reference_t *references, u32 *count, name_t from)
{
	u32 kept = 0;
	for(u32 idx = 0;
		idx < *count;
		++idx)
	{
		if(!NameEquals(references[idx].from, from))
		{
			references[kept++] = references[idx];
		}
	}
	*count = kept;
}

/** The files that say something of this list are read again in the pass. to: only the ones that use this one, none = all of them. */
internal_f void
AssetReferencesReadAgain(asset_references_t *asset_references, asset_reference_t *references, u32 count, name_t to)
{
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		if(!NameIsNone(to) && !NameEquals(references[idx].to, to))
		{
			continue;
		}
		for(u32 file = 0;
			file < asset_references->file_count;
			++file)
		{
			if(NameEquals(asset_references->files[file].path, references[idx].from))
			{
				asset_references->files[file].write_time = 0;
			}
		}
	}
}

/** What the text of a file says it uses, after what there is. False if some did not fit. */
internal_f b32
AssetReferencesReadText(asset_references_t *asset_references, asset_registry_t *asset_registry, string_table_t *string_table, name_t from, buffer_t text)
{
	// Every text between quotes. What each one is of does not matter.
	b32 b_all_fit = true;
	u32 first = asset_references->count;
	u32 first_broken = asset_references->broken_count;
	serializer_reader_t reader = SerializerReaderBegin(text, string_table);
	for(serializer_token_t token = SerializerNextToken(&reader);
		token.type != enum_serializer_token_end;
		token = SerializerNextToken(&reader))
	{
		if(token.type != enum_serializer_token_string)
		{
			continue;
		}
		b32 b_by_name = false;
		b32 b_fits = true;
		asset_t *to = AssetReferencesFindAsset(asset_registry, token.text, token.length, &b_by_name);
		if(to && !NameEquals(to->path, from))
		{
			b_fits = AssetReferencesAdd(asset_references->references, ASSET_REFERENCES_MAX, &asset_references->count, first, from, to->path, b_by_name);
		}
		else if(!to && AssetReferencesIsBroken(token.text, token.length))
		{
			char path[PLATFORM_MAX_PATH];
			text_format(path, sizeof(path), "%.*s", (s32)token.length, token.text);
			b_fits = AssetReferencesAdd(asset_references->broken, ASSET_REFERENCES_BROKEN_MAX, &asset_references->broken_count, first_broken, from,
			                            NameFromText(string_table, path), false);
		}
		b_all_fit = b_all_fit && b_fits;
	}
	return b_all_fit;
}

global_f void
AssetReferencesReadFile(asset_references_t *asset_references, asset_registry_t *asset_registry, engine_shared_data_t *shared_data, name_t path)
{
	// Its place in the table, or a new one.
	u32 at = 0;
	while((at < asset_references->file_count) && !NameEquals(asset_references->files[at].path, path))
	{
		++at;
	}
	if(at == ASSETS_MAX)
	{
		return; // the registry has no more than these
	}
	asset_references_file_t *file = &asset_references->files[at];
	if(at == asset_references->file_count)
	{
		asset_references->file_count += 1;
		*file = { path, 0 };

		// Made after everything was read: what was broken may be this one. A level is also said by its name, which was nothing until now.
		if(asset_references->b_whole)
		{
			asset_t *asset = AssetRegistryFind(asset_registry, path);
			AssetReferencesReadAgain(asset_references, asset_references->broken, asset_references->broken_count, NAME_NONE);
			for(u32 idx = 0;
				asset && (asset->type == AssetType_Level) && (idx < asset_references->file_count);
				++idx)
			{
				asset_references->files[idx].write_time = 0;
			}
			asset_references->next = 0;
		}
	}

	// As it was: there is nothing to read.
	u64 write_time = 0;
	if(PlatformFileWriteTime(NameText(path), &write_time) && (write_time != 0) && (write_time == file->write_time))
	{
		return;
	}
	AssetReferencesForget(asset_references->references, &asset_references->count, path);
	AssetReferencesForget(asset_references->broken, &asset_references->broken_count, path);
	asset_references->read_count += 1;

	SCRATCH_ARENA(&g_memory.transient);
	buffer_t text = {};
	if(!ContentRead(temp_arena, NameText(path), &text))
	{
		LOG(LogAssetRegistry, Warning, "%s cannot be read: its references are not known", NameText(path));
		file->write_time = 0;
		return;
	}
	b32 b_all_fit = AssetReferencesReadText(asset_references, asset_registry, SUBSYSTEM(shared_data, StringTable), path, text);
	file->write_time = b_all_fit ? write_time : 0; // the next pass tries again
	if(!b_all_fit && !asset_references->b_full)
	{
		LOG(LogAssetRegistry, Error, "Some references between assets do not fit (ASSET_REFERENCES_MAX is %u, ASSET_REFERENCES_BROKEN_MAX is %u)",
		    ASSET_REFERENCES_MAX, ASSET_REFERENCES_BROKEN_MAX);
	}
	asset_references->b_full = asset_references->b_full || !b_all_fit;
}

global_f void
AssetReferencesBegin(asset_references_t *asset_references, asset_registry_t *asset_registry)
{
	asset_references->next = 0;
	asset_references->read_count = 0;
	asset_references->b_full = false;

	// The ones that are not assets any more say nothing, and the ones that used them are looked at again: that is broken now.
	for(u32 idx = asset_references->file_count;
		idx > 0;
		--idx)
	{
		name_t path = asset_references->files[idx - 1].path;
		if(!AssetRegistryFind(asset_registry, path))
		{
			AssetReferencesReadAgain(asset_references, asset_references->references, asset_references->count, path);
			AssetReferencesForget(asset_references->references, &asset_references->count, path);
			AssetReferencesForget(asset_references->broken, &asset_references->broken_count, path);
			asset_references->files[idx - 1] = asset_references->files[--asset_references->file_count];
		}
	}
}

global_f b32
AssetReferencesStep(asset_references_t *asset_references, asset_registry_t *asset_registry, engine_shared_data_t *shared_data, f64 milliseconds)
{
	TRACE(AssetReferencesStep);
	f64 start = PlatformNow();
	while(asset_references->next < asset_registry->count)
	{
		AssetReferencesReadFile(asset_references, asset_registry, shared_data, asset_registry->assets[asset_references->next++].path);
		if(PlatformNow() - start >= milliseconds)
		{
			break;
		}
	}
	asset_references->b_whole = asset_references->b_whole || (asset_references->next >= asset_registry->count);
	return asset_references->next >= asset_registry->count;
}

/** The references of an asset to others, or of others to it. Two passes: how many, and then them. */
internal_f asset_reference_t*
AssetReferencesOf(arena_t *arena, asset_references_t *asset_references, name_t asset, b32 b_used_by, u32 *out_count)
{
	asset_reference_t *found = 0;
	*out_count = 0;
	for(u32 pass = 0;
		pass < 2;
		++pass)
	{
		u32 count = 0;
		for(u32 idx = 0;
			idx < asset_references->count;
			++idx)
		{
			asset_reference_t *reference = &asset_references->references[idx];
			if(NameEquals(b_used_by ? reference->to : reference->from, asset))
			{
				if(found)
				{
					found[count] = *reference;
				}
				++count;
			}
		}
		if(count == 0)
		{
			return 0;
		}
		if(!found)
		{
			if(arena->used + count * sizeof(asset_reference_t) + 16 > arena->size)
			{
				LOG(LogAssetRegistry, Error, "No memory for the %u references of %s", count, NameText(asset));
				return 0;
			}
			found = push_array(arena, count, asset_reference_t);
		}
		*out_count = count;
	}
	return found;
}

global_f asset_reference_t*
AssetReferencesUses(arena_t *arena, asset_references_t *asset_references, name_t asset, u32 *out_count)
{
	return AssetReferencesOf(arena, asset_references, asset, false, out_count);
}

global_f asset_reference_t*
AssetReferencesUsedBy(arena_t *arena, asset_references_t *asset_references, name_t asset, u32 *out_count)
{
	return AssetReferencesOf(arena, asset_references, asset, true, out_count);
}

#endif // WITH_EDITOR
