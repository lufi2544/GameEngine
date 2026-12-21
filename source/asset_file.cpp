/* date = December 18th 2026 */

#define ASSET_FILE_MAX_SIZE       Kilobyte(16)  // text of the biggest asset we write...
#define ADDON_SHAPE_FILE_MAX_SIZE Kilobyte(512) // ... but this one: a line per point, 4096 at most
#define ANIMATION_FILE_MAX_SIZE   Kilobyte(64)  // ... and this one: 32 states, each up to two long names

/** Where the block goes, for the types whose block is not a reflected struct. */
struct asset_file_blocks_t
{
	level_actor_desc_t *actor;
	addon_shape_t *shape;      // 0 = only checked
	animation_t *animation;
	widget_asset_t *widget;    // 0 = only checked
	void *game;                // one of the game's classes (its struct); 0 = skipped
	arena_t *game_arena;       // where its lists go
};

/** The type called this in asset files ("Texture"), the engine's or one of the game's ("Dialog"); 0 if there is none. */
internal_f asset_type_desc_t*
AssetFileFindType(serializer_token_t name)
{
	for(u32 type = AssetType_None + 1;
		type < AssetType_Num;
		++type)
	{
		asset_type_desc_t *desc = AssetTypeDesc(type);
		if(desc->file_name && SerializerTokenEquals(name, desc->file_name))
		{
			return desc;
		}
	}
	for(u32 idx = 0;
		idx < GameTypesAssetTypeCount();
		++idx)
	{
		asset_type_desc_t *desc = &GameTypesAssetTypeAt(idx)->desc;
		if(SerializerTokenEquals(name, desc->file_name))
		{
			return desc;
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

/** The whole file. */
internal_f b32
AssetFileReadAll(serializer_reader_t *reader, asset_desc_t *asset, asset_file_blocks_t *blocks)
{
	*asset = {};

	// The version goes first: nothing after it can be trusted if it is not ours.
	serializer_token_t key = SerializerPeekToken(reader);
	if(!SerializerTokenEquals(key, "version"))
	{
		SerializerReaderFail(reader, "an asset file starts with its version", key);
		return false;
	}
	SerializerReadKey(reader, &key);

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

	key = SerializerPeekToken(reader);
	if(!SerializerTokenEquals(key, "asset"))
	{
		SerializerReaderFail(reader, "expected 'asset'", key);
		return false;
	}
	SerializerReadKey(reader, &key);

	serializer_token_t name;
	if(!SerializerReadWord(reader, &name))
	{
		return false;
	}
	asset_type_desc_t *type = AssetFileFindType(name);
	if(!type)
	{
		SerializerReaderFail(reader, "unknown asset type", name);
		return false;
	}

	// Every member of the union starts at the same address: it is the block's struct, whatever the type.
	asset->type = type->type;
	if(type->type == AssetType_Actor)
	{
		if(!LevelActorRead(reader, blocks->actor))
		{
			return false;
		}
	}
	else if(type->type == AssetType_AddonShape)
	{
		if(!AddonShapeRead(reader, blocks->shape))
		{
			return false;
		}
	}
	else if(type->type == AssetType_Animation)
	{
		if(!AnimationRead(reader, blocks->animation))
		{
			return false;
		}
	}
	else if(type->type >= GAME_ASSET_TYPE_FIRST)
	{
		// One of the game's: read whole only where it is used (GameAssetLoad); here, to know what it is.
		if(blocks->game)
		{
			if(!GameAssetRead(reader, GameTypesFindAssetType(type->type), blocks->game, blocks->game_arena))
			{
				return false;
			}
		}
		else
		{
			SerializerSkipValue(reader);
		}
	}
	else if(type->type == AssetType_Widget)
	{
		static widget_asset_t checked; // big; engine thread only (scans and loads)
		if(!WidgetRead(reader, blocks->widget ? blocks->widget : &checked))
		{
			return false;
		}
	}
	else if(!SerializerReadValue(reader, type->meta_type, &asset->texture))
	{
		return false;
	}
	if(type->source_extension && NameIsNone(AssetFileSource(asset)))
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
AssetFileWriteHeader(serializer_writer_t *writer, asset_type_desc_t *type)
{
	u32 version = ASSET_FILE_VERSION;
	SerializerWriteValue(writer, "version", MetaType_u32, &version);
	SerializerWriteBlockBegin(writer, "asset", type->file_name);
}

global_f void
AssetFileWrite(serializer_writer_t *writer, asset_desc_t *asset)
{
	asset_type_desc_t *type = AssetTypeDesc(asset->type);
	if(!type || (type->meta_type == MetaType_none)) // they have their own: ActorAssetSave...
	{
		LOG(LogAssetFile, Warning, "Type %u cannot be written like this", asset->type);
		writer->b_error = true;
		return;
	}

	AssetFileWriteHeader(writer, type);
	SerializerWriteMembers(writer, type->meta_type, &asset->texture);
	SerializerWriteBlockEnd(writer);
}

internal_f b32
AssetFileLoadAll(arena_t *scratch_arena, char *path, string_table_t *string_table, asset_desc_t *asset,
                 asset_file_blocks_t *blocks, char *error)
{
	error[0] = 0;

	// The text is only needed while parsing: the strings end up in the string table.
	SCRATCH_ARENA(scratch_arena);

	buffer_t file = {};
	if(!SerializerDiskRead(temp_arena, path, &file))
	{
		SerializerCopyError(error, "could not read the file");
		return false;
	}

	serializer_reader_t reader = SerializerReaderBegin(file, string_table);
	if(!AssetFileReadAll(&reader, asset, blocks))
	{
		SerializerCopyError(error, reader.error);
		return false;
	}
	return true;
}

global_f b32
AssetFileSave(arena_t *scratch_arena, char *path, asset_desc_t *asset)
{
	SCRATCH_ARENA(scratch_arena);

	serializer_writer_t writer = SerializerWriterBegin(temp_arena, ASSET_FILE_MAX_SIZE);
	AssetFileWrite(&writer, asset);
	if(writer.b_error)
	{
		return false;
	}
	return SerializerDiskWrite(path, SerializerWriterResult(&writer));
}

global_f b32
AssetFileLoad(arena_t *scratch_arena, char *path, string_table_t *string_table, asset_desc_t *asset, char *error)
{
	level_actor_desc_t actor; // both read to know the file is right, and dropped
	animation_t animation;
	asset_file_blocks_t blocks = { &actor, 0, &animation };
	return AssetFileLoadAll(scratch_arena, path, string_table, asset, &blocks, error);
}

global_f b32
ActorAssetLoad(arena_t *scratch_arena, char *path, string_table_t *string_table, level_actor_desc_t *actor, char *error)
{
	asset_desc_t asset;
	animation_t animation; // not its type: an error below
	asset_file_blocks_t blocks = { actor, 0, &animation };
	if(!AssetFileLoadAll(scratch_arena, path, string_table, &asset, &blocks, error))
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
ActorAssetSave(arena_t *scratch_arena, char *path, level_actor_desc_t *actor)
{
	level_actor_desc_t kind = *actor;
	kind.name = NAME_NONE;
	kind.type = NAME_NONE;
	kind.transform.position.x = 0.0f;
	kind.transform.position.z = 0.0f;

	SCRATCH_ARENA(scratch_arena);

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
AddonShapeAssetLoad(arena_t *scratch_arena, char *path, string_table_t *string_table, addon_shape_t *shape, char *error)
{
	asset_desc_t asset;
	level_actor_desc_t actor; // not its type: an error below, and the same with this one
	animation_t animation;
	asset_file_blocks_t blocks = { &actor, shape, &animation };
	if(!AssetFileLoadAll(scratch_arena, path, string_table, &asset, &blocks, error))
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
AddonShapeAssetSave(arena_t *scratch_arena, char *path, addon_shape_t *shape)
{
	SCRATCH_ARENA(scratch_arena);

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
AnimationAssetLoad(arena_t *scratch_arena, char *path, string_table_t *string_table, animation_t *animation, char *error,
                   u32 *warning_count)
{
	asset_desc_t asset;
	level_actor_desc_t actor; // not its type: an error below
	asset_file_blocks_t blocks = { &actor, 0, animation };
	if(!AssetFileLoadAll(scratch_arena, path, string_table, &asset, &blocks, error))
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
WidgetAssetLoad(arena_t *scratch_arena, char *path, string_table_t *string_table, widget_asset_t *widget, char *error,
                u32 *warning_count)
{
	asset_desc_t asset;
	level_actor_desc_t actor; // not its type: an error below
	asset_file_blocks_t blocks = { &actor, 0, 0, widget };
	if(!AssetFileLoadAll(scratch_arena, path, string_table, &asset, &blocks, error))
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
WidgetAssetSave(arena_t *scratch_arena, char *path, widget_asset_t *widget)
{
	SCRATCH_ARENA(scratch_arena);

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
GameAssetLoad(arena_t *scratch_arena, char *path, string_table_t *string_table, u32 type, void *data, arena_t *arena, char *error,
              u32 *warning_count)
{
	game_asset_type_t *game_type = GameTypesFindAssetType(type);
	type_definition *struct_type = game_type ? SerializerFindType(game_type->desc.meta_type) : 0;
	if(!struct_type)
	{
		SerializerCopyError(error, "the game has no such class of asset");
		return false;
	}
	bytes_set(data, 0, struct_type->size);

	asset_desc_t asset;
	level_actor_desc_t actor; // not its type: an error below
	animation_t animation;
	asset_file_blocks_t blocks = { &actor, 0, &animation, 0, 0, 0 };
	// Its lists are read before it is known to be of this class: the arena gets back what they took if it is not.
	arena_t before = *arena;
	blocks.game = data;
	blocks.game_arena = arena;
	if(!AssetFileLoadAll(scratch_arena, path, string_table, &asset, &blocks, error))
	{
		*arena = before;
		return false;
	}
	if(asset.type != type)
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
GameAssetSave(arena_t *scratch_arena, char *path, u32 type, void *data)
{
	game_asset_type_t *game_type = GameTypesFindAssetType(type);
	if(!game_type)
	{
		LOG(LogAssetFile, Warning, "The game has no class of asset %u: %s not saved", type, path);
		return false;
	}
	SCRATCH_ARENA(scratch_arena);
	serializer_writer_t writer = SerializerWriterBegin(temp_arena, GAME_ASSET_FILE_MAX_SIZE);
	AssetFileWriteHeader(&writer, &game_type->desc);
	GameAssetWriteBlock(&writer, game_type, data);
	SerializerWriteBlockEnd(&writer);
	if(writer.b_error)
	{
		return false;
	}
	return SerializerDiskWrite(path, SerializerWriterResult(&writer));
}

global_f b32
AnimationAssetSave(arena_t *scratch_arena, char *path, animation_t *animation)
{
	SCRATCH_ARENA(scratch_arena);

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
ActorAssetSaveNew(arena_t *scratch_arena, char *folder, string_table_t *string_table, level_actor_desc_t *actor,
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
	if(!ActorAssetSave(scratch_arena, path, actor))
	{
		*reason = "the file could not be written";
		LOG(LogAssetFile, Error, "Could NOT write %s", path);
		return NAME_NONE;
	}
	LOG(LogAssetFile, Log, "Saved %s", path);
	return NameFromText(string_table, path);
}
