/* date = October 1st 2025 10:41 am */

/* Reads a .obj file into a mesh. Of its lines, three matter (the rest, "vn", "s", "usemtl"..., are skipped):
 *   v x y z           a position
 *   vt u v            a texture coordinate
 *   f a/ua b/ub c/uc  a triangle: which position and which texture coordinate each corner has, counted from 1
 * The text is read twice: first to count (the arrays are pushed with their exact size), then to fill them. */

struct obj_reader_t
{
	char *text;
	u32 size;
	u32 at;
};

/** The next word of the line being read and its length; 0 at the end of the line. */
internal_f u32
ObjReadWord(obj_reader_t *reader, char **out_word)
{
	while((reader->at < reader->size) &&
	      ((reader->text[reader->at] == ' ') || (reader->text[reader->at] == '\t') || (reader->text[reader->at] == '\r')))
	{
		++reader->at;
	}
	u32 start = reader->at;
	while((reader->at < reader->size) && (reader->text[reader->at] != ' ') && (reader->text[reader->at] != '\t') &&
	      (reader->text[reader->at] != '\r') && (reader->text[reader->at] != '\n'))
	{
		++reader->at;
	}
	*out_word = reader->text + start;
	return reader->at - start;
}

/** To the beginning of the next line. */
internal_f void
ObjSkipLine(obj_reader_t *reader)
{
	while((reader->at < reader->size) && (reader->text[reader->at] != '\n'))
	{
		++reader->at;
	}
	++reader->at;
}

/** The next word of the line as a number; 0 if it is not one, or is missing. */
internal_f f32
ObjReadNumber(obj_reader_t *reader)
{
	char *word;
	u32 length = ObjReadWord(reader, &word);
	f32 result = 0.0f;
	TextParseF32(word, length, &result);
	return result;
}

/** A corner of a face, "position/uv/normal": the first two (the normals are not used). False if it does not name a position that
 * was read before. Without texture coordinates its uv is 0. */
internal_f b32
ObjReadCorner(mesh_importer_data_t *mesh, char *word, u32 length, s32 *out_vertex, texture_uv_t *out_uv)
{
	u32 slashes[2] = { length, length }; // where the position and the uv end
	u32 slash_count = 0;
	for(u32 idx = 0;
		(idx < length) && (slash_count < 2);
		++idx)
	{
		if(word[idx] == '/')
		{
			slashes[slash_count++] = idx;
		}
	}

	u32 vertex = 0;
	if(!TextParseU32(word, slashes[0], &vertex) || (vertex == 0) || (vertex > mesh->vertex_num))
	{
		return false;
	}
	*out_vertex = (s32)vertex - 1;

	*out_uv = {};
	u32 uv = 0;
	if((slash_count > 0) && TextParseU32(word + slashes[0] + 1, slashes[1] - slashes[0] - 1, &uv) && (uv > 0) &&
	   (uv <= mesh->uv_coords_num))
	{
		*out_uv = mesh->uv_coords[uv - 1];
	}
	return true;
}

/** The mesh of a .obj, in memory. With no vertices if the file cannot be read or has none. */
global_f mesh_importer_data_t
CreateMeshFromFile(arena_t *memory, char *file_name)
{
	mesh_importer_data_t result = {};
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t buffer = {};
	if(!file_name || !PlatformReadFile(temp_arena, file_name, &buffer))
	{
		return result;
	}
	TRACE_BANDWIDTH(ImportMesh, buffer.size);
	LOG(LogMesh, Log, "Importing %s", file_name);
	obj_reader_t reader = {};
	reader.text = (char*)buffer.data;
	reader.size = (u32)buffer.size;

	// How many lines of each kind.
	u32 vertex_lines = 0;
	u32 uv_lines = 0;
	u32 face_lines = 0;
	while(reader.at < reader.size)
	{
		char *word;
		u32 length = ObjReadWord(&reader, &word);
		vertex_lines += TextEqualsLiteral(word, length, "v") ? 1 : 0;
		uv_lines += TextEqualsLiteral(word, length, "vt") ? 1 : 0;
		face_lines += TextEqualsLiteral(word, length, "f") ? 1 : 0;
		ObjSkipLine(&reader);
	}
	result.verteces = push_array(memory, vertex_lines, vec3_t);
	result.uv_coords = push_array(memory, uv_lines, texture_uv_t);
	result.faces = push_array(memory, face_lines, face_t);

	// What they say. A face names positions and texture coordinates of the lines before it.
	u32 faces_left_out = 0;
	reader.at = 0;
	while(reader.at < reader.size)
	{
		char *word;
		u32 length = ObjReadWord(&reader, &word);
		if(TextEqualsLiteral(word, length, "v"))
		{
			vec3_t *vertex = &result.verteces[result.vertex_num++];
			vertex->x = ObjReadNumber(&reader);
			vertex->y = ObjReadNumber(&reader);
			vertex->z = ObjReadNumber(&reader);
		}
		else if(TextEqualsLiteral(word, length, "vt"))
		{
			texture_uv_t *uv = &result.uv_coords[result.uv_coords_num++];
			uv->u = ObjReadNumber(&reader);
			uv->v = 1.0f - ObjReadNumber(&reader); // a .obj counts them from the bottom, the GPU from the top
		}
		else if(TextEqualsLiteral(word, length, "f"))
		{
			s32 corners[3] = {};
			texture_uv_t uvs[3] = {};
			u32 corner_count = 0;
			b32 b_ok = true;
			for(length = ObjReadWord(&reader, &word);
				length > 0;
				length = ObjReadWord(&reader, &word))
			{
				if(corner_count < 3)
				{
					b_ok = ObjReadCorner(&result, word, length, &corners[corner_count], &uvs[corner_count]) && b_ok;
				}
				++corner_count;
			}
			if(b_ok && (corner_count == 3))
			{
				result.faces[result.face_num++] = { corners[0], corners[1], corners[2], uvs[0], uvs[1], uvs[2] };
			}
			else
			{
				++faces_left_out;
			}
		}
		ObjSkipLine(&reader);
	}
	if(faces_left_out > 0)
	{
		LOG(LogMesh, Warning, "%s: %u faces left out (not triangles, or with a vertex the file does not have)", file_name, faces_left_out);
	}
	LOG(LogMesh, Verbose, "%s: %u vertices, %u faces, %u uvs", file_name, result.vertex_num, result.face_num, result.uv_coords_num);
	return result;
}

/** Once per frame, engine thread, before anything is imported: when the render thread has copied every mesh to the GPU,
 * the geometry arena starts again from 0. */
internal_f void
MeshImporterTryFreeGeometryMemory(engine_shared_data_t *engine_data)
{
	arena_t *geometry_memory = EngineRequestMemory(enum_memory_sandbox_geometry);
	s32 pending = PlatformAtomicLoad(&engine_data->mesh_import_data.pending_importing_meshes);
	if((pending == 0) && (geometry_memory->used > 0))
	{
		reset_arena(geometry_memory);
	}
}
