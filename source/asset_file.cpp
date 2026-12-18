/* date = December 18th 2026 */

#define ASSET_FILE_MAX_SIZE Kilobyte(16) // text of the biggest asset we write

/** The type called this in asset files ("Texture"), 0 if there is none. */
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
	return 0;
}

global_f string_t*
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
	return 0;
}

global_f void
AssetFileSetSource(asset_desc_t *asset, string_t *source)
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

global_f b32
AssetFileRead(serializer_reader_t *reader, asset_desc_t *asset)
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
	if(!SerializerReadValue(reader, type->meta_type, &asset->texture))
	{
		return false;
	}
	if(!AssetFileSource(asset))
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

global_f void
AssetFileWrite(serializer_writer_t *writer, asset_desc_t *asset)
{
	asset_type_desc_t *type = AssetTypeDesc(asset->type);
	if(!type || !type->file_name)
	{
		MAYORANA_LOG("Asset file: type %u has no asset file", asset->type);
		writer->b_error = true;
		return;
	}

	u32 version = ASSET_FILE_VERSION;
	SerializerWriteValue(writer, "version", MetaType_u32, &version);
	SerializerWriteBlockBegin(writer, "asset", type->file_name);
	SerializerWriteMembers(writer, type->meta_type, &asset->texture);
	SerializerWriteBlockEnd(writer);
}

global_f b32
AssetFileLoad(arena_t *scratch_arena, char *path, string_table_t *strings, asset_desc_t *asset, char *error)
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

	serializer_reader_t reader = SerializerReaderBegin(file, strings);
	if(!AssetFileRead(&reader, asset))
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
