/* date = December 20th 2026 */

// Every field of engine_config_t (a test checks none is missing and none is not in it), with its range and when a change is used.
// Where each one is and its type: the reflection (ConfigFindFields).
static const config_field_desc_t k_engine_config_fields[] =
{
	//  path                        when                 min    max
	{ "frame.target_fps",           ConfigApply_Live,    15,    1000                     },
	{ "frame.b_vsync",              ConfigApply_Live,    0,     1                        },
	{ "window.width",               ConfigApply_Restart, 0,     16384                    },
	{ "window.height",              ConfigApply_Restart, 0,     16384                    },
	{ "render.msaa_samples",        ConfigApply_Restart, 1,     4                        },
	{ "render.shadow_map_size",     ConfigApply_Restart, 128,   4096                     },
	{ "render.bloom_levels",        ConfigApply_Restart, 1,     6                        },
	{ "render.bloom_strength",      ConfigApply_Live,    0,     4                        },
	{ "camera.view_height_default", ConfigApply_Live,    1,     1000                     },
	{ "camera.view_height_min",     ConfigApply_Live,    1,     1000                     },
	{ "camera.view_height_max",     ConfigApply_Live,    1,     1000                     },
	{ "camera.pan_speed",           ConfigApply_Live,    0,     10                       },
	{ "camera.zoom_speed",          ConfigApply_Live,    0,     10                       },
	{ "camera.wheel_zoom",          ConfigApply_Live,    0,     1                        },
	{ "camera.follow_speed",        ConfigApply_Live,    0,     100                      },
	{ "camera.follow_deadzone",     ConfigApply_Live,    0,     0.5f                     },
	{ "limits.max_actors",          ConfigApply_Restart, 1,     (1u << ACTOR_HANDLE_SLOT_BITS) },
	{ "limits.max_widgets",         ConfigApply_Restart, 1,     4096                     },
	{ "limits.max_widget_assets",   ConfigApply_Restart, 1,     1024                     },
	{ "limits.max_render_commands", ConfigApply_Restart, 64,    65536                    },
	{ "memory.renderer",            ConfigApply_Restart, 1,     512                      },
	{ "memory.geometry",            ConfigApply_Restart, 1,     512                      },
	{ "memory.string_table",        ConfigApply_Restart, 1,     64                       },
	{ "memory.actor_manager",       ConfigApply_Restart, 1,     512                      },
	{ "memory.asset_registry",      ConfigApply_Restart, 1,     64                       },
	{ "memory.editor",              ConfigApply_Restart, 1,     256                      },
	{ "memory.ui",                  ConfigApply_Restart, 1,     128                      },
	{ "memory.game",                ConfigApply_Restart, 2,     512                      },
	{ "memory.game_transient",      ConfigApply_Restart, 1,     256                      },
	{ "memory.trace",               ConfigApply_Restart, 1,     512                      },
	{ "memory.addon_shapes",        ConfigApply_Restart, 1,     256                      },
	{ "game.start_level",           ConfigApply_Restart, 0,     0                        },
	{ "game.game_mode",             ConfigApply_Live,    0,     0                        },
	{ "game.library",               ConfigApply_Restart, 0,     0                        },
	{ "game.dir",                   ConfigApply_Restart, 0,     0                        },
	{ "editor.snap",                ConfigApply_Live,    0.01f, 100                      },
	{ "editor.rotation_snap",       ConfigApply_Live,    1,     90                       },
	{ "editor.scale_snap",          ConfigApply_Live,    0.01f, 10                       },
	{ "editor.undo_max",            ConfigApply_Restart, 1,     4096                     },
};

global_f void
ConfigEngineDefaults(config_t *config, engine_config_t *out)
{
	*out = {};
	out->frame.target_fps = 60;
	out->frame.b_vsync = true;
	out->render.msaa_samples = 4;
	out->render.shadow_map_size = 512;
	out->render.bloom_levels = 6;
	out->render.bloom_strength = 0.35f;
	out->camera.view_height_default = 30.0f;
	out->camera.view_height_min = 6.0f;
	out->camera.view_height_max = 60.0f;
	out->camera.pan_speed = 0.6f;
	out->camera.zoom_speed = 1.5f;
	out->camera.wheel_zoom = 0.1f;
	out->camera.follow_speed = 6.0f;
	out->camera.follow_deadzone = 0.2f;
	out->limits.max_actors = 128;
	out->limits.max_widgets = 128;
	out->limits.max_widget_assets = 32;
	out->limits.max_render_commands = 2048;
	out->memory.renderer = 64;
	out->memory.geometry = 64;
	out->memory.string_table = 4;
	out->memory.actor_manager = 16;
	out->memory.asset_registry = 4;
	out->memory.editor = 32;
	out->memory.ui = 8;
	out->memory.game = 64;
	out->memory.game_transient = 16;
	out->memory.trace = 64;
	out->memory.addon_shapes = 16;
	out->game.start_level = NameFromText(&config->string_table, (char*)"test_alley.level");
	out->game.library = NameFromText(&config->string_table, (char*)"game");
	out->game.dir = NameFromText(&config->string_table, (char*)"../data/");
	out->editor.snap = 0.5f;
	out->editor.rotation_snap = 15.0f;
	out->editor.scale_snap = 0.1f;
	out->editor.undo_max = 64;
}

global_f void*
ConfigGet(config_t *config, u32 category)
{
	if(!config || (category >= ConfigCategory_Num))
	{
		return 0;
	}
	return config->categories[category].running;
}

global_f b32
ConfigReadText(config_t *config, u32 category, buffer_t text, void *data, char *error, u32 *out_warnings)
{
	config_category_t *it = &config->categories[category];
	*out_warnings = 0;
	error[0] = 0;
	serializer_reader_t reader = SerializerReaderBegin(text, &config->string_table);
	serializer_token_t key;
	u32 version = 0;
	b32 b_read = false;
	while(!reader.b_error && SerializerReadKey(&reader, &key))
	{
		if(SerializerTokenEquals(key, "version"))
		{
			SerializerReadValue(&reader, MetaType_u32, &version);
			continue;
		}
		if(!SerializerTokenEquals(key, "config"))
		{
			SerializerReaderFail(&reader, "expected: config <category>", key);
			break;
		}
		serializer_token_t name;
		if(!SerializerReadWord(&reader, &name))
		{
			break;
		}
		if(!SerializerTokenEquals(name, it->name))
		{
			SerializerReaderFail(&reader, "it is the config of another category", name);
			break;
		}
		if(version != CONFIG_FILE_VERSION)
		{
			SerializerReaderFail(&reader, "not a config of this version", key);
			break;
		}
		b_read = SerializerReadValue(&reader, it->meta_type, data);
	}
	if(reader.b_error)
	{
		SerializerCopyError(error, reader.error);
		return false;
	}
	if(!b_read)
	{
		SerializerCopyError(error, (char*)"it has no config block");
		return false;
	}
	*out_warnings = reader.warning_count;
	return true;
}

global_f b32
ConfigWriteText(config_t *config, u32 category, void *data, serializer_writer_t *writer)
{
	config_category_t *it = &config->categories[category];
	u32 version = CONFIG_FILE_VERSION;
	SerializerWriteValue(writer, "version", MetaType_u32, &version);
	SerializerWriteBlockBegin(writer, "config", it->name);
	SerializerWriteMembers(writer, it->meta_type, data);
	SerializerWriteBlockEnd(writer);
	return !writer->b_error;
}

global_f b32
ConfigFindFields(config_category_t *category, config_field_desc_t *table, u32 count)
{
	category->field_count = 0;
	if(count > CONFIG_FIELDS_MAX)
	{
		LOG(LogConfig, Error, "The %s config has %u fields, CONFIG_FIELDS_MAX is %u", category->name, count, CONFIG_FIELDS_MAX);
		return false;
	}
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		// Each piece of the path is a member of the struct of the one before: "frame" in engine_config_t, then "target_fps" in it.
		config_field_desc_t *desc = &table[idx];
		u32 meta_type = category->meta_type;
		u32 offset = 0;
		char *piece = desc->path;
		b32 b_found = true;
		while(b_found && *piece)
		{
			u32 length = 0;
			while(piece[length] && (piece[length] != '.'))
			{
				++length;
			}
			type_definition *type = ReflectionFindType(meta_type);
			b_found = false;
			for(u32 member = 0;
				type && (member < type->member_count);
				++member)
			{
				member_definition *it = (member_definition*)&type->members[member];
				if((cstr_size(it->name) == length) && bytes_compare(it->name, piece, length))
				{
					offset += it->offset;
					meta_type = it->meta_type;
					b_found = true;
					break;
				}
			}
			piece += length + ((piece[length] == '.') ? 1 : 0);
		}
		b32 b_value = (meta_type == MetaType_u32) || (meta_type == MetaType_f32) || (meta_type == MetaType_bool) ||
		              (meta_type == MetaType_name_t);
		if(!b_found || !b_value)
		{
			LOG(LogConfig, Error, "The %s config's field %s is not a number, a bool, a name nor a string of its struct", category->name, desc->path);
			category->field_count = 0;
			return false;
		}
		config_field_t *field = &category->fields[category->field_count++];
		field->desc = desc;
		field->offset = offset;
		field->meta_type = meta_type;
	}
	return true;
}

/* A number field of data as f32, and back (bools are 0 or 1). */
internal_f f32
ConfigFieldGet(config_field_t *field, u8 *data)
{
	void *at = data + field->offset;
	if(field->meta_type == MetaType_u32)
	{
		return (f32)*(u32*)at;
	}
	if(field->meta_type == MetaType_f32)
	{
		return *(f32*)at;
	}
	return *(bool*)at ? 1.0f : 0.0f;
}

internal_f void
ConfigFieldSet(config_field_t *field, u8 *data, f32 value)
{
	void *at = data + field->offset;
	if(field->meta_type == MetaType_u32)
	{
		*(u32*)at = (u32)(value + 0.5f);
	}
	else if(field->meta_type == MetaType_f32)
	{
		*(f32*)at = value;
	}
	else
	{
		*(bool*)at = (value != 0.0f);
	}
}

global_f void
ConfigClamp(config_t *config, u32 category, void *data)
{
	config_category_t *it = &config->categories[category];
	for(u32 idx = 0;
		idx < it->field_count;
		++idx)
	{
		config_field_t *field = &it->fields[idx];
		config_field_desc_t *desc = field->desc;
		if(field->meta_type == MetaType_name_t)
		{
			continue; // texts have no range
		}
		f32 value = ConfigFieldGet(field, (u8*)data);
		// Written so that nan is out of range too.
		if(!((value >= desc->min) && (value <= desc->max)))
		{
			f32 clamped = (value > desc->max) ? desc->max : desc->min;
			LOG(LogConfig, Warning, "%s %s is %.3f: out of %.3f .. %.3f, %.3f", it->name, desc->path, value, desc->min, desc->max, clamped);
			ConfigFieldSet(field, (u8*)data, clamped);
		}
	}
}

global_f void
ConfigApplyCommandLine(config_t *config, engine_config_t *data)
{
	u32 value = 0;
	if(CommandLineHas((char*)"width") && CommandLineGetU32((char*)"width", &value))
	{
		data->window.width = value;
	}
	if(CommandLineHas((char*)"height") && CommandLineGetU32((char*)"height", &value))
	{
		data->window.height = value;
	}
	if(CommandLineHas((char*)"level"))
	{
		data->game.start_level = NameFromText(&config->string_table, CommandLineGet((char*)"level"));
	}
	if(CommandLineHas((char*)"game"))
	{
		// Without its extension, as in the file: the same on every platform.
		char library[PLATFORM_MAX_PATH];
		text_format(library, sizeof(library), (char*)"%s", CommandLineGet((char*)"game"));
		u32 length = cstr_size(library);
		u32 extension = cstr_size((char*)PLATFORM_LIBRARY_EXTENSION);
		if((length > extension) && cstr_compare(library + length - extension, (char*)PLATFORM_LIBRARY_EXTENSION))
		{
			library[length - extension] = 0;
		}
		data->game.library = NameFromText(&config->string_table, library);
	}
}

global_f b32
ConfigDeclareGame(config_t *config, game_config_desc_t *desc, arena_t *scratch_arena)
{
	config_category_t *it = &config->categories[ConfigCategory_Game];
	it->running = 0; // none until it is right
	it->field_count = 0;
	if(!desc || !desc->type_name)
	{
		return false;
	}
	u32 meta_type = ReflectionFindTypeByName(desc->type_name);
	type_definition *type = (meta_type != MetaType_none) ? ReflectionFindType(meta_type) : 0;
	if(!type || (type->size != desc->size) || (desc->size > CONFIG_GAME_MAX_SIZE) || (desc->field_count > CONFIG_FIELDS_MAX))
	{
		LOG(LogConfig, Error, "The game's config %s is not one of its types, or not of %u bytes (at most %u), or has more than %u fields: "
		    "the game has no config", desc->type_name, desc->size, (u32)CONFIG_GAME_MAX_SIZE, (u32)CONFIG_FIELDS_MAX);
		return false;
	}
	// Copied: the DLL that said it may be unloaded.
	it->meta_type = meta_type;
	it->size = desc->size;
	it->file = config->game_file;
	it->defaults = config->game_defaults;
	bytes_copy(config->game_defaults, desc->defaults, desc->size);
	for(u32 idx = 0;
		idx < desc->field_count;
		++idx)
	{
		text_format(config->game_paths[idx], CONFIG_PATH_MAX, (char*)"%s", desc->fields[idx].path);
		config->game_fields[idx] = desc->fields[idx];
		config->game_fields[idx].path = config->game_paths[idx];
	}
	if(!ConfigFindFields(it, config->game_fields, desc->field_count))
	{
		return false; // it says why
	}

	// What its file says: the game is starting, so every field is used.
	bytes_copy(config->game_file, config->game_defaults, desc->size);
	// Next to the engine's: data/game.config, or the one next to the --config given.
	it->path[0] = 0;
	if(config->b_files)
	{
		char *engine_path = config->categories[ConfigCategory_Engine].path;
		u32 folder = cstr_size(engine_path);
		while((folder > 0) && (engine_path[folder - 1] != '/') && (engine_path[folder - 1] != '\\'))
		{
			--folder;
		}
		text_format(it->path, sizeof(it->path), (char*)"%.*s%s", (int)folder, engine_path, (char*)CONFIG_GAME_FILE);
	}
	it->running = config->game;
	ConfigLoad(config, ConfigCategory_Game, scratch_arena); // no file or a wrong one: the defaults
	bytes_copy(config->game, config->game_file, desc->size);
	return true;
}

global_f config_field_t*
ConfigFindField(config_t *config, u32 category, char *path)
{
	if(!config || (category >= ConfigCategory_Num))
	{
		return 0;
	}
	config_category_t *it = &config->categories[category];
	for(u32 idx = 0;
		idx < it->field_count;
		++idx)
	{
		if(cstr_compare(it->fields[idx].desc->path, path))
		{
			return &it->fields[idx];
		}
	}
	return 0;
}

global_f b32
ConfigStartLevelPath(config_t *config, char *out, u32 capacity)
{
	// What its file says now, also when it was changed in Settings: it is for the next start.
	return PathsJoin(out, capacity, LevelsDir(), NameText(config->engine_file.game.start_level)) != 0;
}

global_f u32
ConfigU32(config_t *config, u32 category, char *path, u32 fallback)
{
	config_field_t *field = ConfigFindField(config, category, path);
	if(!field || (field->meta_type != MetaType_u32) || !config->categories[category].running)
	{
		LOG(LogConfig, Error, "No u32 field %s in the config: %u", path, fallback);
		return fallback;
	}
	return *(u32*)((u8*)config->categories[category].running + field->offset);
}

/* Which sandbox each memory.* field of the Engine config sizes, MB (a test checks every one is here). */
struct config_sandbox_desc_t
{
	u32 sandbox; // enum_memory_sandbox
	char *path;
};

static const config_sandbox_desc_t k_config_sandboxes[] =
{
	{ enum_memory_sandbox_renderer,       "memory.renderer"       },
	{ enum_memory_sandbox_geometry,       "memory.geometry"       },
	{ enum_memory_sandbox_string_table,   "memory.string_table"   },
	{ enum_memory_sandbox_actor_manager,  "memory.actor_manager"  },
	{ enum_memory_sandbox_asset_registry, "memory.asset_registry" },
	{ enum_memory_sandbox_editor,         "memory.editor"         },
	{ enum_memory_sandbox_ui,             "memory.ui"             },
	{ enum_memory_sandbox_game,           "memory.game"           },
	{ enum_memory_sandbox_trace,          "memory.trace"          },
	{ enum_memory_sandbox_addon_shapes,   "memory.addon_shapes"   },
};

global_f void
ConfigSandboxes(config_t *config, memory_sandbox_desc_t *out)
{
	bytes_copy(out, (void*)k_memory_sandboxes, sizeof(memory_sandbox_desc_t) * enum_memory_sandbox_num);
	for(u32 idx = 0;
		idx < ArrayCount(k_config_sandboxes);
		++idx)
	{
		config_sandbox_desc_t *desc = (config_sandbox_desc_t*)&k_config_sandboxes[idx];
		out[desc->sandbox].size = Megabyte(ConfigU32(config, ConfigCategory_Engine, desc->path, out[desc->sandbox].size / Megabyte(1)));
	}
	// What the limits need at least: a sandbox smaller than that would leave its subsystem without memory.
	engine_config_t *engine = (engine_config_t*)ConfigGet(config, ConfigCategory_Engine);
	u64 needs[enum_memory_sandbox_num] = {};
	needs[enum_memory_sandbox_actor_manager] = ActorManagerMemoryFor(engine->limits.max_actors);
	needs[enum_memory_sandbox_widget_manager] = WidgetManagerMemoryFor(engine->limits.max_widgets, engine->limits.max_widget_assets);
	needs[enum_memory_sandbox_game] = Megabyte(engine->memory.game_transient) + Megabyte(1);
	// A level of every actor: the one of a change of level, and the editor's copy for Play (its history, less than 2 MB more, and its tabs).
	needs[enum_memory_sandbox_level] = LevelDescMemoryFor(engine->limits.max_actors) + Kilobyte(64);
	needs[enum_memory_sandbox_editor] = LevelDescMemoryFor(engine->limits.max_actors) + Megabyte(2) + EDITOR_TABS_MEMORY;
	for(u32 sandbox = 0;
		sandbox < enum_memory_sandbox_num;
		++sandbox)
	{
		if(needs[sandbox] > out[sandbox].size)
		{
			LOG(LogConfig, Warning, "Sandbox %u has %u KB and its limits need %u KB: raised", sandbox, out[sandbox].size / 1024,
			    (u32)(needs[sandbox] / 1024));
			out[sandbox].size = (u32)needs[sandbox];
		}
	}
}

global_f b32
ConfigFieldPending(config_t *config, u32 category, u32 field)
{
	config_category_t *it = &config->categories[category];
	if(!it->running || !it->file || (field >= it->field_count))
	{
		return false;
	}
	config_field_t *it_field = &it->fields[field];
	u8 *running = (u8*)it->running + it_field->offset;
	u8 *file = (u8*)it->file + it_field->offset;
	if(it_field->meta_type == MetaType_name_t)
	{
		return !NameEquals(*(name_t*)running, *(name_t*)file);
	}
	return ConfigFieldGet(it_field, (u8*)it->running) != ConfigFieldGet(it_field, (u8*)it->file);
}

global_f b32
ConfigLoad(config_t *config, u32 category, arena_t *scratch_arena)
{
	config_category_t *it = &config->categories[category];
	if((it->path[0] == 0) || !it->file)
	{
		return false;
	}
	PlatformFileWriteTime(it->path, &it->write_time); // also when it is wrong: read again only when it changes
	SCRATCH_ARENA(scratch_arena);
	buffer_t text = {};
	if(!SerializerDiskRead(temp_arena, it->path, &text))
	{
		LOG(LogConfig, Log, "No %s: the %s config is its defaults", it->path, it->name);
		return false;
	}
	// Into a copy, defaults first: a file that is wrong changes nothing.
	u8 *read = (u8*)push_size(temp_arena, it->size);
	bytes_copy(read, it->defaults, it->size);
	char error[SERIALIZER_ERROR_MAX];
	u32 warnings = 0;
	if(!ConfigReadText(config, category, text, read, error, &warnings))
	{
		LOG(LogConfig, Error, "%s could not be read, the %s config stays as it is: %s", it->path, it->name, error);
		return false;
	}
	if(warnings > 0)
	{
		LOG(LogConfig, Warning, "%s: %u fields this version does not have (see above), skipped", it->path, warnings);
	}
	if(category == ConfigCategory_Engine)
	{
		ConfigApplyCommandLine(config, (engine_config_t*)read);
	}
	ConfigClamp(config, category, read);
	bytes_copy(it->file, read, it->size);
	ConfigApplyLive(config, category);
	LOG(LogConfig, Log, "%s config read from %s", it->name, it->path);
	return true;
}

global_f void
ConfigApplyLive(config_t *config, u32 category)
{
	config_category_t *it = &config->categories[category];
	for(u32 idx = 0;
		it->running && it->file && (idx < it->field_count);
		++idx)
	{
		config_field_t *field = &it->fields[idx];
		if(field->desc->apply == ConfigApply_Live)
		{
			u32 size = (field->meta_type == MetaType_bool) ? (u32)sizeof(bool) :
			           ((field->meta_type == MetaType_name_t) ? (u32)sizeof(name_t) : 4u);
			bytes_copy((u8*)it->running + field->offset, (u8*)it->file + field->offset, size);
		}
	}
}

global_f b32
ConfigUpdate(config_t *config, f32 dt, arena_t *scratch_arena)
{
	config->watch_seconds += dt;
	if(config->watch_seconds < CONFIG_WATCH_SECONDS)
	{
		return false;
	}
	config->watch_seconds = 0.0f;
	b32 b_read = false;
	for(u32 category = 0;
		category < ConfigCategory_Num;
		++category)
	{
		config_category_t *it = &config->categories[category];
		u64 write_time = 0;
		if((it->path[0] == 0) || !it->file || !PlatformFileWriteTime(it->path, &write_time) || (write_time == it->write_time))
		{
			continue;
		}
		LOG(LogConfig, Log, "%s changed: read again", it->path);
		b_read = ConfigLoad(config, category, scratch_arena) || b_read;
	}
	return b_read;
}

global_f b32
ConfigSave(config_t *config, u32 category, arena_t *scratch_arena)
{
	config_category_t *it = &config->categories[category];
	if(it->path[0] == 0)
	{
		LOG(LogConfig, Error, "The %s config has no file (--config none): not saved", it->name);
		return false;
	}
	SCRATCH_ARENA(scratch_arena);
	serializer_writer_t writer = SerializerWriterBegin(temp_arena, CONFIG_FILE_MAX_SIZE);
	if(!ConfigWriteText(config, category, it->file, &writer) || !SerializerDiskWrite(it->path, SerializerWriterResult(&writer)))
	{
		LOG(LogConfig, Error, "Could NOT write %s", it->path);
		return false;
	}
	PlatformFileWriteTime(it->path, &it->write_time); // what is in it now is what is in the file copy
	LOG(LogConfig, Log, "Saved %s", it->path);
	return true;
}

global_f config_t*
ConfigBoot(arena_t *permanent, char *path)
{
	// Its own memory: it says how big the sandboxes are, so it cannot come from one.
	config_t *config = push_struct_zeroed(permanent, config_t);
	config->memory = push_arena(permanent, CONFIG_MEMORY);
	bytes_set(config->memory.data, 0, (u32)config->memory.size); // its string table expects it zero
	StringTableInit(&config->string_table, &config->memory, 0);

	config_category_t *engine = &config->categories[ConfigCategory_Engine];
	engine->name = (char*)"Engine";
	engine->meta_type = MetaType_engine_config_t;
	engine->size = sizeof(engine_config_t);
	engine->running = &config->engine;
	engine->file = &config->engine_file;
	engine->defaults = &config->engine_defaults;
	ConfigFindFields(engine, (config_field_desc_t*)k_engine_config_fields, ArrayCount(k_engine_config_fields)); // k_: cast at the border
	config->categories[ConfigCategory_Game].name = (char*)"Game"; // what the game declares, when its code is loaded

	ConfigEngineDefaults(config, &config->engine_defaults);
	config->engine = config->engine_defaults;
	config->b_files = path && !cstr_compare(path, (char*)"none");
	if(config->b_files)
	{
		text_format(engine->path, sizeof(engine->path), (char*)"%s", path);
	}
	config->engine_file = config->engine;
	if(!ConfigLoad(config, ConfigCategory_Engine, &g_memory.transient))
	{
		ConfigApplyCommandLine(config, &config->engine_file);
	}
	// At the start, every field is used: the file copy is the one in use.
	config->engine = config->engine_file;

	// The paths that the configuration says (paths.h): from here they can be asked for.
	PathsSetGameDir(NameText(config->engine.game.dir));
	return config;
}
