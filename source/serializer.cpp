/* date = December 17th 2026 */

enum enum_serializer_token
{
	enum_serializer_token_none,
	enum_serializer_token_open,   // {
	enum_serializer_token_close,  // }
	enum_serializer_token_word,   // name, number, enum value, true / false
	enum_serializer_token_string, // "..." (text without the quotes, escapes still in it)
	enum_serializer_token_end,
	enum_serializer_token_error,  // string without its closing quote
};

/* How each primitive is written / read. The primitives are the first meta types (right after MetaType_none, in this
 * order), so the table is indexed with meta_type - 1. 64 bit integers and f64 are not needed by any data yet. */
enum enum_serializer_kind
{
	enum_serializer_kind_unsigned,
	enum_serializer_kind_signed,
	enum_serializer_kind_float,
	enum_serializer_kind_bool,
	enum_serializer_kind_unsupported,
};

struct serializer_primitive_desc_t
{
	u32 meta_type;
	u32 kind;
	u32 size;
};

static const serializer_primitive_desc_t k_serializer_primitives[] =
{
	{ MetaType_u8,   enum_serializer_kind_unsigned,    1 },
	{ MetaType_u16,  enum_serializer_kind_unsigned,    2 },
	{ MetaType_u32,  enum_serializer_kind_unsigned,    4 },
	{ MetaType_u64,  enum_serializer_kind_unsupported, 8 },
	{ MetaType_s8,   enum_serializer_kind_signed,      1 },
	{ MetaType_s16,  enum_serializer_kind_signed,      2 },
	{ MetaType_s32,  enum_serializer_kind_signed,      4 },
	{ MetaType_s64,  enum_serializer_kind_unsupported, 8 },
	{ MetaType_f32,  enum_serializer_kind_float,       4 },
	{ MetaType_f64,  enum_serializer_kind_unsupported, 8 },
	{ MetaType_bool, enum_serializer_kind_bool,        1 },
};
static_assert(ArrayCount(k_serializer_primitives) == MetaType_bool, "One entry per primitive meta type, in meta_type order");

/* The tables are const (k_ table, and the generated reflection tables): the only casts to plain pointers live in
 * these three functions, the rest of the serializer has no const. */
internal_f serializer_primitive_desc_t*
SerializerFindPrimitive(u32 meta_type)
{
	if((meta_type == MetaType_none) || (meta_type > MetaType_bool))
	{
		return 0;
	}
	return (serializer_primitive_desc_t*)&k_serializer_primitives[meta_type - 1];
}

internal_f member_definition*
SerializerMember(type_definition *type, u32 idx)
{
	return (member_definition*)&type->members[idx];
}

/** Unsigned value of 1, 2 or 4 bytes (enums and unsigned primitives). Little endian, like every target we have. */
internal_f u32
SerializerLoadUnsigned(void *data, u32 size)
{
	u32 value = 0;
	bytes_copy(&value, data, size);
	return value;
}

internal_f s32
SerializerLoadSigned(void *data, u32 size)
{
	if(size == 1)
	{
		s8 value;
		bytes_copy(&value, data, 1);
		return value;
	}
	if(size == 2)
	{
		s16 value;
		bytes_copy(&value, data, 2);
		return value;
	}

	s32 value;
	bytes_copy(&value, data, 4);
	return value;
}

/////////////////////////////
/// WRITING

global_f serializer_writer_t
SerializerWriterBegin(arena_t *arena, u64 capacity)
{
	serializer_writer_t writer = {};

	// push_size asserts when the arena is full: check first, a writer without memory just reports an error.
	if(arena->used + capacity > arena->size)
	{
		LOG(LogSerializer, Error, "No space for a %llu byte buffer", capacity);
		writer.b_error = true;
		return writer;
	}

	writer.data = (u8*)push_size(arena, capacity);
	writer.capacity = capacity;
	return writer;
}

global_f buffer_t
SerializerWriterResult(serializer_writer_t *writer)
{
	buffer_t result;
	result.data = writer->data;
	result.size = writer->size;
	return result;
}

internal_f void
SerializerWriterFail(serializer_writer_t *writer, char *message, char *name)
{
	if(!writer->b_error)
	{
		LOG(LogSerializer, Warning, "%s (%s)", message, name);
	}
	writer->b_error = true;
}

internal_f void
SerializerAppend(serializer_writer_t *writer, void *bytes, u64 count)
{
	if(writer->b_error)
	{
		return;
	}

	if(writer->size + count > writer->capacity)
	{
		SerializerWriterFail(writer, "buffer full", "writer");
		return;
	}

	bytes_copy(writer->data + writer->size, bytes, (u32)count);
	writer->size += count;
}

internal_f void
SerializerAppendText(serializer_writer_t *writer, char *text)
{
	SerializerAppend(writer, text, cstr_size(text));
}

internal_f void
SerializerAppendIndent(serializer_writer_t *writer)
{
	for(u32 idx = 0;
		idx < writer->depth;
		++idx)
	{
		SerializerAppend(writer, (char*)"\t", 1);
	}
}

internal_f void
SerializerWriteString(serializer_writer_t *writer, string_t *string)
{
	SerializerAppend(writer, (char*)"\"", 1);

	// A null string is written as "", which reads back as null.
	if(string && string->buffer.data)
	{
		char *text = string->to_cstr();
		for(u32 idx = 0;
			text[idx];
			++idx)
		{
			char c = text[idx];
			if(c == '"')
			{
				SerializerAppendText(writer, "\\\"");
			}
			else if(c == '\\')
			{
				SerializerAppendText(writer, "\\\\");
			}
			else if(c == '\n')
			{
				SerializerAppendText(writer, "\\n");
			}
			else
			{
				SerializerAppend(writer, &c, 1);
			}
		}
	}

	SerializerAppend(writer, (char*)"\"", 1);
}

internal_f void
SerializerWritePrimitive(serializer_writer_t *writer, serializer_primitive_desc_t *primitive, void *data)
{
	char text[TEXT_NUMBER_MAX_CHARS];
	u32 length = 0;

	if(primitive->kind == enum_serializer_kind_unsigned)
	{
		length = TextWriteU32(text, sizeof(text), SerializerLoadUnsigned(data, primitive->size));
	}
	else if(primitive->kind == enum_serializer_kind_signed)
	{
		length = TextWriteS32(text, sizeof(text), SerializerLoadSigned(data, primitive->size));
	}
	else if(primitive->kind == enum_serializer_kind_float)
	{
		f32 value;
		bytes_copy(&value, data, sizeof(value));
		length = TextWriteF32(text, sizeof(text), value);
	}
	else if(primitive->kind == enum_serializer_kind_bool)
	{
		bool value;
		bytes_copy(&value, data, sizeof(value));
		SerializerAppendText(writer, value ? (char*)"true" : (char*)"false");
		return;
	}
	else
	{
		SerializerWriterFail(writer, "primitive type not supported yet", all_type_definitions[primitive->meta_type]->name);
		return;
	}

	SerializerAppend(writer, text, length);
}

/** A name (name.h) or a soft asset (asset_types.h, a name inside): structs, but in the file their text, a plain string. */
internal_f b32
SerializerIsText(u32 meta_type)
{
	return (meta_type == MetaType_name_t) || (meta_type == MetaType_soft_asset_t);
}

/** A struct whose members are all primitives or enums (not arrays) is short enough for one line: position { x 0 y 1 z 0 } */
internal_f b32
SerializerIsInlineStruct(type_definition *type)
{
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = SerializerMember(type, idx);
		type_definition *member_type = ReflectionFindType(member->meta_type);
		if((member->flags & (MemberFlag_IsPointer | MemberFlag_IsArray)) || !member_type || (member_type->flags & TypeFlag_IsStruct))
		{
			return false;
		}
	}
	return true;
}

/** Writes only the value (no name, no line break). */
internal_f void
SerializerWriteInlineValue(serializer_writer_t *writer, u32 meta_type, void *data, char *name)
{
	if(SerializerIsText(meta_type))
	{
		// A name is its text: a plain string in the file, not a block (name.h). A soft asset is its path, a name.
		SerializerWriteString(writer, ((name_t*)data)->string);
		return;
	}

	type_definition *type = ReflectionFindType(meta_type);
	if(!type)
	{
		SerializerWriterFail(writer, "unknown type", name);
		return;
	}

	serializer_primitive_desc_t *primitive = SerializerFindPrimitive(meta_type);
	if(primitive)
	{
		SerializerWritePrimitive(writer, primitive, data);
		return;
	}

	if(type->flags & TypeFlag_IsEnum)
	{
		u32 value = SerializerLoadUnsigned(data, type->size);
		for(u32 idx = 0;
			idx < type->member_count;
			++idx)
		{
			// For enum fields the reflection stores the value in offset.
			if(type->members[idx].offset == value)
			{
				SerializerAppendText(writer, type->members[idx].name);
				return;
			}
		}
		SerializerWriterFail(writer, "enum value has no name", name);
		return;
	}

	// Inline struct: { a 1 b 2 }
	SerializerAppendText(writer, "{ ");
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = SerializerMember(type, idx);
		SerializerAppendText(writer, member->name);
		SerializerAppend(writer, (char*)" ", 1);
		SerializerWriteInlineValue(writer, member->meta_type, (u8*)data + member->offset, member->name);
		SerializerAppend(writer, (char*)" ", 1);
	}
	SerializerAppend(writer, (char*)"}", 1);
}

/** One "name value" line, or a "name { ... }" block for structs with nested structs or strings. name 0: an element of a list, the
 * same without its name ("{ ... }" or the value alone on its line). */
internal_f void
SerializerWriteNamed(serializer_writer_t *writer, char *name, u32 meta_type, void *data)
{
	SerializerAppendIndent(writer);
	if(name)
	{
		SerializerAppendText(writer, name);
	}

	// A name (name.h) is a struct, but in the file it is its text: one line.
	type_definition *type = ReflectionFindType(meta_type);
	b32 b_block = type && (type->flags & TypeFlag_IsStruct) && !SerializerIsText(meta_type) &&
	              !SerializerIsInlineStruct(type);

	// A value on the line.
	if(!b_block)
	{
		if(name)
		{
			SerializerAppend(writer, (char*)" ", 1);
		}
		SerializerWriteInlineValue(writer, meta_type, data, name ? name : (char*)"an element");
		SerializerAppend(writer, (char*)"\n", 1);
		return;
	}

	// A block: its '{' on the next line after a name, then its members one level in.
	if(name)
	{
		SerializerAppend(writer, (char*)"\n", 1);
		SerializerAppendIndent(writer);
	}
	SerializerAppendText(writer, "{\n");
	writer->depth += 1;
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		SerializerWriteMember(writer, SerializerMember(type, idx), data);
	}
	writer->depth -= 1;
	SerializerAppendIndent(writer);
	SerializerAppendText(writer, "}\n");
}

global_f b32
SerializerBytesAreZero(void *data, u32 size)
{
	for(u32 idx = 0;
		idx < size;
		++idx)
	{
		if(((u8*)data)[idx] != 0)
		{
			return false;
		}
	}
	return true;
}

global_f u32
SerializerArrayUsed(member_definition *member, void *struct_data)
{
	type_definition *element_type = ReflectionFindType(member->meta_type);
	if(!(member->flags & MemberFlag_IsArray) || !element_type)
	{
		return 0;
	}

	// From the end: the first element with a byte that is not zero is the last one used.
	u8 *elements = (u8*)struct_data + member->offset;
	for(u32 used = member->array_count;
		used > 0;
		--used)
	{
		if(!SerializerBytesAreZero(elements + (u64)(used - 1) * element_type->size, element_type->size))
		{
			return used;
		}
	}
	return 0;
}

global_f void
SerializerArrayRemove(member_definition *member, void *struct_data, u32 idx)
{
	u32 used = SerializerArrayUsed(member, struct_data);
	if(idx >= used)
	{
		return;
	}
	u32 element_size = ReflectionFindType(member->meta_type)->size;
	u8 *elements = (u8*)struct_data + member->offset;
	for(u32 at = idx;
		at + 1 < used;
		++at)
	{
		bytes_copy(elements + (u64)at * element_size, elements + (u64)(at + 1) * element_size, element_size);
	}
	bytes_set(elements + (u64)(used - 1) * element_size, 0, element_size);
}

global_f void
SerializerArraySwap(member_definition *member, void *struct_data, u32 a, u32 b)
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 element_size = ReflectionFindType(member->meta_type)->size;
	u8 *element_a = (u8*)struct_data + member->offset + (u64)a * element_size;
	u8 *element_b = (u8*)struct_data + member->offset + (u64)b * element_size;
	void *held = push_size(temp_arena, element_size);
	bytes_copy(held, element_a, element_size);
	bytes_copy(element_a, element_b, element_size);
	bytes_copy(element_b, held, element_size);
}

/** A fixed array (cards[8]): its name, then a value per element up to the last one used, without names, in a block. The zeros after it
 * are not written, nor an array that is all zero: read back, what is not there is zero. */
internal_f void
SerializerWriteArray(serializer_writer_t *writer, member_definition *member, void *struct_data)
{
	type_definition *element_type = ReflectionFindType(member->meta_type);
	if(!element_type)
	{
		SerializerWriterFail(writer, "unknown type of the elements of an array", member->name);
		return;
	}
	u32 used = SerializerArrayUsed(member, struct_data);
	if(used == 0)
	{
		return;
	}

	// Its block, each element one level in: without a name (the array's block names them all).
	SerializerWriteBlockBegin(writer, member->name, 0);
	u8 *elements = (u8*)struct_data + member->offset;
	char *element_name = 0;
	for(u32 idx = 0;
		idx < used;
		++idx)
	{
		u8 *element = elements + (u64)idx * element_type->size;
		SerializerWriteNamed(writer, element_name, member->meta_type, element);
	}
	SerializerWriteBlockEnd(writer);
}

global_f void
SerializerWriteMember(serializer_writer_t *writer, member_definition *member, void *struct_data)
{
	if(member->flags & MemberFlag_IsArray)
	{
		SerializerWriteArray(writer, member, struct_data);
		return;
	}
	if(member->flags & MemberFlag_IsPointer)
	{
		SerializerWriterFail(writer, "pointers cannot be serialized (a text is a name_t)", member->name);
		return;
	}
	SerializerWriteNamed(writer, member->name, member->meta_type, (u8*)struct_data + member->offset);
}

global_f void
SerializerWriteValue(serializer_writer_t *writer, char *name, u32 meta_type, void *data)
{
	SerializerWriteNamed(writer, name, meta_type, data);
}

global_f void
SerializerWriteNameValue(serializer_writer_t *writer, char *key, name_t value)
{
	SerializerWriteNamed(writer, key, MetaType_name_t, &value);
}

/** The bytes of a member in its struct: a pointer's, its type's, or every element of an array (they are inside the struct). 0 = unknown type. */
internal_f u32
SerializerMemberSize(member_definition *member)
{
	if(member->flags & MemberFlag_IsPointer)
	{
		return sizeof(void*);
	}
	type_definition *type = ReflectionFindType(member->meta_type);
	return type ? (type->size * ((member->flags & MemberFlag_IsArray) ? member->array_count : 1)) : 0;
}

global_f void
SerializerWriteWordValue(serializer_writer_t *writer, char *key, char *word)
{
	SerializerAppendIndent(writer);
	SerializerAppendText(writer, key);
	SerializerAppend(writer, (char*)" ", 1);
	SerializerAppendText(writer, word);
	SerializerAppend(writer, (char*)"\n", 1);
}

global_f void
SerializerCopyMember(member_definition *member, void *dest, void *src)
{
	bytes_copy((u8*)dest + member->offset, (u8*)src + member->offset, SerializerMemberSize(member));
}

global_f void
SerializerCopyMembers(u32 meta_type, void *dest, void *src)
{
	type_definition *type = ReflectionFindType(meta_type);
	if(!type || !(type->flags & TypeFlag_IsStruct))
	{
		return;
	}

	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		SerializerCopyMember(SerializerMember(type, idx), dest, src);
	}
}

global_f b32
SerializerMemberEqual(member_definition *member, void *a, void *b)
{
	// A struct inside (or each one of an array of them): member by member too, its padding does not count either.
	type_definition *type = (member->flags & MemberFlag_IsPointer) ? 0 : ReflectionFindType(member->meta_type);
	if(type && (type->flags & TypeFlag_IsStruct))
	{
		u32 element_count = (member->flags & MemberFlag_IsArray) ? member->array_count : 1;
		for(u32 element = 0;
			element < element_count;
			++element)
		{
			u64 at = member->offset + (u64)element * type->size;
			if(!SerializerMembersEqual(member->meta_type, (u8*)a + at, (u8*)b + at))
			{
				return false;
			}
		}
		return true;
	}
	return bytes_compare((u8*)a + member->offset, (u8*)b + member->offset, SerializerMemberSize(member));
}

global_f b32
SerializerMembersEqual(u32 meta_type, void *a, void *b)
{
	type_definition *type = ReflectionFindType(meta_type);
	if(!type || !(type->flags & TypeFlag_IsStruct))
	{
		return false;
	}

	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		if(!SerializerMemberEqual(SerializerMember(type, idx), a, b))
		{
			return false;
		}
	}
	return true;
}

global_f void
SerializerWriteMembers(serializer_writer_t *writer, u32 meta_type, void *data)
{
	type_definition *type = ReflectionFindType(meta_type);
	if(!type || !(type->flags & TypeFlag_IsStruct))
	{
		SerializerWriterFail(writer, "SerializerWriteMembers needs a struct type", type ? (char*)type->name : (char*)"unknown");
		return;
	}

	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		SerializerWriteMember(writer, SerializerMember(type, idx), data);
	}
}

global_f void
SerializerWriteBlockBegin(serializer_writer_t *writer, char *keyword, char *argument)
{
	SerializerAppendIndent(writer);
	SerializerAppendText(writer, keyword);
	if(argument)
	{
		SerializerAppend(writer, (char*)" ", 1);
		SerializerAppendText(writer, argument);
	}
	SerializerAppend(writer, (char*)"\n", 1);
	SerializerAppendIndent(writer);
	SerializerAppendText(writer, "{\n");
	writer->depth += 1;
}

global_f void
SerializerWriteBlockEnd(serializer_writer_t *writer)
{
	if(writer->depth > 0)
	{
		writer->depth -= 1;
	}
	SerializerAppendIndent(writer);
	SerializerAppendText(writer, "}\n");
}

/////////////////////////////
/// READING

global_f serializer_reader_t
SerializerReaderBegin(buffer_t text, string_table_t *string_table)
{
	serializer_reader_t reader = {};
	reader.text = (char*)text.data;
	reader.size = text.size;
	reader.line = 1;
	reader.string_table = string_table;
	return reader;
}

internal_f b32
SerializerIsSpace(char c)
{
	return (c == ' ') || (c == '\t') || (c == '\r') || (c == '\n');
}

internal_f serializer_token_t
SerializerNextToken(serializer_reader_t *reader)
{
	// Spaces, line breaks and # comments are not part of the data.
	while(reader->at < reader->size)
	{
		char c = reader->text[reader->at];
		if(c == '\n')
		{
			reader->line += 1;
			reader->at += 1;
		}
		else if(SerializerIsSpace(c))
		{
			reader->at += 1;
		}
		else if(c == '#')
		{
			while((reader->at < reader->size) && (reader->text[reader->at] != '\n'))
			{
				reader->at += 1;
			}
		}
		else
		{
			break;
		}
	}

	serializer_token_t token = {};
	token.line = reader->line;
	token.text = reader->text + reader->at;

	if(reader->at >= reader->size)
	{
		token.type = enum_serializer_token_end;
		return token;
	}

	char c = reader->text[reader->at];
	if(c == '{')
	{
		token.type = enum_serializer_token_open;
		token.length = 1;
		reader->at += 1;
		return token;
	}
	if(c == '}')
	{
		token.type = enum_serializer_token_close;
		token.length = 1;
		reader->at += 1;
		return token;
	}

	if(c == '"')
	{
		reader->at += 1;
		token.text = reader->text + reader->at;
		while(reader->at < reader->size)
		{
			char s = reader->text[reader->at];
			if(s == '"')
			{
				token.type = enum_serializer_token_string;
				token.length = (u32)((reader->text + reader->at) - token.text);
				reader->at += 1;
				return token;
			}
			if(s == '\n')
			{
				break; // strings do not span lines
			}
			if((s == '\\') && (reader->at + 1 < reader->size))
			{
				reader->at += 1; // the escaped char, even if it is a quote
			}
			reader->at += 1;
		}

		token.type = enum_serializer_token_error;
		token.length = (u32)((reader->text + reader->at) - token.text);
		return token;
	}

	// A word runs until a space, a brace, a quote or a comment.
	while(reader->at < reader->size)
	{
		char w = reader->text[reader->at];
		if(SerializerIsSpace(w) || (w == '{') || (w == '}') || (w == '"') || (w == '#'))
		{
			break;
		}
		reader->at += 1;
	}

	token.type = enum_serializer_token_word;
	token.length = (u32)((reader->text + reader->at) - token.text);
	return token;
}

global_f serializer_token_t
SerializerPeekToken(serializer_reader_t *reader)
{
	u64 at = reader->at;
	u32 line = reader->line;
	serializer_token_t token = SerializerNextToken(reader);
	reader->at = at;
	reader->line = line;
	return token;
}

global_f b32
SerializerTokenEquals(serializer_token_t token, char *text)
{
	return TextEqualsLiteral(token.text, token.length, text);
}

internal_f void
SerializerErrorAppend(serializer_reader_t *reader, u32 *at, char *text, u32 length)
{
	for(u32 idx = 0;
		(idx < length) && (*at + 1 < SERIALIZER_ERROR_MAX);
		++idx)
	{
		reader->error[*at] = text[idx];
		*at += 1;
	}
	reader->error[*at] = 0;
}

global_f void
SerializerReaderFail(serializer_reader_t *reader, char *message, serializer_token_t token)
{
	// Only the first error is kept: the ones after it are usually just consequences.
	if(reader->b_error)
	{
		return;
	}
	reader->b_error = true;

	u32 at = 0;
	char line[TEXT_NUMBER_MAX_CHARS];
	u32 line_length = TextWriteU32(line, sizeof(line), token.line);

	SerializerErrorAppend(reader, &at, "line ", 5);
	SerializerErrorAppend(reader, &at, line, line_length);
	SerializerErrorAppend(reader, &at, ": ", 2);
	SerializerErrorAppend(reader, &at, message, cstr_size(message));

	if(token.type == enum_serializer_token_end)
	{
		SerializerErrorAppend(reader, &at, " (end of the text)", 18);
	}
	else
	{
		u32 shown = (token.length < 40) ? token.length : 40;
		SerializerErrorAppend(reader, &at, " '", 2);
		SerializerErrorAppend(reader, &at, token.text, shown);
		SerializerErrorAppend(reader, &at, "'", 1);
	}

	LOG(LogSerializer, Warning, "%s", reader->error);
}

global_f void
SerializerCopyError(char *error, char *message)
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
SerializerReadKey(serializer_reader_t *reader, serializer_token_t *key)
{
	if(reader->b_error)
	{
		return false;
	}

	serializer_token_t token = SerializerPeekToken(reader);
	if((token.type == enum_serializer_token_close) || (token.type == enum_serializer_token_end))
	{
		return false;
	}

	SerializerNextToken(reader);
	if(token.type != enum_serializer_token_word)
	{
		SerializerReaderFail(reader, "expected a name", token);
		return false;
	}

	*key = token;
	return true;
}

global_f b32
SerializerReadExpectedKey(serializer_reader_t *reader, char *expected)
{
	if(reader->b_error)
	{
		return false;
	}

	// One read: a word, and the one expected.
	serializer_token_t token = SerializerNextToken(reader);
	if((token.type != enum_serializer_token_word) || !SerializerTokenEquals(token, expected))
	{
		char message[64];
		text_format(message, sizeof(message), (char*)"expected '%s'", expected);
		SerializerReaderFail(reader, message, token);
		return false;
	}
	return true;
}

global_f b32
SerializerReadWord(serializer_reader_t *reader, serializer_token_t *word)
{
	if(reader->b_error)
	{
		return false;
	}

	serializer_token_t token = SerializerNextToken(reader);
	if(token.type != enum_serializer_token_word)
	{
		SerializerReaderFail(reader, "expected a word", token);
		return false;
	}

	*word = token;
	return true;
}

global_f b32
SerializerReadBlockBegin(serializer_reader_t *reader)
{
	if(reader->b_error)
	{
		return false;
	}

	serializer_token_t token = SerializerNextToken(reader);
	if(token.type != enum_serializer_token_open)
	{
		SerializerReaderFail(reader, "expected '{'", token);
		return false;
	}
	return true;
}

global_f b32
SerializerReadBlockEnd(serializer_reader_t *reader)
{
	if(reader->b_error)
	{
		return false;
	}

	serializer_token_t token = SerializerNextToken(reader);
	if(token.type != enum_serializer_token_close)
	{
		SerializerReaderFail(reader, "expected '}'", token);
		return false;
	}
	return true;
}

global_f void
SerializerSkipValue(serializer_reader_t *reader)
{
	serializer_token_t token = SerializerNextToken(reader);
	if((token.type == enum_serializer_token_word) || (token.type == enum_serializer_token_string))
	{
		return;
	}

	if(token.type != enum_serializer_token_open)
	{
		SerializerReaderFail(reader, "expected a value", token);
		return;
	}

	u32 depth = 1;
	while(depth > 0)
	{
		token = SerializerNextToken(reader);
		if(token.type == enum_serializer_token_open)
		{
			depth += 1;
		}
		else if(token.type == enum_serializer_token_close)
		{
			depth -= 1;
		}
		else if((token.type == enum_serializer_token_end) || (token.type == enum_serializer_token_error))
		{
			SerializerReaderFail(reader, "block without its '}'", token);
			return;
		}
	}
}

global_f b32
SerializerReaderAtEnd(serializer_reader_t *reader)
{
	return SerializerPeekToken(reader).type == enum_serializer_token_end;
}

internal_f b32
SerializerReadString(serializer_reader_t *reader, string_t **out)
{
	serializer_token_t token = SerializerNextToken(reader);
	if(token.type != enum_serializer_token_string)
	{
		SerializerReaderFail(reader, "expected a \"string\"", token);
		return false;
	}

	// Escapes decoded into a 0 terminated copy, which is what the string table takes.
	char text[SERIALIZER_STRING_MAX];
	u32 length = 0;
	for(u32 idx = 0;
		idx < token.length;
		++idx)
	{
		char c = token.text[idx];
		if(c == '\\')
		{
			idx += 1;
			char escaped = token.text[idx];
			if(escaped == 'n')
			{
				c = '\n';
			}
			else if((escaped == '"') || (escaped == '\\'))
			{
				c = escaped;
			}
			else
			{
				SerializerReaderFail(reader, "unknown escape in string", token);
				return false;
			}
		}

		if(length + 1 >= SERIALIZER_STRING_MAX)
		{
			SerializerReaderFail(reader, "string too long", token);
			return false;
		}
		text[length] = c;
		length += 1;
	}
	text[length] = 0;

	if(length == 0)
	{
		*out = 0;
		return true;
	}

	if(!reader->string_table)
	{
		SerializerReaderFail(reader, "string found but the reader has no string table", token);
		return false;
	}

	*out = StringTableRequestString(reader->string_table, (char*)text);
	return true;
}

internal_f b32
SerializerReadPrimitive(serializer_reader_t *reader, serializer_primitive_desc_t *primitive, void *data)
{
	serializer_token_t token = SerializerNextToken(reader);
	if(token.type != enum_serializer_token_word)
	{
		SerializerReaderFail(reader, "expected a number", token);
		return false;
	}

	if(primitive->kind == enum_serializer_kind_unsigned)
	{
		u32 value = 0;
		u32 max = (primitive->size == 4) ? 0xFFFFFFFF : ((1u << (primitive->size * 8)) - 1);
		if(!TextParseU32(token.text, token.length, &value) || (value > max))
		{
			SerializerReaderFail(reader, "not a valid unsigned number for this type", token);
			return false;
		}
		bytes_copy(data, &value, primitive->size);
		return true;
	}

	if(primitive->kind == enum_serializer_kind_signed)
	{
		s32 value = 0;
		s32 max = (primitive->size == 4) ? 2147483647 : ((1 << (primitive->size * 8 - 1)) - 1);
		s32 min = -max - 1;
		if(!TextParseS32(token.text, token.length, &value) || (value > max) || (value < min))
		{
			SerializerReaderFail(reader, "not a valid signed number for this type", token);
			return false;
		}

		if(primitive->size == 1)
		{
			s8 small_value = (s8)value;
			bytes_copy(data, &small_value, 1);
		}
		else if(primitive->size == 2)
		{
			s16 small_value = (s16)value;
			bytes_copy(data, &small_value, 2);
		}
		else
		{
			bytes_copy(data, &value, 4);
		}
		return true;
	}

	if(primitive->kind == enum_serializer_kind_float)
	{
		f32 value = 0.0f;
		if(!TextParseF32(token.text, token.length, &value))
		{
			SerializerReaderFail(reader, "not a valid number", token);
			return false;
		}
		bytes_copy(data, &value, sizeof(value));
		return true;
	}

	if(primitive->kind == enum_serializer_kind_bool)
	{
		bool value = false;
		if(SerializerTokenEquals(token, "true"))
		{
			value = true;
		}
		else if(!SerializerTokenEquals(token, "false"))
		{
			SerializerReaderFail(reader, "expected true or false", token);
			return false;
		}
		bytes_copy(data, &value, sizeof(value));
		return true;
	}

	SerializerReaderFail(reader, "primitive type not supported yet", token);
	return false;
}

/** A fixed array (cards[8]): all of it to zero, then each value of its block into the next element. More than fit is an error. */
internal_f b32
SerializerReadArray(serializer_reader_t *reader, member_definition *member, void *struct_data)
{
	type_definition *element_type = ReflectionFindType(member->meta_type);
	if(!element_type)
	{
		SerializerReaderFail(reader, "unknown type of the elements of an array", SerializerPeekToken(reader));
		return false;
	}

	// The whole array is what the file says: what it does not say is zero (not the defaults of its struct).
	u8 *elements = (u8*)struct_data + member->offset;
	bytes_set(elements, 0, element_type->size * member->array_count);

	// Each value in its element, up to the '}'.
	if(!SerializerReadBlockBegin(reader))
	{
		return false;
	}
	for(u32 idx = 0;
		SerializerPeekToken(reader).type != enum_serializer_token_close;
		++idx)
	{
		if(idx == member->array_count)
		{
			char message[96];
			text_format(message, sizeof(message), (char*)"%s: more elements than the array has room for (%u)", member->name,
			            member->array_count);
			SerializerReaderFail(reader, message, SerializerPeekToken(reader));
			return false;
		}
		if(!SerializerReadValue(reader, member->meta_type, elements + (u64)idx * element_type->size))
		{
			return false;
		}
	}
	return SerializerReadBlockEnd(reader);
}

global_f b32
SerializerReadValue(serializer_reader_t *reader, u32 meta_type, void *data)
{
	if(reader->b_error)
	{
		return false;
	}

	if(SerializerIsText(meta_type))
	{
		// A name is its text: a plain string in the file (name.h). A soft asset is its path, a name.
		return SerializerReadString(reader, &((name_t*)data)->string);
	}

	type_definition *type = ReflectionFindType(meta_type);
	if(!type)
	{
		SerializerReaderFail(reader, "unknown type", SerializerPeekToken(reader));
		return false;
	}

	serializer_primitive_desc_t *primitive = SerializerFindPrimitive(meta_type);
	if(primitive)
	{
		return SerializerReadPrimitive(reader, primitive, data);
	}

	if(type->flags & TypeFlag_IsEnum)
	{
		serializer_token_t token = SerializerNextToken(reader);
		for(u32 idx = 0;
			(token.type == enum_serializer_token_word) && (idx < type->member_count);
			++idx)
		{
			if(SerializerTokenEquals(token, type->members[idx].name))
			{
				u32 value = type->members[idx].offset; // enum fields keep their value in offset
				bytes_copy(data, &value, type->size);
				return true;
			}
		}
		SerializerReaderFail(reader, "unknown enum value", token);
		return false;
	}

	// Struct: members by name, in any order.
	if(!SerializerReadBlockBegin(reader))
	{
		return false;
	}

	serializer_token_t key;
	while(SerializerReadKey(reader, &key))
	{
		member_definition *member = 0;
		for(u32 idx = 0;
			idx < type->member_count;
			++idx)
		{
			if(SerializerTokenEquals(key, type->members[idx].name))
			{
				member = SerializerMember(type, idx);
				break;
			}
		}

		if(!member)
		{
			// The type does not have this member (any more): skip it so old files still load.
			LOG(LogSerializer, Warning, "Line %u: '%.*s' is not a member of %s, skipped", key.line, (int)key.length, key.text, type->name);
			reader->warning_count += 1;
			SerializerSkipValue(reader);
			continue;
		}

		// A fixed array: its elements, in the struct.
		if(member->flags & MemberFlag_IsArray)
		{
			if(!SerializerReadArray(reader, member, data))
			{
				return false;
			}
			continue;
		}

		if(member->flags & MemberFlag_IsPointer)
		{
			SerializerReaderFail(reader, "pointers cannot be serialized (a text is a name_t)", SerializerPeekToken(reader));
			return false;
		}
		if(!SerializerReadValue(reader, member->meta_type, (u8*)data + member->offset))
		{
			return false;
		}
	}

	return SerializerReadBlockEnd(reader);
}

global_f b32
SerializerReadNameValue(serializer_reader_t *reader, name_t *out)
{
	return SerializerReadValue(reader, MetaType_name_t, out);
}
