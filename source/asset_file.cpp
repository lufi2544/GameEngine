/* date = December 18th 2026 */

#define ASSET_FILE_MAX_SIZE       Kilobyte(16)  // text of the biggest asset we write...
#define ADDON_SHAPE_FILE_MAX_SIZE Kilobyte(512) // ... but this one: a line per point, 4096 at most
#define ANIMATION_FILE_MAX_SIZE   Kilobyte(64)  // ... and this one: 32 states, each up to two long names
#define REFLECTED_ASSET_FILE_MAX_SIZE Kilobyte(256) // ... and a Data Asset (a dialog: its arrays of lines)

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
 * The block is the class's: a reflected struct read by its members (Texture, Mesh, a Data Asset: a dialog), or one with
 * a reader of its own (an actor, an addon shape, an animation, a widget). One asset per file: nothing after the block.
 * data: where the block of an asset_type goes (level_actor_desc_t, addon_shape_t, a dialog...); a file of another class does not
 * go there (it could be bigger): an error. 0 = the file is only checked, and asset says what it is. */
internal_f b32
AssetFileReadAll(serializer_reader_t *reader, asset_desc_t *asset, u32 asset_type, void *data)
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

	asset->type = asset_type_desc->asset_type;
	if(data && (asset->type != asset_type))
	{
		SerializerReaderFail(reader, "it is not an asset of that class", name);
		return false;
	}

	// The block: a class with a reader of its own (only to check it, into memory that is dropped)...
	SCRATCH_ARENA(&g_memory.transient);
	b32 b_read = true;
	if(asset->type == AssetType_Actor)
	{
		b_read = LevelActorRead(reader, data ? (level_actor_desc_t*)data : push_struct(temp_arena, level_actor_desc_t));
	}
	else if(asset->type == AssetType_AddonShape)
	{
		b_read = AddonShapeRead(reader, (addon_shape_t*)data); // 0: only checked
	}
	else if(asset->type == AssetType_Animation)
	{
		b_read = AnimationRead(reader, data ? (animation_t*)data : push_struct(temp_arena, animation_t));
	}
	else if(asset->type == AssetType_Widget)
	{
		b_read = WidgetRead(reader, data ? (widget_asset_t*)data : push_struct(temp_arena, widget_asset_t));
	}
	else if(data)
	{
		// ... or a reflected struct: a Data Asset...
		b_read = SerializerReadValue(reader, asset_type_desc->meta_type, data);
	}
	else if(!AssetTypeIsDataAsset(asset->type))
	{
		// ... or the engine's, members of the union (they all start at the same address).
		b_read = SerializerReadValue(reader, asset_type_desc->meta_type, &asset->texture);
	}
	else
	{
		SerializerSkipValue(reader); // a scan only needs the class of a Data Asset
	}
	if(!b_read)
	{
		return false;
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
	return AssetFileReadAll(reader, asset, AssetType_None, 0);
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
	if(!asset_type_desc || (asset_type_desc->meta_type == MetaType_none) || AssetTypeIsDataAsset(asset->type)) // they have their own: ActorAssetSave...
	{
		LOG(LogAssetFile, Warning, "Type %u cannot be written like this", asset->type);
		writer->b_error = true;
		return;
	}

	AssetFileWriteHeader(writer, asset_type_desc);
	SerializerWriteMembers(writer, asset_type_desc->meta_type, &asset->texture);
	SerializerWriteBlockEnd(writer);
}

/** The text of a file read and checked (asset_type, data: AssetFileReadAll). */
internal_f b32
AssetFileParse(engine_shared_data_t *shared_data, buffer_t text, asset_desc_t *asset, u32 asset_type, void *data, char *error)
{
	serializer_reader_t reader = SerializerReaderBegin(text, SUBSYSTEM(shared_data, StringTable));
	if(!AssetFileReadAll(&reader, asset, asset_type, data))
	{
		SerializerCopyError(error, reader.error);
		return false;
	}
	return true;
}

/** The file read and checked (asset_type, data: AssetFileReadAll). */
internal_f b32
AssetFileLoadAll(engine_shared_data_t *shared_data, char *path, asset_desc_t *asset, u32 asset_type, void *data, char *error)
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

	return AssetFileParse(shared_data, file, asset, asset_type, data, error);
}

/** The file of an asset of this class into data. False, with error, if it is of another one (not_that_class) or cannot be read. */
internal_f b32
AssetFileLoadBlock(engine_shared_data_t *shared_data, char *path, u32 asset_type, void *data, char *not_that_class, char *error,
                   u32 *warning_count)
{
	asset_desc_t asset = {};
	if(!AssetFileLoadAll(shared_data, path, &asset, asset_type, data, error))
	{
		// The class was read, and it is another: said without the line, it is the whole file that is wrong.
		if((asset.type != AssetType_None) && (asset.type != asset_type))
		{
			SerializerCopyError(error, not_that_class);
		}
		return false;
	}
	if(warning_count)
	{
		*warning_count = asset.warning_count;
	}
	return true;
}

/** A text to write an asset file of this class in: its header is there, its members come next. */
internal_f serializer_writer_t
AssetFileSaveBegin(arena_t *arena, u32 asset_type, u32 size_max)
{
	serializer_writer_t writer = SerializerWriterBegin(arena, size_max);
	AssetFileWriteHeader(&writer, AssetTypeDesc(asset_type));
	return writer;
}

/** The end of the block, and the text to its file. */
internal_f b32
AssetFileSaveEnd(serializer_writer_t *writer, char *path)
{
	SerializerWriteBlockEnd(writer);
	return !writer->b_error && SerializerDiskWrite(path, SerializerWriterResult(writer));
}

global_f b32
AssetFileLoad(engine_shared_data_t *shared_data, char *path, asset_desc_t *asset, char *error)
{
	return AssetFileLoadAll(shared_data, path, asset, AssetType_None, 0, error);
}

global_f b32
AssetFileSave(char *path, asset_desc_t *asset)
{
	if(AssetTypeIsDataAsset(asset->type))
	{
		LOG(LogAssetFile, Warning, "%s not saved: a Data Asset is written with its struct (AssetFileSaveReflected)", path);
		return false;
	}
	return AssetFileSaveReflected(path, asset->type, &asset->texture); // the members of the union start at the same address
}

global_f b32
ActorAssetLoad(engine_shared_data_t *shared_data, char *path, level_actor_desc_t *actor, char *error)
{
	return AssetFileLoadBlock(shared_data, path, AssetType_Actor, actor, "it is not an actor asset", error, 0);
}

global_f b32
ActorAssetSave(char *path, level_actor_desc_t *actor)
{
	level_actor_desc_t kind = *actor;
	kind.name = NAME_NONE;
	kind.type = NAME_NONE;
	kind.transform.position.x = 0.0f;
	kind.transform.position.z = 0.0f;

	SCRATCH_ARENA(&g_memory.transient);
	serializer_writer_t writer = AssetFileSaveBegin(temp_arena, AssetType_Actor, ASSET_FILE_MAX_SIZE);
	LevelActorWriteMembers(&writer, &kind);
	return AssetFileSaveEnd(&writer, path);
}

global_f b32
AddonShapeAssetLoad(engine_shared_data_t *shared_data, char *path, addon_shape_t *shape, char *error)
{
	return AssetFileLoadBlock(shared_data, path, AssetType_AddonShape, shape, "it is not an addon shape", error, 0);
}

global_f b32
AddonShapeAssetSave(char *path, addon_shape_t *shape)
{
	SCRATCH_ARENA(&g_memory.transient);
	serializer_writer_t writer = AssetFileSaveBegin(temp_arena, AssetType_AddonShape, ADDON_SHAPE_FILE_MAX_SIZE);
	if(shape)
	{
		AddonShapeWriteMembers(&writer, shape);
	}
	return AssetFileSaveEnd(&writer, path);
}

global_f b32
AnimationAssetLoad(engine_shared_data_t *shared_data, char *path, animation_t *animation, char *error,
                   u32 *warning_count)
{
	return AssetFileLoadBlock(shared_data, path, AssetType_Animation, animation, "it is not an animation", error, warning_count);
}

global_f b32
AnimationAssetSave(char *path, animation_t *animation)
{
	SCRATCH_ARENA(&g_memory.transient);
	serializer_writer_t writer = AssetFileSaveBegin(temp_arena, AssetType_Animation, ANIMATION_FILE_MAX_SIZE);
	AnimationWriteMembers(&writer, animation);
	return AssetFileSaveEnd(&writer, path);
}

global_f b32
WidgetAssetLoad(engine_shared_data_t *shared_data, char *path, widget_asset_t *widget, char *error,
                u32 *warning_count)
{
	return AssetFileLoadBlock(shared_data, path, AssetType_Widget, widget, "it is not a widget", error, warning_count);
}

global_f b32
WidgetAssetSave(char *path, widget_asset_t *widget)
{
	SCRATCH_ARENA(&g_memory.transient);
	serializer_writer_t writer = AssetFileSaveBegin(temp_arena, AssetType_Widget, WIDGET_FILE_MAX_SIZE);
	WidgetWriteMembers(&writer, widget);
	return AssetFileSaveEnd(&writer, path);
}

global_f b32
AssetFileLoadReflected(engine_shared_data_t *shared_data, char *path, u32 asset_type, void *data, char *error, u32 *warning_count)
{
	// A Data Asset class: its struct.
	type_definition *struct_type = AssetTypeIsDataAsset(asset_type) ? ReflectionFindType(AssetTypeDesc(asset_type)->meta_type) : 0;
	if(!struct_type || !(struct_type->flags & TypeFlag_IsStruct))
	{
		SerializerCopyError(error, "there is no class of Data Asset of that number");
		return false;
	}

	// Zeroed before, and again if it fails halfway.
	bytes_set(data, 0, struct_type->size);
	if(!AssetFileLoadBlock(shared_data, path, asset_type, data, "it is not an asset of that class", error, warning_count))
	{
		bytes_set(data, 0, struct_type->size);
		return false;
	}
	return true;
}

global_f b32
AssetFileMemberIsSource(member_definition *member)
{
	return (member->meta_type == MetaType_name_t) && !(member->flags & (MemberFlag_IsArray | MemberFlag_IsPointer)) &&
		cstr_compare((char*)member->name, (char*)"source");
}

global_f name_t*
AssetFileTextSource(u32 asset_type, void *data)
{
	asset_type_desc_t *asset_type_desc = AssetTypeDesc(asset_type);
	type_definition *type = (asset_type_desc && asset_type_desc->text_extension) ? ReflectionFindType(asset_type_desc->meta_type) : 0;
	for(u32 idx = 0;
		type && (idx < type->member_count);
		++idx)
	{
		member_definition *member = (member_definition*)&type->members[idx];
		if(AssetFileMemberIsSource(member))
		{
			return (name_t*)((u8*)data + member->offset);
		}
	}
	return 0;
}

/** The struct of a reflected class, whole; but one that is made by hand does not say that it comes from no text. */
internal_f void
AssetFileWriteReflected(serializer_writer_t *writer, asset_type_desc_t *asset_type_desc, void *data)
{
	name_t *source = AssetFileTextSource(asset_type_desc->asset_type, data);
	if(!source || !NameIsNone(*source))
	{
		SerializerWriteMembers(writer, asset_type_desc->meta_type, data);
		return;
	}
	type_definition *type = ReflectionFindType(asset_type_desc->meta_type);
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = SerializerMember(type, idx);
		if(!AssetFileMemberIsSource(member))
		{
			SerializerWriteMember(writer, member, data);
		}
	}
}

global_f b32
AssetFileSaveReflected(char *path, u32 asset_type, void *data)
{
	asset_type_desc_t *asset_type_desc = AssetTypeDesc(asset_type);
	if(!asset_type_desc || (asset_type_desc->meta_type == MetaType_none)) // they have their own: ActorAssetSave...
	{
		LOG(LogAssetFile, Warning, "There is no reflected class of asset %u: %s not saved", asset_type, path);
		return false;
	}
	SCRATCH_ARENA(&g_memory.transient);
	serializer_writer_t writer = AssetFileSaveBegin(temp_arena, asset_type, REFLECTED_ASSET_FILE_MAX_SIZE);
	AssetFileWriteReflected(&writer, asset_type_desc, data);
	return AssetFileSaveEnd(&writer, path);
}

global_f b32
AssetFileWriteText(arena_t *arena, u32 asset_type, void *data, buffer_t *text)
{
	asset_type_desc_t *asset_type_desc = AssetTypeDesc(asset_type);
	if(!asset_type_desc || ((asset_type != AssetType_Actor) && (asset_type_desc->meta_type == MetaType_none)))
	{
		return false;
	}
	serializer_writer_t writer = AssetFileSaveBegin(arena, asset_type, REFLECTED_ASSET_FILE_MAX_SIZE);
	if(asset_type == AssetType_Actor)
	{
		LevelActorWriteMembers(&writer, (level_actor_desc_t*)data);
	}
	else
	{
		AssetFileWriteReflected(&writer, asset_type_desc, data);
	}
	SerializerWriteBlockEnd(&writer);
	*text = SerializerWriterResult(&writer);
	return !writer.b_error;
}

global_f b32
AssetFileReadText(engine_shared_data_t *shared_data, buffer_t text, u32 asset_type, void *data, char *error)
{
	asset_desc_t asset = {};
	error[0] = 0;
	return AssetFileParse(shared_data, text, &asset, asset_type, data, error);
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
AssetFileNewPath(char *path, char *folder, char *name, char **reason, char *extension)
{
	u32 folder_length = cstr_size(folder);
	u32 name_length = cstr_size(name);
	u32 extension_length = cstr_size(extension);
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
		bytes_copy(end, extension, extension_length + 1); // with the 0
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
