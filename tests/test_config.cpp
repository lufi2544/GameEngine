/* config.h: the configuration read when the engine starts. Its table of fields against the reflection, the text (written and read
 * back the same, a field missing, one it does not have, out of range, another category), what the command line says on top, and
 * Live against Restart when the file changes. data/engine.config itself too. */

TEST_SUITE_BEGIN("config");

#define TESTS_CONFIG_FILE "engine_tests_config.tmp"

/* Emptied for every config: whole again (push_arena cuts its memory from the end, and reset_arena does not give that back). */
static arena_t*
TestsConfigArena()
{
	static arena_t arena;
	return TestsArenaReset(&arena, Megabyte(4));
}

/* The engine's config booted with this command line (the program's name first). */
static config_t*
TestsConfigBoot(const char *arguments)
{
	char text[512];
	text_format(text, sizeof(text), (char*)"engine.exe %s", arguments);
	char *words[16] = {};
	u32 count = 0;
	char *at = text;
	while(*at && (count < ArrayCount(words)))
	{
		words[count++] = at;
		while(*at && (*at != ' '))
		{
			++at;
		}
		if(*at == ' ')
		{
			*at++ = 0;
		}
	}
	REQUIRE(CommandLineInit((int)count, words));
	return ConfigBoot(TestsConfigArena(), CommandLineGet((char*)"config"));
}

static void
TestsConfigWrite(char *text)
{
	TestsWriteTextFile((char*)TESTS_CONFIG_FILE, (char*)text);
}

struct tests_config_t
{
	tests_config_t()
	{
		TestsInitEngineMemory(); // the real game's types: its config is one of them
	}

	~tests_config_t()
	{
		char *no_arguments[] = { (char*)"engine.exe" };
		CommandLineInit(1, no_arguments);
		PlatformDeleteFile((char*)TESTS_CONFIG_FILE);
	}

	/* A text as the reader takes it: without the 0 at its end. */
	buffer_t Buffer(string_t text)
	{
		buffer_t buffer = text.buffer;
		buffer.size = text.size;
		return buffer;
	}

	string_t Text(config_t *config, engine_config_t *data)
	{
		SCRATCH_ARENA(&g_memory.transient);
		serializer_writer_t writer = SerializerWriterBegin(temp_arena, CONFIG_FILE_MAX_SIZE);
		REQUIRE(ConfigWriteText(config, ConfigCategory_Engine, data, &writer));
		return TestsText(SerializerWriterResult(&writer));
	}
};

/* Every member of a reflected struct that is a value (not a struct), with its path: what the table has to have. */
static u32
TestsConfigCountValues(u32 meta_type)
{
	type_definition *type = ReflectionFindType(meta_type);
	if(!type || (type->member_count == 0) || (meta_type == MetaType_string_t))
	{
		return 1;
	}
	u32 count = 0;
	for(u32 idx = 0;
		idx < type->member_count;
		++idx)
	{
		count += TestsConfigCountValues(type->members[idx].meta_type);
	}
	return count;
}

TEST_CASE_FIXTURE(tests_config_t, "every field of engine_config_t has its row, found in the reflection; none is missing")
{
	config_t *config = TestsConfigBoot("--config none");
	config_category_t *engine = &config->categories[ConfigCategory_Engine];
	CHECK_EQ(engine->field_count, TestsConfigCountValues(MetaType_engine_config_t));
	for(u32 idx = 0;
		idx < engine->field_count;
		++idx)
	{
		config_field_t *field = &engine->fields[idx];
		CAPTURE(field->desc->path);
		CHECK(field->offset < sizeof(engine_config_t));
		CHECK(((field->meta_type == MetaType_u32) || (field->meta_type == MetaType_f32) || (field->meta_type == MetaType_bool) ||
		       (field->meta_type == MetaType_name_t)));
		for(u32 other = 0;
			other < idx;
			++other)
		{
			CHECK(engine->fields[other].offset != field->offset); // two rows for the same field
		}
	}
	CHECK_EQ(engine->fields[0].offset, (u32)OFFSET_OF(engine_config_t, frame.target_fps));

	config_category_t wrong = {};
	wrong.name = (char*)"Engine";
	wrong.meta_type = MetaType_engine_config_t;
	config_field_desc_t not_there[] = { { "frame.target_fpz", ConfigApply_Live, 0, 1 } };
	CHECK_FALSE(ConfigFindFields(&wrong, not_there, 1));
	config_field_desc_t a_struct[] = { { "frame", ConfigApply_Live, 0, 1 } };
	CHECK_FALSE(ConfigFindFields(&wrong, a_struct, 1));
}

TEST_CASE_FIXTURE(tests_config_t, "without a file: the defaults (60 frames a second); CONFIG gives the ones in use")
{
	static engine_config_t defaults;
	ConfigEngineDefaults(TestsConfigBoot("--config none"), &defaults);
	CHECK(BLUEPRINT_RUNS_MAX >= defaults.limits.max_actors); // one for each actor: no event is lost
	CHECK_EQ(defaults.limits.max_actors, (u32)TESTS_MAX_ACTORS); // the tests' constant is the default
	config_t *config = TestsConfigBoot("--config none");
	engine_config_t *engine = (engine_config_t*)ConfigGet(config, ConfigCategory_Engine);
	REQUIRE(engine == &config->engine);
	CHECK_EQ(engine->frame.target_fps, 60u);
	CHECK(engine->frame.b_vsync);
	CHECK_EQ(engine->limits.max_actors, (u32)TESTS_MAX_ACTORS); // what the tests' engine has
	CHECK_EQ(engine->memory.game, 64u);
	CHECK(TestsText(NameText(engine->game.start_level)) == "test_alley.level");
	CHECK(config->categories[ConfigCategory_Engine].path[0] == 0);
	CHECK(ConfigGet(config, ConfigCategory_Game) == nullptr); // the game declares none yet
	CHECK(ConfigGet(0, ConfigCategory_Engine) == nullptr);

	engine_shared_data_t shared_data = {};
	shared_data.subsystems.subsystems[Subsystem_Config] = config;
	CHECK(CONFIG(&shared_data, Engine) == engine);
}

TEST_CASE_FIXTURE(tests_config_t, "the text: written and read back the same; a field missing keeps its value, an unknown one is a warning")
{
	config_t *config = TestsConfigBoot("--config none");
	static engine_config_t written;
	written = config->engine;
	written.frame.target_fps = 144;
	written.render.bloom_strength = 0.5f;
	written.game.start_level = NameFromText(&config->string_table, (char*)"city.level");
	string_t text = Text(config, &written);
	CHECK(TestsContains(text.to_cstr(), "config Engine"));

	static engine_config_t read;
	ConfigEngineDefaults(config, &read);
	char error[SERIALIZER_ERROR_MAX];
	u32 warnings = 0;
	REQUIRE_MESSAGE(ConfigReadText(config, ConfigCategory_Engine, Buffer(text), &read, error, &warnings), error);
	CHECK_EQ(warnings, 0u);
	CHECK(SerializerMembersEqual(MetaType_engine_config_t, &read, &written));

	ConfigEngineDefaults(config, &read);
	string_t partial = TestsText("version 1 config Engine { frame { target_fps 30 } window { depth 3 } }");
	REQUIRE(ConfigReadText(config, ConfigCategory_Engine, Buffer(partial), &read, error, &warnings));
	CHECK_EQ(read.frame.target_fps, 30u);
	CHECK(read.frame.b_vsync); // not in the text: its default
	CHECK_EQ(read.limits.max_actors, 128u);
	CHECK_EQ(warnings, 1u);    // window has no depth

	CHECK_FALSE(ConfigReadText(config, ConfigCategory_Engine, Buffer(TestsText("version 1 config Game { }")), &read, error, &warnings));
	CHECK_FALSE(ConfigReadText(config, ConfigCategory_Engine, Buffer(TestsText("version 9 config Engine { }")), &read, error, &warnings));
	CHECK_FALSE(ConfigReadText(config, ConfigCategory_Engine, Buffer(TestsText("version 1")), &read, error, &warnings));
}

TEST_CASE_FIXTURE(tests_config_t, "out of its range: set to it; the command line wins over the file")
{
	TestsConfigWrite((char*)"version 1 config Engine { frame { target_fps 5 } render { bloom_strength 100 } "
	                   "window { width 1000 } }");
	config_t *config = TestsConfigBoot("--config " TESTS_CONFIG_FILE " --width 800 --level city.level");
	engine_config_t *engine = &config->engine;
	CHECK_EQ(engine->frame.target_fps, 15u);           // its least
	CHECK_EQ(engine->render.bloom_strength, 4.0f);     // its most
	CHECK_EQ(engine->window.width, 800u);              // the command line
	CHECK(TestsText(NameText(engine->game.start_level)) == "city.level");
	CHECK(TestsText(config->categories[ConfigCategory_Engine].path) == TESTS_CONFIG_FILE);
}

TEST_CASE_FIXTURE(tests_config_t, "the command line is only in use: Settings does not save it, nor says that it waits for the next start")
{
	TestsConfigWrite((char*)"version 1 config Engine { window { width 1000 } game { start_level \"mine.level\" } }");
	config_t *config = TestsConfigBoot("--config " TESTS_CONFIG_FILE " --width 800 --height 700 --level city.level");
	config_category_t *engine = &config->categories[ConfigCategory_Engine];
	CHECK_EQ(config->engine.window.width, 800u);
	CHECK_EQ(config->engine.window.height, 700u);
	CHECK_EQ(config->engine_file.window.width, 1000u);
	for(u32 idx = 0;
		idx < engine->field_count;
		++idx)
	{
		CAPTURE(engine->fields[idx].desc->path);
		CHECK_FALSE(ConfigFieldPending(config, ConfigCategory_Engine, idx));
	}

	// Another field is changed and saved: the ones of the command line are not in the file.
	config->engine_file.frame.target_fps = 90;
	REQUIRE(ConfigSave(config, ConfigCategory_Engine, &g_memory.transient));
	REQUIRE(ConfigLoad(config, ConfigCategory_Engine, &g_memory.transient));
	CHECK_EQ(config->engine.window.width, 800u); // still in use
	config_t *again = TestsConfigBoot("--config " TESTS_CONFIG_FILE);
	CHECK_EQ(again->engine.frame.target_fps, 90u);
	CHECK_EQ(again->engine.window.width, 1000u);
	CHECK_EQ(again->engine.window.height, 0u);
	CHECK(TestsText(NameText(again->engine.game.start_level)) == "mine.level");
}

TEST_CASE_FIXTURE(tests_config_t, "the file changes: a Live field is used at once, a Restart one waits for the next start; saved, it reads back")
{
	TestsConfigWrite((char*)"version 1 config Engine { frame { target_fps 60 } limits { max_actors 128 } }");
	config_t *config = TestsConfigBoot("--config " TESTS_CONFIG_FILE);
	config_category_t *engine = &config->categories[ConfigCategory_Engine];
	u32 fps_field = 0;
	u32 actors_field = 0;
	for(u32 idx = 0;
		idx < engine->field_count;
		++idx)
	{
		fps_field = cstr_compare(engine->fields[idx].desc->path, (char*)"frame.target_fps") ? idx : fps_field;
		actors_field = cstr_compare(engine->fields[idx].desc->path, (char*)"limits.max_actors") ? idx : actors_field;
	}
	CHECK_FALSE(ConfigFieldPending(config, ConfigCategory_Engine, actors_field));

	TestsConfigWrite((char*)"version 1 config Engine { frame { target_fps 120 } limits { max_actors 512 } }");
	REQUIRE(ConfigLoad(config, ConfigCategory_Engine, &g_memory.transient));
	CHECK_EQ(config->engine.frame.target_fps, 120u);       // Live
	CHECK_EQ(config->engine.limits.max_actors, 128u);      // Restart: still the one it started with
	CHECK_EQ(config->engine_file.limits.max_actors, 512u);
	CHECK(ConfigFieldPending(config, ConfigCategory_Engine, actors_field));
	CHECK_FALSE(ConfigFieldPending(config, ConfigCategory_Engine, fps_field));

	TestsConfigWrite((char*)"version 1 config Game { }"); // wrong: nothing changes
	CHECK_FALSE(ConfigLoad(config, ConfigCategory_Engine, &g_memory.transient));
	CHECK_EQ(config->engine_file.limits.max_actors, 512u);

	config->engine_file.editor.snap = 0.25f;
	REQUIRE(ConfigSave(config, ConfigCategory_Engine, &g_memory.transient));
	config_t *again = TestsConfigBoot("--config " TESTS_CONFIG_FILE);
	CHECK_EQ(again->engine.editor.snap, 0.25f);
	CHECK_EQ(again->engine.limits.max_actors, 512u); // a new start: Restart fields too
}

TEST_CASE_FIXTURE(tests_config_t, "the sandboxes: each memory field on its sandbox, and what the limits need at least")
{
	config_t *config = TestsConfigBoot("--config none");
	config_category_t *engine = &config->categories[ConfigCategory_Engine];
	// Every memory field but game_transient (a part of game) sizes a sandbox; every row is a field.
	for(u32 idx = 0;
		idx < engine->field_count;
		++idx)
	{
		char *path = engine->fields[idx].desc->path;
		if(!TestsContains(path, "memory.") || cstr_compare(path, (char*)"memory.game_transient"))
		{
			continue;
		}
		CAPTURE(path);
		b32 b_row = false;
		for(u32 row = 0;
			row < ArrayCount(k_config_sandboxes);
			++row)
		{
			b_row = b_row || cstr_compare(k_config_sandboxes[row].path, path);
		}
		CHECK(b_row);
	}
	for(u32 row = 0;
		row < ArrayCount(k_config_sandboxes);
		++row)
	{
		CHECK(ConfigFindField(config, ConfigCategory_Engine, k_config_sandboxes[row].path) != nullptr);
	}

	memory_sandbox_desc_t sandboxes[enum_memory_sandbox_num];
	ConfigSandboxes(config, sandboxes);
	CHECK_EQ(sandboxes[enum_memory_sandbox_game].size, (u32)Megabyte(64));
	CHECK_EQ(sandboxes[enum_memory_sandbox_input_manager].size, k_memory_sandboxes[enum_memory_sandbox_input_manager].size); // not configured

	config->engine.memory.game = 96;
	config->engine.memory.actor_manager = 1;  // too little for...
	config->engine.limits.max_actors = 1024; // ... this many
	ConfigSandboxes(config, sandboxes);
	CHECK_EQ(sandboxes[enum_memory_sandbox_game].size, (u32)Megabyte(96));
	CHECK(sandboxes[enum_memory_sandbox_actor_manager].size >= ActorManagerMemoryFor(1024)); // raised
	CHECK(sandboxes[enum_memory_sandbox_level].size >= LevelDescMemoryFor(1024));
}

TEST_CASE_FIXTURE(tests_config_t, "the limits: the actor manager and the widget manager take as many as the configuration says")
{
	config_t *config = TestsConfigBoot("--config none");
	config->engine.limits.max_actors = 4;
	config->engine.limits.max_widgets = 2;
	config->engine.limits.max_widget_assets = 1;
	engine_shared_data_t shared_data = {};
	shared_data.subsystems.subsystems[Subsystem_Config] = config;

	static u8 memory[Megabyte(2)];
	arena_t arena = {};
	arena.data = memory;
	arena.size = sizeof(memory);
	static actor_manager_t actor_manager;
	REQUIRE(ActorManagerInit(&actor_manager, &arena, &shared_data));
	CHECK_EQ(actor_manager.max_actors, 4u);
	transform_t transform = TransformIdentity();
	for(u32 idx = 0;
		idx < 4;
		++idx)
	{
		CHECK_FALSE(ActorHandleIsNone(ActorManagerCreateActor(&actor_manager, &transform)));
	}
	CHECK(ActorHandleIsNone(ActorManagerCreateActor(&actor_manager, &transform))); // the fifth: no room

	static widget_manager_t widget_manager;
	REQUIRE(WidgetManagerInit(&widget_manager, &arena, &shared_data));
	CHECK_EQ(widget_manager.max_widgets, 2u);
	CHECK_EQ(widget_manager.max_assets, 1u);

	arena_t small = {};
	small.data = memory;
	small.size = 1024; // not enough for its actors: said, not an assert
	CHECK_FALSE(ActorManagerInit(&actor_manager, &small, &shared_data));
	engine_shared_data_t without = {};
	CHECK_FALSE(ActorManagerInit(&actor_manager, &arena, &without));
}

TEST_CASE_FIXTURE(tests_config_t, "data/engine.config: read without warnings, written as the writer writes it, 60 frames a second")
{
	config_t *config = TestsConfigBoot("--config none");
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t file = {};
	REQUIRE(PlatformReadFile(temp_arena, (char*)"../data/" CONFIG_ENGINE_FILE, &file));
	static engine_config_t read;
	ConfigEngineDefaults(config, &read);
	char error[SERIALIZER_ERROR_MAX];
	u32 warnings = 0;
	REQUIRE_MESSAGE(ConfigReadText(config, ConfigCategory_Engine, file, &read, error, &warnings), error);
	CHECK_EQ(warnings, 0u);
	CHECK_EQ(read.frame.target_fps, 60u);
	CHECK(Text(config, &read) == TestsText(file));
}

/* The real game's configuration (game/game_config.h), as its GameConfig says it. */
static game_config_desc_t
TestsGameConfigDesc()
{
	game_config_desc_t desc = {};
	desc.type_name = (char*)"game_config_t";
	desc.size = sizeof(game_config_t);
	desc.defaults = (void*)&k_game_config_default;
	desc.fields = (config_field_desc_t*)k_game_config_fields;
	desc.field_count = ArrayCount(k_game_config_fields);
	return desc;
}

TEST_CASE_FIXTURE(tests_game_module_fixture_t, "the game's config: what its GameConfig says, its defaults without a file, through CONFIG")
{
	Build(TESTS_LIBRARY("game"));
	REQUIRE(GameModuleLoad(&game_module, (char*)TESTS_GAME_DLL));
	REQUIRE(GameModuleDeclareConfig(&game_module)); // the tests' config: no files
	game_config_t *game = CONFIG(&g_engine->shared_data, Game);
	REQUIRE(game != nullptr);
	CHECK_EQ(game->battle.hand_seed, k_game_config_default.battle.hand_seed);
	CHECK_EQ(game->battle.plays_per_turn, 3u);
	config_category_t *category = &SUBSYSTEM(&g_engine->shared_data, Config)->categories[ConfigCategory_Game];
	CHECK_EQ(category->field_count, (u32)ArrayCount(k_game_config_fields));
	CHECK(category->fields[0].desc->path != k_game_config_fields[0].path); // copied: the DLL may go

	LoadA(); // a game without GameConfig
	CHECK_FALSE(GameModuleDeclareConfig(&game_module));
	CHECK(CONFIG(&g_engine->shared_data, Game) == nullptr);
}

TEST_CASE_FIXTURE(tests_config_t, "the game's config file: next to the engine's, read on top of its defaults; a struct or a field it does not have: none")
{
	TestsConfigWrite((char*)"version 1 config Engine { }");
	char *game_text = (char*)"version 1 config Game { battle { plays_per_turn 5 } }";
	TestsWriteTextFile((char*)CONFIG_GAME_FILE, (char*)game_text);
	config_t *config = TestsConfigBoot("--config " TESTS_CONFIG_FILE);
	game_config_desc_t desc = TestsGameConfigDesc();
	REQUIRE(ConfigDeclareGame(config, &desc, &g_memory.transient));
	CHECK(TestsText(config->categories[ConfigCategory_Game].path) == CONFIG_GAME_FILE);
	game_config_t *game = (game_config_t*)ConfigGet(config, ConfigCategory_Game);
	REQUIRE(game != nullptr);
	CHECK_EQ(game->battle.plays_per_turn, 5u);
	CHECK_EQ(game->battle.hand_seed, k_game_config_default.battle.hand_seed); // not in the file: its default
	PlatformDeleteFile((char*)CONFIG_GAME_FILE);

	desc.type_name = (char*)"no_such_config_t";
	CHECK_FALSE(ConfigDeclareGame(config, &desc, &g_memory.transient));
	CHECK(ConfigGet(config, ConfigCategory_Game) == nullptr);
	desc = TestsGameConfigDesc();
	desc.size = 4; // not its size
	CHECK_FALSE(ConfigDeclareGame(config, &desc, &g_memory.transient));
	config_field_desc_t wrong[] = { { "battle.hand_seeds", ConfigApply_Live, 0, 1 } };
	desc = TestsGameConfigDesc();
	desc.fields = wrong;
	desc.field_count = 1;
	CHECK_FALSE(ConfigDeclareGame(config, &desc, &g_memory.transient));
	CHECK(ConfigDeclareGame(config, 0, &g_memory.transient) == false); // it declares none
}

TEST_CASE_FIXTURE(tests_config_t, "data/game.config: read without warnings, written as the writer writes it")
{
	config_t *config = TestsConfigBoot("--config none");
	game_config_desc_t desc = TestsGameConfigDesc();
	REQUIRE(ConfigDeclareGame(config, &desc, &g_memory.transient));
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t file = {};
	REQUIRE(PlatformReadFile(temp_arena, (char*)"../data/" CONFIG_GAME_FILE, &file));
	static game_config_t read;
	read = k_game_config_default;
	char error[SERIALIZER_ERROR_MAX];
	u32 warnings = 0;
	REQUIRE_MESSAGE(ConfigReadText(config, ConfigCategory_Game, file, &read, error, &warnings), error);
	CHECK_EQ(warnings, 0u);
	serializer_writer_t writer = SerializerWriterBegin(temp_arena, CONFIG_FILE_MAX_SIZE);
	REQUIRE(ConfigWriteText(config, ConfigCategory_Game, &read, &writer));
	CHECK(TestsText(SerializerWriterResult(&writer)) == TestsText(file));
}

TEST_CASE_FIXTURE(tests_config_t, "the files are watched: a file that changed is read again, its Live fields at once")
{
	TestsConfigWrite((char*)"version 1 config Engine { frame { target_fps 60 } }");
	config_t *config = TestsConfigBoot("--config " TESTS_CONFIG_FILE);
	CHECK_FALSE(ConfigUpdate(config, 1.0f, &g_memory.transient)); // not changed
	TestsConfigWrite((char*)"version 1 config Engine { frame { target_fps 30 } limits { max_actors 300 } }");
	config->categories[ConfigCategory_Engine].write_time = 0; // as if its date changed (some file systems count whole seconds)
	CHECK_FALSE(ConfigUpdate(config, 0.1f, &g_memory.transient)); // not looked at yet
	CHECK(ConfigUpdate(config, 0.5f, &g_memory.transient));
	CHECK_EQ(config->engine.frame.target_fps, 30u);
	CHECK_EQ(config->engine.limits.max_actors, (u32)TESTS_MAX_ACTORS);
	CHECK_FALSE(ConfigUpdate(config, 1.0f, &g_memory.transient)); // read: the same date now
}

TEST_SUITE_END();
