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

internal_f u32
SerializerCStringLength(char *text)
{
	u32 length = 0;
	while(text[length])
	{
		++length;
	}
	return length;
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
	SerializerAppend(writer, text, SerializerCStringLength(text));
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

/** A struct whose members are all primitives or enums is short enough for one line: position { x 0 y 1 z 0 } */
internal_f b32
SerializerIsInlineStruct(type_definition *type)
{
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = SerializerMember(type, idx);
		type_definition *member_type = ReflectionFindType(member->meta_type);
		if((member->flags & MemberFlag_IsPointer) || !member_type || (member_type->flags & TypeFlag_IsStruct))
		{
			return false;
		}
	}
	return true;
}

/** Writes only the value (no name, no line break). data points at the value, or at the pointer for pointers. */
internal_f void
SerializerWriteInlineValue(serializer_writer_t *writer, u32 meta_type, void *data, b32 b_pointer, char *name)
{
	if(b_pointer)
	{
		SerializerWriterFail(writer, "pointers cannot be serialized (a text is a name_t)", name);
		return;
	}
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
		SerializerWriteInlineValue(writer, member->meta_type, (u8*)data + member->offset, false, member->name);
		SerializerAppend(writer, (char*)" ", 1);
	}
	SerializerAppend(writer, (char*)"}", 1);
}

internal_f void
SerializerWriteMember(serializer_writer_t *writer, member_definition *member, void *struct_data);

/** One "name value" line, or a "name { ... }" block for structs with nested structs or strings. name 0: an element of a list, the
 * same without its name ("{ ... }" or the value alone on its line). */
internal_f void
SerializerWriteNamed(serializer_writer_t *writer, char *name, u32 meta_type, void *data, b32 b_pointer)
{
	SerializerAppendIndent(writer);
	if(name)
	{
		SerializerAppendText(writer, name);
	}

	// A name (name.h) is a struct, but in the file it is its text: one line.
	type_definition *type = ReflectionFindType(meta_type);
	b32 b_block = !b_pointer && type && (type->flags & TypeFlag_IsStruct) && !SerializerIsText(meta_type) &&
	              !SerializerIsInlineStruct(type);

	// A value on the line.
	if(!b_block)
	{
		if(name)
		{
			SerializerAppend(writer, (char*)" ", 1);
		}
		SerializerWriteInlineValue(writer, meta_type, data, b_pointer, name ? name : (char*)"an element");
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

/** A list (MY_PROPERTY(count=...)): its name, then a value per element, without names, in a block. Its count is not written (it is how
 * many there are), and neither is an empty list (read back, what is not there stays at zero). */
internal_f void
SerializerWriteCountedList(serializer_writer_t *writer, member_definition *member, void *struct_data)
{
	u32 count = *(u32*)((u8*)struct_data + member->count_offset);
	if(count == 0)
	{
		return;
	}
	type_definition *element_type = ReflectionFindType(member->meta_type);
	u8 *elements = *(u8**)((u8*)struct_data + member->offset);
	MAYORANA_ASSERT(elements); // a count without its elements: the struct was filled wrong
	if(!element_type)
	{
		SerializerWriterFail(writer, "unknown type of the elements of a list", member->name);
		return;
	}

	// Its block, each element one level in: without a name (the list's block names them all), and the value itself (not a pointer to it).
	SerializerWriteBlockBegin(writer, member->name, 0);
	char *element_name = 0;
	b32 b_element_is_pointer = false;
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		u8 *element = elements + (u64)idx * element_type->size;
		SerializerWriteNamed(writer, element_name, member->meta_type, element, b_element_is_pointer);
	}
	SerializerWriteBlockEnd(writer);
}

/** One member of a struct: a list, nothing for a list's count, or its "name value". */
internal_f void
SerializerWriteMember(serializer_writer_t *writer, member_definition *member, void *struct_data)
{
	if(member->flags & MemberFlag_IsCount)
	{
		return;
	}
	if(member->flags & MemberFlag_HasCount)
	{
		SerializerWriteCountedList(writer, member, struct_data);
		return;
	}
	b32 b_member_pointer = (member->flags & MemberFlag_IsPointer) != 0;
	SerializerWriteNamed(writer, member->name, member->meta_type, (u8*)struct_data + member->offset, b_member_pointer);
}

global_f void
SerializerWriteValue(serializer_writer_t *writer, char *name, u32 meta_type, void *data)
{
	b32 b_data_is_pointer = false; // data is the value itself
	SerializerWriteNamed(writer, name, meta_type, data, b_data_is_pointer);
}

global_f void
SerializerWriteNameValue(serializer_writer_t *writer, char *key, name_t value)
{
	b32 b_value_is_pointer = false; // &value is the name itself
	SerializerWriteNamed(writer, key, MetaType_name_t, &value, b_value_is_pointer);
}

global_f b32
SerializerTypeListsAreValid(type_definition *type, char **out_bad_member)
{
	*out_bad_member = 0;

	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		member_definition *member = SerializerMember(type, idx);
		if(!(member->flags & MemberFlag_HasCount))
		{
			continue;
		}

		// A list is a pointer...
		b32 b_valid = (member->flags & MemberFlag_IsPointer) != 0;

		// ... and its count, a u32 member of the same struct marked as a count.
		member_definition *count = 0;
		for(u32 other = 0;
			other < type->member_count;
			++other)
		{
			member_definition *candidate = SerializerMember(type, other);
			if(candidate->offset == member->count_offset)
			{
				count = candidate;
			}
		}
		b_valid = b_valid && count && (count->flags & MemberFlag_IsCount) && (count->meta_type == MetaType_u32) &&
		          !(count->flags & MemberFlag_IsPointer);

		// ... its own: two lists with one count would read and write each other's length.
		for(u32 other = 0;
			b_valid && (other < idx);
			++other)
		{
			member_definition *before = SerializerMember(type, other);
			b_valid = !((before->flags & MemberFlag_HasCount) && (before->count_offset == member->count_offset));
		}
		if(!b_valid)
		{
			*out_bad_member = member->name;
			return false;
		}
	}
	return true;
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
		member_definition *member = SerializerMember(type, idx);

		// No lists here: copying one would leave two structs sharing its memory (a component cannot have one: game_module_data.h).
		MAYORANA_ASSERT(!(member->flags & (MemberFlag_HasCount | MemberFlag_IsCount)));

		u32 size = sizeof(void*);
		if(!(member->flags & MemberFlag_IsPointer))
		{
			type_definition *member_type = ReflectionFindType(member->meta_type);
			if(!member_type)
			{
				continue;
			}
			size = member_type->size;
		}
		bytes_copy((u8*)dest + member->offset, (u8*)src + member->offset, size);
	}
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
		member_definition *member = SerializerMember(type, idx);

		// No lists here (nor in SerializerCopyMembers): their elements are not compared.
		MAYORANA_ASSERT(!(member->flags & (MemberFlag_HasCount | MemberFlag_IsCount)));

		u32 size = sizeof(void*);
		if(!(member->flags & MemberFlag_IsPointer))
		{
			type_definition *member_type = ReflectionFindType(member->meta_type);
			if(!member_type)
			{
				continue;
			}
			size = member_type->size;

			// A struct inside: member by member too, its padding does not count either.
			if(member_type->flags & TypeFlag_IsStruct)
			{
				if(!SerializerMembersEqual(member->meta_type, (u8*)a + member->offset, (u8*)b + member->offset))
				{
					return false;
				}
				continue;
			}
		}
		if(!bytes_compare((u8*)a + member->offset, (u8*)b + member->offset, size))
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
SerializerReaderBegin(buffer_t text, string_table_t *string_table, arena_t *arena)
{
	serializer_reader_t reader = {};
	reader.text = (char*)text.data;
	reader.size = text.size;
	reader.line = 1;
	reader.string_table = string_table;
	reader.arena = arena;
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
	u32 idx = 0;
	while((idx < token.length) && text[idx] && (token.text[idx] == text[idx]))
	{
		++idx;
	}
	return (idx == token.length) && (text[idx] == 0);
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
	SerializerErrorAppend(reader, &at, message, SerializerCStringLength(message));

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

internal_f b32
SerializerReadTyped(serializer_reader_t *reader, u32 meta_type, void *data, b32 b_pointer);

/** How many values the list block at the reader has, up to its '}'. On a copy of the reader (another cursor over the same text): the
 * reader itself does not move. Only tokens, nothing that fails or logs: a broken text only counts fewer, and the reading for real says the
 * error, with its line. */
internal_f u32
SerializerCountListElements(serializer_reader_t *reader)
{
	serializer_reader_t counter = *reader;
	if(SerializerNextToken(&counter).type != enum_serializer_token_open)
	{
		return 0;
	}

	// A value at the list's own level each time: a word, a string, or a block (with whatever it has inside).
	u32 count = 0;
	u32 depth = 0;
	for(;;)
	{
		u32 type = SerializerNextToken(&counter).type;
		if((type == enum_serializer_token_end) || (type == enum_serializer_token_error) || (type == enum_serializer_token_none))
		{
			return count;
		}
		if(type == enum_serializer_token_open)
		{
			count += (depth == 0) ? 1 : 0;
			++depth;
		}
		else if(type == enum_serializer_token_close)
		{
			if(depth == 0)
			{
				return count; // the list's '}'
			}
			--depth;
		}
		else if(depth == 0)
		{
			++count;
		}
	}
}

/** Room for count elements of the list's type from the reader's arena, at zero and aligned (16: whatever they hold). 0 for an empty list;
 * 0 and the reader's error if there is no arena or it does not fit (never push_size's assert). */
internal_f u8*
SerializerPushListElements(serializer_reader_t *reader, type_definition *element_type, u32 count)
{
	if(count == 0)
	{
		return 0;
	}
	if(!reader->arena)
	{
		SerializerReaderFail(reader, "a list, but the reader has nowhere to put it", SerializerPeekToken(reader));
		return 0;
	}

	// Its start aligned: arenas do not align, and a struct with pointers must not start at an odd address.
	u64 padding = (16 - (reader->arena->used & 15)) & 15;
	u64 size = (u64)count * element_type->size;
	if(reader->arena->used + padding + size > reader->arena->size)
	{
		char message[96];
		text_format(message, sizeof(message), (char*)"the list (%u elements of %u bytes) does not fit in the memory given", count,
		            element_type->size);
		SerializerReaderFail(reader, message, SerializerPeekToken(reader));
		return 0;
	}
	push_size(reader->arena, padding);
	return (u8*)push_size_zeroed(reader->arena, size);
}

/** A list (MY_PROPERTY(count=...)): how many, room for them, each read with its type; then its pointer and its count. */
internal_f b32
SerializerReadCountedList(serializer_reader_t *reader, member_definition *member, void *struct_data)
{
	type_definition *element_type = ReflectionFindType(member->meta_type);
	if(!element_type)
	{
		SerializerReaderFail(reader, "unknown type of the elements of a list", SerializerPeekToken(reader));
		return false;
	}

	// First how many, then their memory: an arena does not grow afterwards.
	u32 count = SerializerCountListElements(reader);
	u8 *elements = SerializerPushListElements(reader, element_type, count);
	if(reader->b_error)
	{
		return false;
	}

	// Then each one for real, in its place.
	if(!SerializerReadBlockBegin(reader))
	{
		return false;
	}
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		if(!SerializerReadTyped(reader, member->meta_type, elements + (u64)idx * element_type->size, false))
		{
			return false;
		}
	}
	if(!SerializerReadBlockEnd(reader))
	{
		return false;
	}

	*(u8**)((u8*)struct_data + member->offset) = elements;
	*(u32*)((u8*)struct_data + member->count_offset) = count;
	return true;
}

internal_f b32
SerializerReadTyped(serializer_reader_t *reader, u32 meta_type, void *data, b32 b_pointer)
{
	if(reader->b_error)
	{
		return false;
	}

	if(b_pointer)
	{
		SerializerReaderFail(reader, "pointers cannot be serialized (a text is a name_t)", SerializerPeekToken(reader));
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

		// A list's count is how many its list has: it is not read, the list sets it.
		if(member->flags & MemberFlag_IsCount)
		{
			LOG(LogSerializer, Warning, "Line %u: '%.*s' is how many a list has: it comes from the list, skipped", key.line,
			    (int)key.length, key.text);
			reader->warning_count += 1;
			SerializerSkipValue(reader);
			continue;
		}

		// A list: its elements, then its pointer and its count.
		if(member->flags & MemberFlag_HasCount)
		{
			if(!SerializerReadCountedList(reader, member, data))
			{
				return false;
			}
			continue;
		}

		b32 b_member_pointer = (member->flags & MemberFlag_IsPointer) != 0;
		if(!SerializerReadTyped(reader, member->meta_type, (u8*)data + member->offset, b_member_pointer))
		{
			return false;
		}
	}

	return SerializerReadBlockEnd(reader);
}

global_f b32
SerializerReadValue(serializer_reader_t *reader, u32 meta_type, void *data)
{
	return SerializerReadTyped(reader, meta_type, data, false);
}

global_f b32
SerializerReadNameValue(serializer_reader_t *reader, name_t *out)
{
	return SerializerReadTyped(reader, MetaType_name_t, out, false);
}
