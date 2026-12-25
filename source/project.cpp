/* date = December 25th 2026 */

/* project.h. */

global_f b32
ProjectFolderIsValid(char *folder)
{
	u32 length = cstr_size(folder);
	if((length == 0) || (length + 1 > PROJECT_FOLDER_MAX))
	{
		return false;
	}
	for(u32 idx = 0;
		idx < length;
		++idx)
	{
		char c = folder[idx];
		b32 b_letter = ((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z'));
		b32 b_number = (c >= '0') && (c <= '9');
		if(!b_letter && !b_number && (c != '_') && (c != '-'))
		{
			return false;
		}
	}
	return true;
}

/** The text of a .project into file. False, with why in error, if it is not one. */
internal_f b32
ProjectReadText(buffer_t text, string_table_t *string_table, project_file_t *file, char *error)
{
	*file = {};
	serializer_reader_t reader = SerializerReaderBegin(text, string_table);
	u32 version = 0;
	if(SerializerReadExpectedKey(&reader, (char*)"version") && SerializerReadValue(&reader, MetaType_u32, &version) &&
	   (version != PROJECT_FILE_VERSION))
	{
		text_format(error, SERIALIZER_ERROR_MAX, "it is of version %u, and this engine reads %u", version, (u32)PROJECT_FILE_VERSION);
		return false;
	}
	if(!reader.b_error && SerializerReadExpectedKey(&reader, (char*)"project"))
	{
		SerializerReadValue(&reader, MetaType_project_file_t, file);
	}
	if(reader.b_error)
	{
		SerializerCopyError(error, reader.error);
		return false;
	}

	// Both are needed: what it is called, and what code it runs.
	if(NameIsNone(file->name) || NameIsNone(file->library))
	{
		text_format(error, SERIALIZER_ERROR_MAX, "it does not say its %s", NameIsNone(file->name) ? (char*)"name" : (char*)"library");
		return false;
	}
	return true;
}

/** The first .project in the folder, into project->path. False if there is none. */
internal_f b32
ProjectFindFile(project_t *project)
{
	SCRATCH_ARENA(&g_memory.transient);
	char dir[PLATFORM_MAX_PATH];
	platform_directory_list_t list = {};
	if(!PathsJoin(dir, sizeof(dir), ProjectsDir(), project->folder) || !PlatformListDirectory(temp_arena, dir, &list))
	{
		return false;
	}
	for(u32 idx = 0;
		idx < list.count;
		++idx)
	{
		if(!list.entries[idx].b_directory && AssetsHasExtension(list.entries[idx].name, (char*)PROJECT_FILE_EXTENSION))
		{
			return PathsJoin(project->path, sizeof(project->path), dir, list.entries[idx].name) != 0;
		}
	}
	return false;
}

global_f b32
ProjectRead(project_t *out, string_table_t *string_table, char *folder)
{
	*out = {};
	if(!ProjectFolderIsValid(folder))
	{
		text_format(out->error, sizeof(out->error), "a project is the name of its folder in projects/: letters, numbers, _ and -");
		return false;
	}
	bytes_copy(out->folder, folder, cstr_size(folder) + 1);
	if(!ProjectFindFile(out))
	{
		text_format(out->error, sizeof(out->error), "there is no " PROJECT_FILE_EXTENSION " in projects/%s", folder);
		return false;
	}

	// Of the disk, never of a pack: a cooked game has no project.
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t text = {};
	if(!PlatformReadFile(temp_arena, out->path, &text))
	{
		text_format(out->error, sizeof(out->error), "its file could not be read (error %u)", PlatformLastError());
		return false;
	}
	return ProjectReadText(text, string_table, &out->file, out->error);
}

global_f b32
ProjectSave(project_t *project)
{
	SCRATCH_ARENA(&g_memory.transient);
	serializer_writer_t writer = SerializerWriterBegin(temp_arena, Kilobyte(4));
	u32 version = PROJECT_FILE_VERSION;
	SerializerWriteValue(&writer, (char*)"version", MetaType_u32, &version);
	SerializerWriteValue(&writer, (char*)"project", MetaType_project_file_t, &project->file);
	if(writer.b_error || !SerializerDiskWrite(project->path, SerializerWriterResult(&writer)))
	{
		LOG(LogEngine, Error, "%s could not be written", project->path);
		return false;
	}
	return true;
}

global_f b32
ProjectUse(project_t *project)
{
	// Its .project again: its path starts in the working folder, which is another one now.
	return PathsSetProject(project->folder) && ProjectFindFile(project);
}

global_f char*
ProjectLibraryPath(project_t *project, char *out, u32 capacity)
{
	// --game: as it was given, from the working folder.
	if(CommandLineHas((char*)"game"))
	{
		return PathsJoin(out, capacity, (char*)"", CommandLineGet((char*)"game"));
	}
	char library[PLATFORM_MAX_PATH];
	char *name = project ? NameText(project->file.library) : (char*)COOKED_GAME_LIBRARY;
	if(cstr_size(name) + sizeof(PLATFORM_LIBRARY_EXTENSION) > sizeof(library))
	{
		LOG(LogEngine, Error, "The name of the project's library is too long: %s", name);
		return 0;
	}
	text_format(library, sizeof(library), "%s" PLATFORM_LIBRARY_EXTENSION, name);
	return PathsJoin(out, capacity, BinDir(), library);
}

/** Whether a folder goes after another one in the list. */
internal_f b32
ProjectFolderGoesAfter(char *folder, char *other)
{
	u32 at = 0;
	while(folder[at] && (folder[at] == other[at]))
	{
		++at;
	}
	return (u8)folder[at] > (u8)other[at];
}

global_f project_t*
ProjectsFind(arena_t *arena, string_table_t *string_table, u32 *out_count)
{
	*out_count = 0;
	if(arena->used + (PROJECTS_MAX + 1) * sizeof(project_t) > arena->size)
	{
		LOG(LogEngine, Error, "No memory for the list of projects");
		return 0;
	}
	project_t *projects = push_array(arena, PROJECTS_MAX, project_t);
	SCRATCH_ARENA(&g_memory.transient);
	platform_directory_list_t list = {};
	if(!PlatformListDirectory(temp_arena, ProjectsDir(), &list))
	{
		LOG(LogEngine, Error, "The folder of the projects could not be read (%s)", ProjectsDir());
		return projects;
	}
	u32 count = 0;
	for(u32 idx = 0;
		(idx < list.count) && (count < PROJECTS_MAX);
		++idx)
	{
		// A folder without a .project is not one.
		if(!list.entries[idx].b_directory || !ProjectFolderIsValid(list.entries[idx].name))
		{
			continue;
		}
		project_t project;
		ProjectRead(&project, string_table, list.entries[idx].name);
		if(!project.path[0])
		{
			continue;
		}

		// By folder: the order the OS gives is not one.
		u32 at = count++;
		while((at > 0) && ProjectFolderGoesAfter(projects[at - 1].folder, project.folder))
		{
			projects[at] = projects[at - 1];
			--at;
		}
		projects[at] = project;
	}
	*out_count = count;
	return projects;
}

/////////////////////
//// Open: a file of its saved/ that is kept open. The OS lets it go when the process ends, crashed or not.

internal_f b32
ProjectOpenFilePath(char *folder, char *out, u32 capacity)
{
	char relative[PLATFORM_MAX_PATH];
	text_format(relative, sizeof(relative), "%s/saved/" PROJECT_OPEN_FILE, folder);
	return PathsJoin(out, capacity, ProjectsDir(), relative) != 0;
}

global_f void
ProjectKeepOpen(project_t *project)
{
	char path[PLATFORM_MAX_PATH];
	platform_append_file_t file; // never closed: that is what it is for
	if(ProjectOpenFilePath(project->folder, path, sizeof(path)))
	{
		PlatformAppendFileOpen(path, &file);
	}
}

global_f b32
ProjectIsOpen(char *folder)
{
	char path[PLATFORM_MAX_PATH];
	if(!ProjectOpenFilePath(folder, path, sizeof(path)) || !PlatformFileExists(path))
	{
		return false; // it was never opened
	}
	platform_append_file_t file;
	if(!PlatformAppendFileOpen(path, &file))
	{
		return true;
	}
	PlatformAppendFileClose(&file);
	return false;
}

/////////////////////
//// A new one, and another name

global_f b32
ProjectFolderFromName(char *name, char *out)
{
	u32 length = 0;
	b32 b_gap = false;
	for(char *at = name;
		*at;
		++at)
	{
		char c = *at;
		c = ((c >= 'A') && (c <= 'Z')) ? (char)(c - 'A' + 'a') : c;
		if(!(((c >= 'a') && (c <= 'z')) || ((c >= '0') && (c <= '9'))))
		{
			b_gap = length > 0; // one '_' for all of them, none at the ends
			continue;
		}
		if(length + (b_gap ? 2 : 1) + 1 > PROJECT_FOLDER_MAX)
		{
			return false;
		}
		if(b_gap)
		{
			out[length++] = '_';
			b_gap = false;
		}
		out[length++] = c;
	}
	out[length] = 0;
	return length > 0;
}

#if WITH_EDITOR

/** A project's file in its folder: projects/<folder>/<file>.project. */
internal_f b32
ProjectFilePath(char *folder, char *file, char *out, u32 capacity)
{
	char relative[PLATFORM_MAX_PATH];
	text_format(relative, sizeof(relative), "%s/%s" PROJECT_FILE_EXTENSION, folder, file);
	return PathsJoin(out, capacity, ProjectsDir(), relative) != 0;
}

/** Whether there is a folder in projects/ called this, a project or not. */
internal_f b32
ProjectFolderExists(char *folder)
{
	SCRATCH_ARENA(&g_memory.transient);
	char path[PLATFORM_MAX_PATH];
	platform_directory_list_t list = {};
	return PathsJoin(path, sizeof(path), ProjectsDir(), folder) && PlatformListDirectory(temp_arena, path, &list);
}

/** The folder for this name, if it can be a project's. False: why, in error. current: the one it has now, that may stay ("" = none). */
internal_f b32
ProjectCheckName(char *name, char *current, char *folder, char *error)
{
	if(!ProjectFolderFromName(name, folder))
	{
		text_format(error, SERIALIZER_ERROR_MAX, name[0] ? (char*)"The name needs some letter or number, and it cannot be that long" : (char*)"It needs a name");
		return false;
	}
	if(!cstr_compare(folder, current) && ProjectFolderExists(folder))
	{
		text_format(error, SERIALIZER_ERROR_MAX, "There is already a projects/%s", folder);
		return false;
	}
	return true;
}

/** text with every new_project written as the project's folder, and every NEW_PROJECT as it in capitals. From the arena, 0 terminated; 0 (logged)
 * without room. */
internal_f buffer_t
ProjectNameText(arena_t *arena, buffer_t text, char *folder)
{
	buffer_t out = {};
	u32 folder_length = cstr_size(folder);
	u32 word_length = sizeof(PROJECT_TEMPLATE_WORD) - 1;
	u64 most = (text.size / word_length + 1) * folder_length + text.size + 1;
	if(arena->used + most + 1 > arena->size)
	{
		LOG(LogEngine, Error, "No memory to put the project's name in its files");
		return out;
	}
	out.data = (u8*)push_size(arena, (u32)most);
	u64 at = 0;
	while(at < text.size)
	{
		b32 b_fits = at + word_length <= text.size;
		b32 b_word = b_fits && bytes_compare((char*)text.data + at, (char*)PROJECT_TEMPLATE_WORD, word_length);
		b32 b_capitals = b_fits && bytes_compare((char*)text.data + at, (char*)PROJECT_TEMPLATE_WORD_CAPITALS, word_length);
		if(!b_word && !b_capitals)
		{
			out.data[out.size++] = text.data[at++];
			continue;
		}
		for(u32 idx = 0;
			idx < folder_length;
			++idx)
		{
			char c = folder[idx];
			out.data[out.size++] = (u8)((b_capitals && (c >= 'a') && (c <= 'z')) ? (c - 'a' + 'A') : c);
		}
		at += word_length;
	}
	out.data[out.size] = 0;
	return out;
}

/** A file of the template: its code with the project's name in it, the rest as it is. */
internal_f b32
ProjectCopyFile(char *from, char *to, char *folder)
{
	if(!AssetsHasExtension(from, (char*)".h") && !AssetsHasExtension(from, (char*)".cpp"))
	{
		return PlatformCopyFile(from, to);
	}
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t text = {};
	if(!PlatformReadFile(temp_arena, from, &text))
	{
		return false;
	}
	buffer_t named = ProjectNameText(temp_arena, text, folder);
	return named.data && PlatformWriteFile(to, named.data, named.size);
}

/** Everything in a folder of the template to another one, that is made if it is not there, with the project's name (its folder) where it goes. */
internal_f b32
ProjectCopyFolder(char *from, char *to, char *folder)
{
	SCRATCH_ARENA(&g_memory.transient);
	platform_directory_list_t list = {};
	if(!PlatformListDirectory(temp_arena, from, &list) || !PlatformCreateDirectory(to))
	{
		LOG(LogEngine, Error, "%s could not be copied to %s (error %u)", from, to, PlatformLastError());
		return false;
	}
	for(u32 idx = 0;
		idx < list.count;
		++idx)
	{
		char *name = list.entries[idx].name;
		char from_path[PLATFORM_MAX_PATH];
		char to_path[PLATFORM_MAX_PATH];
		buffer_t named = ProjectNameText(temp_arena, { (u8*)name, cstr_size(name) }, folder);
		if(!named.data)
		{
			return false;
		}
		if((name[0] == '.') || !PathsJoin(from_path, sizeof(from_path), from, name) || !PathsJoin(to_path, sizeof(to_path), to, (char*)named.data))
		{
			continue; // the OS's own (.DS_Store)
		}
		b32 b_copied = list.entries[idx].b_directory ? ProjectCopyFolder(from_path, to_path, folder) : ProjectCopyFile(from_path, to_path, folder);
		if(!b_copied)
		{
			LOG(LogEngine, Error, "%s could not be copied to %s", from_path, to_path);
			return false;
		}
	}
	return true;
}

/** Another project with this library: they would build over each other. */
internal_f b32
ProjectLibraryIsTaken(string_table_t *string_table, char *library)
{
	SCRATCH_ARENA(&g_memory.transient);
	u32 count = 0;
	project_t *projects = ProjectsFind(temp_arena, string_table, &count);
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		if(cstr_compare(NameText(projects[idx].file.library), library))
		{
			return true;
		}
	}
	return false;
}

global_f b32
ProjectCreate(project_t *out, string_table_t *string_table, char *name)
{
	*out = {};
	if(!ProjectCheckName(name, (char*)"", out->folder, out->error))
	{
		return false;
	}
	if((out->folder[0] >= '0') && (out->folder[0] <= '9'))
	{
		text_format(out->error, sizeof(out->error), "The name has to start with a letter: its code is called like it");
		return false;
	}
	if(ProjectLibraryIsTaken(string_table, out->folder))
	{
		text_format(out->error, sizeof(out->error), "Another project has its code in the library %s: another name", out->folder);
		return false;
	}

	// Made aside and moved whole at the end: half a project is never in the list. What a failed one left there is written over.
	char from[PLATFORM_MAX_PATH];
	char aside[PLATFORM_MAX_PATH];
	char folder[PLATFORM_MAX_PATH];
	b32 b_made = PathsJoin(from, sizeof(from), EditorContentDir(), (char*)"new_project") && PathsJoin(aside, sizeof(aside), ProjectsDir(), (char*)".new") &&
	             PathsJoin(folder, sizeof(folder), ProjectsDir(), out->folder) && ProjectCopyFolder(from, aside, out->folder) && PlatformRenameFile(aside, folder);

	// Its .project the last: until it is there, the folder is not a project.
	out->file.name = NameFromText(string_table, name);
	out->file.library = NameFromText(string_table, out->folder);
	if(b_made && !(ProjectFilePath(out->folder, out->folder, out->path, sizeof(out->path)) && ProjectSave(out)))
	{
		PlatformRenameFile(folder, aside); // the name stays free
		b_made = false;
	}
	if(!b_made)
	{
		text_format(out->error, sizeof(out->error), "It could not be made: the log says why");
		return false;
	}
	LOG(LogEngine, Log, "New project: %s, in projects/%s", name, out->folder);
	return true;
}

global_f b32
ProjectRename(project_t *project, string_table_t *string_table, char *name, char *error)
{
	char folder[PROJECT_FOLDER_MAX];
	if(!ProjectCheckName(name, project->folder, folder, error))
	{
		return false;
	}
	if(ProjectIsOpen(project->folder))
	{
		text_format(error, SERIALIZER_ERROR_MAX, "%s is open: close it first", NameText(project->file.name));
		return false;
	}

	// The folder, and then its file in it: what fails is put back.
	char from[PLATFORM_MAX_PATH];
	char to[PLATFORM_MAX_PATH];
	project_t renamed = *project;
	renamed.file.name = NameFromText(string_table, name);
	bytes_copy(renamed.folder, folder, cstr_size(folder) + 1);
	b32 b_paths = PathsJoin(from, sizeof(from), ProjectsDir(), project->folder) && PathsJoin(to, sizeof(to), ProjectsDir(), folder);
	b32 b_moves = !cstr_compare(project->folder, folder);
	if(!b_paths || (b_moves && !PlatformRenameFile(from, to)))
	{
		text_format(error, SERIALIZER_ERROR_MAX, "projects/%s could not be renamed (error %u): is something of it open?", project->folder, PlatformLastError());
		return false;
	}
	if(!ProjectFindFile(&renamed) || !ProjectSave(&renamed))
	{
		if(b_moves && !PlatformRenameFile(to, from))
		{
			LOG(LogEngine, Error, "projects/%s could not go back to projects/%s: do it by hand", folder, project->folder);
		}
		text_format(error, SERIALIZER_ERROR_MAX, "Its .project could not be written: it stays as it was");
		return false;
	}
	LOG(LogEngine, Log, "The project %s is now %s, in projects/%s", NameText(project->file.name), name, folder);
	*project = renamed;
	return true;
}

#endif // WITH_EDITOR
