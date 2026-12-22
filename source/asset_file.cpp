/* date = December 18th 2026 */

#define ASSET_FILE_MAX_SIZE       Kilobyte(16)  // text of the biggest asset we write...
#define ADDON_SHAPE_FILE_MAX_SIZE Kilobyte(512) // ... but this one: a line per point, 4096 at most
#define ANIMATION_FILE_MAX_SIZE   Kilobyte(64)  // ... and this one: 32 states, each up to two long names
#define REFLECTED_ASSET_FILE_MAX_SIZE Kilobyte(256) // ... and a reflected class with lists (a dialog)

/** Where the block goes, for the types whose block is not a reflected struct. */
struct asset_file_blocks_t
{
	level_actor_desc_t *actor;
	addon_shape_t *shape;      // 0 = only checked
	animation_t *animation;
	widget_asset_t *widget;    // 0 = only checked
	void *reflected;           // a reflected class that is not in asset_desc_t (a Data Asset: a dialog), its struct; 0 = skipped
	u32 reflected_asset_type;  // ... the class reflected is of: a file of another class does not go there (it could be bigger)
};

/** The type called this in asset files ("Texture"), the engine's or one of the game's ("Dialog"); 0 if there is none. */
internal_f asset_type_desc_t*
AssetFileFindType(serializer_token_t name)
{
	for(u32 idx = 0;
		idx < AssetTypeCount();
		++idx)
	{
		asset_type_desc_t *asset_type_desc = AssetTypeAt(idx);
		if(asset_type_desc->file_name && SerializerTokenEquals(name, asset_type_desc->file_name))
		{
			return asset_type_desc;
		}
	}
	return 0;
}

global_f name_t
AssetFileSource(asset_desc_t *asset)
{
	switch(asset->type)
	{
		case AssetType_Texture:
		{
			return asset->texture.source;
		}
		case AssetType_Mesh:
		{
			return asset->mesh.source;
		}
	}
	return NAME_NONE;
}

global_f void
AssetFileSetSource(asset_desc_t *asset, name_t source)
{
	switch(asset->type)
	{
		case AssetType_Texture:
		{
			asset->texture.source = source;
		} break;
		case AssetType_Mesh:
		{
			asset->mesh.source = source;
		} break;
	}
}

/** The whole file. Our own asset format, text:
 *
 *     version 1                 the first line: nothing after it can be trusted if it is not ours
 *     asset Texture             the class, by its word (asset_type_desc_t::file_name: the engine's or one of the game's)
 *     {
 *         source "../data/textures/crate.png"
 *     }
 *
 * The block is the class's: a reflected struct read by its members (Texture, Mesh, the game's: a dialog, with its lists), or one with
 * a reader of its own (an actor, an addon shape, an animation, a widget). One asset per file: nothing after the block. */
internal_f b32
AssetFileReadAll(serializer_reader_t *reader, asset_desc_t *asset, asset_file_blocks_t *blocks)
{
	*asset = {};

	// The version goes first: nothing after it can be trusted if it is not ours.
	if(!SerializerReadExpectedKey(reader, "version"))
	{
		return false;
	}
	serializer_token_t version_token = SerializerPeekToken(reader);
	u32 version = 0;
	if(!SerializerReadValue(reader, MetaType_u32, &version))
	{
		return false;
	}
	if(version != ASSET_FILE_VERSION)
	{
		SerializerReaderFail(reader, "asset version not supported", version_token);
		return false;
	}

	// Then the class, by its word.
	if(!SerializerReadExpectedKey(reader, "asset"))
	{
		return false;
	}
	serializer_token_t name;
	if(!SerializerReadWord(reader, &name))
	{
		return false;
	}
	asset_type_desc_t *asset_type_desc = AssetFileFindType(name);
	if(!asset_type_desc)
	{
		SerializerReaderFail(reader, "unknown asset type", name);
		return false;
	}

	// The block: a class with a reader of its own...
	asset->type = asset_type_desc->asset_type;
	if(asset_type_desc->asset_type == AssetType_Actor)
	{
		if(!LevelActorRead(reader, blocks->actor))
		{
			return false;
		}
	}
	else if(asset_type_desc->asset_type == AssetType_AddonShape)
	{
		if(!AddonShapeRead(reader, blocks->shape))
		{
			return false;
		}
	}
	else if(asset_type_desc->asset_type == AssetType_Animation)
	{
		if(!AnimationRead(reader, blocks->animation))
		{
			return false;
		}
	}
	else if(asset_type_desc->asset_type == AssetType_Widget)
	{
		static widget_asset_t checked; // big; engine thread only (scans and loads)
		if(!WidgetRead(reader, blocks->widget ? blocks->widget : &checked))
		{
			return false;
		}
	}
	else
	{
		// ... or a reflected struct: the engine's are members of the union (they all start at the same address), the others go where the
		// caller says; with nowhere to go (a scan only needs its class) it is skipped.
		if(blocks->reflected && (asset_type_desc->asset_type != blocks->reflected_asset_type))
		{
			SerializerReaderFail(reader, "it is not an asset of that class", name);
			return false;
		}
		void *reflected = blocks->reflected;
		if(!reflected && (asset_type_desc->asset_type < AssetType_Num))
		{
			reflected = &asset->texture;
		}
		if(!reflected)
		{
			SerializerSkipValue(reader);
		}
		else if(!SerializerReadValue(reader, asset_type_desc->meta_type, reflected))
		{
			return false;
		}
	}
	if(asset_type_desc->source_extension && NameIsNone(AssetFileSource(asset)))
	{
		SerializerReaderFail(reader, "the asset has no source", name);
		return false;
	}

	// One asset per file.
	if(!SerializerReaderAtEnd(reader))
	{
		SerializerReaderFail(reader, "unexpected text after the asset", SerializerPeekToken(reader));
		return false;
	}

	asset->warning_count = reader->warning_count;
	return true;
}

global_f b32
AssetFileRead(serializer_reader_t *reader, asset_desc_t *asset)
{
	level_actor_desc_t actor; // both read to know the file is right, and dropped
	animation_t animation;
	asset_file_blocks_t blocks = { &actor, 0, &animation };
	return AssetFileReadAll(reader, asset, &blocks);
}

internal_f void
AssetFileWriteHeader(serializer_writer_t *writer, asset_type_desc_t *asset_type_desc)
{
	u32 version = ASSET_FILE_VERSION;
	SerializerWriteValue(writer, "version", MetaType_u32, &version);
	SerializerWriteBlockBegin(writer, "asset", asset_type_desc->file_name);
}

global_f void
AssetFileWrite(serializer_writer_t *writer, asset_desc_t *asset)
{
	asset_type_desc_t *asset_type_desc = AssetTypeDesc(asset->type);
	if(!asset_type_desc || (asset_type_desc->meta_type == MetaType_none)) // they have their own: ActorAssetSave...
	{
		LOG(LogAssetFile, Warning, "Type %u cannot be written like this", asset->type);
		writer->b_error = true;
		return;
	}

	AssetFileWriteHeader(writer, asset_type_desc);
	SerializerWriteMembers(writer, asset_type_desc->meta_type, &asset->texture);
	SerializerWriteBlockEnd(writer);
}

/** The file read and checked. arena: where the lists of a reflected class go (0 if it has none). */
internal_f b32
AssetFileLoadAll(engine_shared_data_t *shared_data, char *path, arena_t *arena, asset_desc_t *asset,
                 asset_file_blocks_t *blocks, char *error)
{
	error[0] = 0;

	// The text is only needed while parsing: the strings end up in the string table.
	SCRATCH_ARENA(&g_memory.transient); // what is only needed while it works: never the arena of what it gives

	buffer_t file = {};
	if(!SerializerDiskRead(temp_arena, path, &file))
	{
		SerializerCopyError(error, "could not read the file");
		return false;
	}

	serializer_reader_t reader = SerializerReaderBegin(file, SUBSYSTEM(shared_data, StringTable), arena);
	if(!AssetFileReadAll(&reader, asset, blocks))
	{
		SerializerCopyError(error, reader.error);
		return false;
	}
	return true;
}

global_f b32
AssetFileSave(char *path, asset_desc_t *asset)
{
	SCRATCH_ARENA(&g_memory.transient); // what is only needed while it works: never the arena of what it gives

	serializer_writer_t writer = SerializerWriterBegin(temp_arena, ASSET_FILE_MAX_SIZE);
	AssetFileWrite(&writer, asset);
	if(writer.b_error)
	{
		return false;
	}
	return SerializerDiskWrite(path, SerializerWriterResult(&writer));
}

global_f b32
AssetFileLoad(engine_shared_data_t *shared_data, char *path, asset_desc_t *asset, char *error)
{
	level_actor_desc_t actor; // both read to know the file is right, and dropped
	animation_t animation;
	asset_file_blocks_t blocks = { &actor, 0, &animation };
	return AssetFileLoadAll(shared_data, path, 0, asset, &blocks, error);
}

global_f b32
ActorAssetLoad(engine_shared_data_t *shared_data, char *path, level_actor_desc_t *actor, char *error)
{
	asset_desc_t asset;
	animation_t animation; // not its type: an error below
	asset_file_blocks_t blocks = { actor, 0, &animation };
	if(!AssetFileLoadAll(shared_data, path, 0, &asset, &blocks, error))
	{
		return false;
	}
	if(asset.type != AssetType_Actor)
	{
		SerializerCopyError(error, "it is not an actor asset");
		return false;
	}
	return true;
}

global_f b32
ActorAssetSave(char *path, level_actor_desc_t *actor)
{
	level_actor_desc_t kind = *actor;
	kind.name = NAME_NONE;
	kind.type = NAME_NONE;
	kind.transform.position.x = 0.0f;
	kind.transform.position.z = 0.0f;

	SCRATCH_ARENA(&g_memory.transient); // what is only needed while it works: never the arena of what it gives

	serializer_writer_t writer = SerializerWriterBegin(temp_arena, ASSET_FILE_MAX_SIZE);
	AssetFileWriteHeader(&writer, AssetTypeDesc(AssetType_Actor));
	LevelActorWriteMembers(&writer, &kind);
	SerializerWriteBlockEnd(&writer);
	if(writer.b_error)
	{
		return false;
	}
	return SerializerDiskWrite(path, SerializerWriterResult(&writer));
}

global_f b32
AddonShapeAssetLoad(engine_shared_data_t *shared_data, char *path, addon_shape_t *shape, char *error)
{
	asset_desc_t asset;
	level_actor_desc_t actor; // not its type: an error below, and the same with this one
	animation_t animation;
	asset_file_blocks_t blocks = { &actor, shape, &animation };
	if(!AssetFileLoadAll(shared_data, path, 0, &asset, &blocks, error))
	{
		return false;
	}
	if(asset.type != AssetType_AddonShape)
	{
		SerializerCopyError(error, "it is not an addon shape");
		return false;
	}
	return true;
}

global_f b32
AddonShapeAssetSave(char *path, addon_shape_t *shape)
{
	SCRATCH_ARENA(&g_memory.transient); // what is only needed while it works: never the arena of what it gives

	serializer_writer_t writer = SerializerWriterBegin(temp_arena, ADDON_SHAPE_FILE_MAX_SIZE);
	AssetFileWriteHeader(&writer, AssetTypeDesc(AssetType_AddonShape));
	if(shape)
	{
		AddonShapeWriteMembers(&writer, shape);
	}
	SerializerWriteBlockEnd(&writer);
	if(writer.b_error)
	{
		return false;
	}
	return SerializerDiskWrite(path, SerializerWriterResult(&writer));
}

global_f b32
AnimationAssetLoad(engine_shared_data_t *shared_data, char *path, animation_t *animation, char *error,
                   u32 *warning_count)
{
	asset_desc_t asset;
	level_actor_desc_t actor; // not its type: an error below
	asset_file_blocks_t blocks = { &actor, 0, animation };
	if(!AssetFileLoadAll(shared_data, path, 0, &asset, &blocks, error))
	{
		return false;
	}
	if(asset.type != AssetType_Animation)
	{
		SerializerCopyError(error, "it is not an animation");
		return false;
	}
	if(warning_count)
	{
		*warning_count = asset.warning_count;
	}
	return true;
}

global_f b32
WidgetAssetLoad(engine_shared_data_t *shared_data, char *path, widget_asset_t *widget, char *error,
                u32 *warning_count)
{
	asset_desc_t asset;
	level_actor_desc_t actor; // not its type: an error below
	asset_file_blocks_t blocks = { &actor, 0, 0, widget };
	if(!AssetFileLoadAll(shared_data, path, 0, &asset, &blocks, error))
	{
		return false;
	}
	if(asset.type != AssetType_Widget)
	{
		SerializerCopyError(error, "it is not a widget");
		return false;
	}
	if(warning_count)
	{
		*warning_count = asset.warning_count;
	}
	return true;
}

global_f b32
WidgetAssetSave(char *path, widget_asset_t *widget)
{
	SCRATCH_ARENA(&g_memory.transient); // what is only needed while it works: never the arena of what it gives

	serializer_writer_t writer = SerializerWriterBegin(temp_arena, WIDGET_FILE_MAX_SIZE);
	AssetFileWriteHeader(&writer, AssetTypeDesc(AssetType_Widget));
	WidgetWriteMembers(&writer, widget);
	SerializerWriteBlockEnd(&writer);
	if(writer.b_error)
	{
		return false;
	}
	return SerializerDiskWrite(path, SerializerWriterResult(&writer));
}

global_f b32
AssetFileLoadReflected(engine_shared_data_t *shared_data, char *path, u32 asset_type, void *data, arena_t *arena,
                       char *error, u32 *warning_count)
{
	// Its lists go to arena while the file's text is still needed: the text goes to the temporary memory, which cannot be that arena.
	MAYORANA_ASSERT(arena != &g_memory.transient);

	// A Data Asset class: its struct.
	asset_type_desc_t *asset_type_desc = AssetTypeDesc(asset_type);
	type_definition *struct_type = (asset_type_desc && asset_type_desc->b_data_asset) ? ReflectionFindType(asset_type_desc->meta_type) : 0;
	if(!struct_type || !(struct_type->flags & TypeFlag_IsStruct))
	{
		SerializerCopyError(error, "there is no class of Data Asset of that number");
		return false;
	}
	bytes_set(data, 0, struct_type->size);

	// The block goes to data only if the file is of this class (blocks.reflected_asset_type); the arena gets back what its lists took if
	// the reading fails.
	asset_desc_t asset;
	level_actor_desc_t actor; // not its class: an error below
	animation_t animation;
	asset_file_blocks_t blocks = { &actor, 0, &animation, 0, data, asset_type };
	arena_t before = *arena;
	if(!AssetFileLoadAll(shared_data, path, arena, &asset, &blocks, error))
	{
		*arena = before;
		bytes_set(data, 0, struct_type->size);
		return false;
	}
	if(asset.type != asset_type)
	{
		*arena = before;
		bytes_set(data, 0, struct_type->size);
		SerializerCopyError(error, "it is not an asset of that class");
		return false;
	}
	if(warning_count)
	{
		*warning_count = asset.warning_count;
	}
	return true;
}

global_f b32
AssetFileSaveReflected(char *path, u32 asset_type, void *data)
{
	asset_type_desc_t *asset_type_desc = AssetTypeDesc(asset_type);
	if(!asset_type_desc || (asset_type_desc->meta_type == MetaType_none))
	{
		LOG(LogAssetFile, Warning, "There is no reflected class of asset %u: %s not saved", asset_type, path);
		return false;
	}

	// The header, its members (its lists as blocks), the end.
	SCRATCH_ARENA(&g_memory.transient); // what is only needed while it works: never the arena of what it gives
	serializer_writer_t writer = SerializerWriterBegin(temp_arena, REFLECTED_ASSET_FILE_MAX_SIZE);
	AssetFileWriteHeader(&writer, asset_type_desc);
	SerializerWriteMembers(&writer, asset_type_desc->meta_type, data);
	SerializerWriteBlockEnd(&writer);
	if(writer.b_error)
	{
		return false;
	}
	return SerializerDiskWrite(path, SerializerWriterResult(&writer));
}

global_f b32
AnimationAssetSave(char *path, animation_t *animation)
{
	SCRATCH_ARENA(&g_memory.transient); // what is only needed while it works: never the arena of what it gives

	serializer_writer_t writer = SerializerWriterBegin(temp_arena, ANIMATION_FILE_MAX_SIZE);
	AssetFileWriteHeader(&writer, AssetTypeDesc(AssetType_Animation));
	AnimationWriteMembers(&writer, animation);
	SerializerWriteBlockEnd(&writer);
	if(writer.b_error)
	{
		return false;
	}
	return SerializerDiskWrite(path, SerializerWriterResult(&writer));
}

/** Letters, digits, '-', '_', '.', ' ': fine in a file name on every system. */
internal_f b32
AssetFileIsNameChar(char c)
{
	return ((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) || ((c >= '0') && (c <= '9')) ||
		(c == '-') || (c == '_') || (c == '.') || (c == ' ');
}

#define ASSET_FILE_MAX_SAME_NAME 999

global_f b32
AssetFileNewPath(char *path, char *folder, char *name, char **reason)
{
	u32 folder_length = cstr_size(folder);
	u32 name_length = cstr_size(name);
	u32 extension_length = cstr_size(ASSET_FILE_EXTENSION);
	// '/', '_' and the number, and the 0 at the end.
	if(folder_length + 1 + name_length + 1 + TEXT_NUMBER_MAX_CHARS + extension_length + 1 > PLATFORM_MAX_PATH)
	{
		*reason = "the name is too long for a file";
		LOG(LogAssetFile, Warning, "The name is too long for a file: %s", name);
		return false;
	}
	if(!PlatformCreateDirectory(folder))
	{
		*reason = "the folder could not be made";
		LOG(LogAssetFile, Error, "Could not make the folder %s", folder);
		return false;
	}

	// A folder ending in '/' (ActorsDir()) gets no other: the path is the one the scan writes.
	bytes_copy(path, folder, folder_length);
	if((folder_length == 0) || (folder[folder_length - 1] != '/'))
	{
		path[folder_length++] = '/';
	}
	char *base = path + folder_length;
	for(u32 idx = 0;
		idx < name_length;
		++idx)
	{
		base[idx] = AssetFileIsNameChar(name[idx]) ? name[idx] : '_';
	}
	char *base_end = base + name_length;

	for(u32 number = 1;
		number <= ASSET_FILE_MAX_SAME_NAME;
		++number)
	{
		char *end = base_end;
		if(number > 1)
		{
			*end++ = '_';
			end += TextWriteU32(end, TEXT_NUMBER_MAX_CHARS, number);
		}
		bytes_copy(end, (void*)ASSET_FILE_EXTENSION, extension_length + 1); // with the 0
		if(!PlatformFileExists(path))
		{
			return true;
		}
	}
	*reason = "there are too many files with that name";
	LOG(LogAssetFile, Warning, "%u files are already called %s", ASSET_FILE_MAX_SAME_NAME, name);
	return false;
}

global_f name_t
ActorAssetSaveNew(engine_shared_data_t *shared_data, char *folder, level_actor_desc_t *actor,
                  char **reason)
{
	char *unused_reason;
	reason = reason ? reason : &unused_reason;
	*reason = 0;
	if(NameIsNone(actor->name))
	{
		*reason = "the actor needs a name, the file is called like it";
		LOG(LogAssetFile, Warning, "The actor has no name to call the file");
		return NAME_NONE;
	}

	char path[PLATFORM_MAX_PATH];
	if(!AssetFileNewPath(path, folder, NameText(actor->name), reason))
	{
		return NAME_NONE;
	}
	if(!ActorAssetSave(path, actor))
	{
		*reason = "the file could not be written";
		LOG(LogAssetFile, Error, "Could NOT write %s", path);
		return NAME_NONE;
	}
	LOG(LogAssetFile, Log, "Saved %s", path);
	return NameFromText(SUBSYSTEM(shared_data, StringTable), path);
}
