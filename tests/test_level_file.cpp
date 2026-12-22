/* level_file.h: .level text <-> level data (step 1 of loading). Data only: nothing here creates actors or touches the
 * renderer; that is LevelInstantiate, tested by rendering from data. */

TEST_SUITE_BEGIN("level_file");

#define TESTS_ALLEY_LEVEL "../tests/data/test_alley.level"

static string_table_t*
TestsLevelStrings()
{
	TestsInitEngineMemory();
	return SUBSYSTEM(&g_tests_engine->shared_data, StringTable); // the tests engine's: what the subsystems use too
}

static arena_t*
TestsLevelArena()
{
	static arena_t arena;
	static bool b_initialized = false;
	if(!b_initialized)
	{
		arena = push_arena(&g_memory.permanent, Megabyte(16)); // fits two 720p screenshots
		b_initialized = true;
	}
	reset_arena(&arena);
	return &arena;
}


static b32
TestsReadLevel(char *text, level_desc_t *level, serializer_reader_t *out_reader = 0)
{
	buffer_t buffer;
	buffer.data = (u8*)text;
	buffer.size = cstr_size(text);
	serializer_reader_t reader = SerializerReaderBegin(buffer, TestsLevelStrings(), 0);
	b32 b_ok = LevelFileRead(&reader, level);
	if(out_reader)
	{
		*out_reader = reader;
	}
	return b_ok;
}

static string_t
TestsWriteLevel(level_desc_t *level)
{
	serializer_writer_t writer = SerializerWriterBegin(TestsLevelArena(), Kilobyte(256));
	LevelFileWrite(&writer, level);
	REQUIRE_FALSE(writer.b_error);
	buffer_t text = SerializerWriterResult(&writer);
	return TestsText(text);
}

static string_t
TestsReadTextFile(const char *path)
{
	buffer_t file = {};
	REQUIRE(PlatformReadFile(TestsLevelArena(), (char*)path, &file));
	return TestsText(file);
}

static mesh_component_t*
TestsMesh(level_actor_desc_t *actor, u32 idx)
{
	REQUIRE(idx < actor->component_count);
	REQUIRE(actor->components[idx].type == ComponentType_Mesh);
	return (mesh_component_t*)actor->components[idx].data;
}

TEST_CASE("the component table matches enum_game_components")
{
	for(u32 type = 0;
		type < ComponentType_Num;
		++type)
	{
		CAPTURE(type);
		component_type_desc_t *desc = ComponentFindType((u8)type);
		REQUIRE(desc);
		CHECK(desc->type == type);
		if(type != ComponentType_None)
		{
			CHECK(desc->meta_type < MetaType_num);
			CHECK(desc->size == all_type_definitions[desc->meta_type]->size);
			CHECK(desc->init != nullptr);
			CHECK(desc->on_attached != nullptr);
		}
	}

	CHECK(ComponentFindType(ComponentType_Num) == nullptr);
	CHECK(ComponentFindTypeByName((char*)"Mesh", 4) == ComponentFindType(ComponentType_Mesh));
	CHECK(ComponentFindTypeByName((char*)"Mes", 3) == nullptr);
	CHECK(ComponentFindTypeByName((char*)"None", 4) == nullptr);
}

TEST_CASE("every asset property names a name_t member of its component, with a real asset type")
{
	REQUIRE(ComponentAssetPropertyCount() > 0);
	for(u32 idx = 0;
		idx < ComponentAssetPropertyCount();
		++idx)
	{
		component_asset_property_desc_t *desc = ComponentAssetProperty(idx);
		CAPTURE(TestsText(desc->member_name));
		component_type_desc_t *component = ComponentFindType(desc->component_type);
		REQUIRE(component != nullptr);
		CHECK(desc->asset_type > (u32)AssetType_None);
		CHECK(desc->asset_type < (u32)AssetType_Num);

		type_definition *type = (type_definition*)all_type_definitions[component->meta_type];
		REQUIRE(type != nullptr);
		b32 b_found = false;
		for(u32 member_idx = 0;
			member_idx < type->member_count;
			++member_idx)
		{
			member_definition *member = (member_definition*)&type->members[member_idx];
			if(TestsText(member->name) == desc->member_name)
			{
				b_found = (member->meta_type == MetaType_name_t);
			}
		}
		CHECK(b_found);
		CHECK_EQ(ComponentAssetPropertyType(desc->component_type, desc->member_name), desc->asset_type);
	}
	CHECK_EQ(ComponentAssetPropertyType(ComponentType_Sprite, (char*)"height"), (u32)AssetType_None);
}

TEST_CASE("the test alley loads with its camera, actors, transforms and meshes")
{
	level_desc_t *level = TestsLevel(0);
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(LevelFileLoad(TestsLevelArena(), (char*)TESTS_ALLEY_LEVEL, TestsLevelStrings(), level, error));

	// Camera: the values from the file, the rest from the isometric defaults, position already derived.
	camera_t expected_camera;
	CameraIsometricInit(&expected_camera, { 0.0f, 0.0f, 0.0f });
	expected_camera.view_height = 14.0f;
	CameraUpdate(&expected_camera);
	CHECK(level->camera.view_height == 14.0f);
	CHECK(level->camera.yaw == expected_camera.yaw);
	CHECK(bytes_compare(&level->camera.position, &expected_camera.position, sizeof(vec3_t)));

	REQUIRE(level->actor_count == 8);

	// The floor slab.
	level_actor_desc_t *floor = &level->actors[0];
	CHECK_VEC3(floor->transform.position, 0.0f, -0.1f, 0.0f);
	CHECK_VEC3(floor->transform.rotation, 0.0f, 0.0f, 0.0f);
	CHECK_VEC3(floor->transform.scale, 4.0f, 0.1f, 4.0f);
	REQUIRE(floor->component_count == 1);
	mesh_component_t *floor_mesh = TestsMesh(floor, 0);
	REQUIRE(!NameIsNone(floor_mesh->file_name));
	CHECK(cstr_compare(NameText(floor_mesh->file_name), "../data/meshes/cube_simple_uv.asset"));
	CHECK(cstr_compare(NameText(floor_mesh->texture_name), "../data/textures/floor_tiles.asset"));
	CHECK(floor_mesh->scene_proxy == nullptr); // runtime data: defaults, not from the file
	CHECK(floor_mesh->vertex_num == 0);

	// The stacked crate, last in the file.
	level_actor_desc_t *stacked = &level->actors[7];
	CHECK_VEC3(stacked->transform.position, -0.5f, 1.35f, 2.5f);
	CHECK(cstr_compare((char*)NameText(TestsMesh(stacked, 0)->texture_name), "../data/textures/crate.asset"));

	// Every crate uses the same string table entries: the strings are not duplicated.
	CHECK(NameEquals(TestsMesh(&level->actors[3], 0)->texture_name, TestsMesh(&level->actors[4], 0)->texture_name));
}

TEST_CASE("the test alley file is exactly what the writer produces")
{
	// Keeps the file in the canonical format: a later save (editor) changes only what was edited.
	level_desc_t *level = TestsLevel(0);
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(LevelFileLoad(TestsLevelArena(), (char*)TESTS_ALLEY_LEVEL, TestsLevelStrings(), level, error));

	string_t file = TestsReadTextFile(TESTS_ALLEY_LEVEL);
	string_t without_comment_lines = TestsText("");
	string_t line;
	u32 at = 0;
	while(TestsNextLine(&file, &at, &line))
	{
		if((line.size == 0) || (line.buffer.data[0] != '#'))
		{
			without_comment_lines = TestsFormat("%s%s\n", without_comment_lines.to_cstr(), line.to_cstr());
		}
	}

	CHECK(TestsWriteLevel(level) == without_comment_lines);
}

TEST_CASE("write, read: the same level")
{
	level_desc_t *original = TestsLevel(0);
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(LevelFileLoad(TestsLevelArena(), (char*)TESTS_ALLEY_LEVEL, TestsLevelStrings(), original, error));
	original->actors[2].transform.rotation = { 0.1f, -1.0f / 3.0f, 3.14159265f };
	original->camera.target = { 1.25f, 0.0f, -7.5f };
	CameraUpdate(&original->camera);

	level_desc_t *read = TestsLevel(1);
	REQUIRE(TestsReadLevel(TestsWriteLevel(original).to_cstr(), read));

	CHECK(bytes_compare(&read->camera, &original->camera, sizeof(camera_t)));
	REQUIRE(read->actor_count == original->actor_count);
	for(u32 idx = 0;
		idx < read->actor_count;
		++idx)
	{
		CAPTURE(idx);
		CHECK(bytes_compare(&read->actors[idx].transform, &original->actors[idx].transform, sizeof(transform_t)));
		REQUIRE(read->actors[idx].component_count == original->actors[idx].component_count);
		CHECK(NameEquals(TestsMesh(&read->actors[idx], 0)->file_name, TestsMesh(&original->actors[idx], 0)->file_name));
		CHECK(NameEquals(TestsMesh(&read->actors[idx], 0)->texture_name, TestsMesh(&original->actors[idx], 0)->texture_name));
	}
}

TEST_CASE("save to disk and load back")
{
	level_desc_t *original = TestsLevel(0);
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(LevelFileLoad(TestsLevelArena(), (char*)TESTS_ALLEY_LEVEL, TestsLevelStrings(), original, error));
	REQUIRE(LevelFileSave(TestsLevelArena(), (char*)"engine_tests_level.tmp", original));

	level_desc_t *read = TestsLevel(1);
	b32 b_loaded = LevelFileLoad(TestsLevelArena(), (char*)"engine_tests_level.tmp", TestsLevelStrings(), read, error);
	PlatformDeleteFile((char*)"engine_tests_level.tmp");
	REQUIRE(b_loaded);
	CHECK(read->actor_count == original->actor_count);
	CHECK(bytes_compare(&read->actors[5].transform, &original->actors[5].transform, sizeof(transform_t)));
}

TEST_CASE("defaults: no camera, actor without transform, component with missing members")
{
	level_desc_t *level = TestsLevel(0);
	REQUIRE(TestsReadLevel("actor { component Mesh { file_name \"a.obj\" } }", level));

	camera_t default_camera;
	CameraIsometricInit(&default_camera, { 0.0f, 0.0f, 0.0f });
	CHECK(bytes_compare(&level->camera, &default_camera, sizeof(camera_t)));

	REQUIRE(level->actor_count == 1);
	transform_t identity = TransformIdentity();
	CHECK(bytes_compare(&level->actors[0].transform, &identity, sizeof(transform_t)));
	CHECK(NameIsNone(TestsMesh(&level->actors[0], 0)->texture_name));
}

static sprite_component_t*
TestsSprite(level_actor_desc_t *actor, u32 idx)
{
	REQUIRE(idx < actor->component_count);
	REQUIRE(actor->components[idx].type == ComponentType_Sprite);
	return (sprite_component_t*)actor->components[idx].data;
}

TEST_CASE("sprite components: read, defaults, and together with a mesh")
{
	level_desc_t *level = TestsLevel(0);
	REQUIRE(TestsReadLevel(
		"actor { transform { position { x 0.5 y 0 z -1.5 } } component Sprite { texture_name \"../data/textures/sprite_test.asset\" height 2.5 } }\n"
		"actor { component Sprite { texture_name \"../data/textures/sprite_test.asset\" } }\n"
		"actor { component Mesh { file_name \"a.obj\" } component Sprite { } }\n", level));
	REQUIRE(level->actor_count == 3);

	sprite_component_t *first = TestsSprite(&level->actors[0], 0);
	CHECK(cstr_compare(NameText(first->texture_name), "../data/textures/sprite_test.asset"));
	CHECK(first->height == 2.5f);
	CHECK(first->proxy == nullptr); // runtime data, never from the file

	// No height: the default one. Same texture text: the same string table entry.
	sprite_component_t *second = TestsSprite(&level->actors[1], 0);
	CHECK(second->height == SPRITE_DEFAULT_HEIGHT);
	CHECK(NameEquals(second->texture_name, first->texture_name));

	// A mesh and a sprite on the same actor.
	REQUIRE(level->actors[2].component_count == 2);
	CHECK(level->actors[2].components[0].type == ComponentType_Mesh);
	CHECK(NameIsNone(TestsSprite(&level->actors[2], 1)->texture_name));
}

TEST_CASE("sprite components: write, read, the same")
{
	level_desc_t *original = TestsLevel(0);
	REQUIRE(TestsReadLevel("actor { component Sprite { texture_name \"../data/textures/sprite_test.asset\" height 1.25 } }", original));

	string_t text = TestsWriteLevel(original);
	CHECK(TestsContains(text.to_cstr(), "\tcomponent Sprite\n\t{\n\t\ttexture_name \"../data/textures/sprite_test.asset\"\n\t\theight 1.25\n\t}\n"));

	level_desc_t *read = TestsLevel(1);
	REQUIRE(TestsReadLevel(text.to_cstr(), read));
	REQUIRE(read->actor_count == 1);
	CHECK(NameEquals(TestsSprite(&read->actors[0], 0)->texture_name, TestsSprite(&original->actors[0], 0)->texture_name));
	CHECK(TestsSprite(&read->actors[0], 0)->height == 1.25f);
}

TEST_CASE("actor names: optional, written first only when there is one, read back the same")
{
	level_desc_t *original = TestsLevel(0);
	REQUIRE(TestsReadLevel("actor { name \"crate \\\"01\\\"\" transform { position { x 1 y 0 z 0 } } }\nactor { }", original));
	REQUIRE(original->actor_count == 2);
	REQUIRE(!NameIsNone(original->actors[0].name));
	CHECK(TestsText(NameText(original->actors[0].name)) == "crate \"01\"");
	CHECK(NameIsNone(original->actors[1].name));

	string_t text = TestsWriteLevel(original);
	CHECK(TestsContains(text.to_cstr(), "actor\n{\n\tname \"crate \\\"01\\\"\"\n\ttransform"));
	CHECK(TestsCount(text.to_cstr(), "\tname ") == 1); // the unnamed one has no name line

	level_desc_t *read = TestsLevel(1);
	REQUIRE(TestsReadLevel(text.to_cstr(), read));
	CHECK(NameEquals(read->actors[0].name, original->actors[0].name));
	CHECK(NameIsNone(read->actors[1].name));
}

TEST_CASE("unknown keys are skipped with a warning")
{
	level_desc_t *level = TestsLevel(0);
	serializer_reader_t reader;
	REQUIRE(TestsReadLevel("light { color red }\nactor { tag hero transform { position { x 2 } } }", level, &reader));
	CHECK(reader.warning_count == 2);
	CHECK(level->warning_count == 2); // kept with the level: saving it would lose those keys
	REQUIRE(level->actor_count == 1);
	CHECK(level->actors[0].transform.position.x == 2.0f);
}

TEST_CASE("an empty file is an empty level")
{
	level_desc_t *level = TestsLevel(0);
	REQUIRE(TestsReadLevel("# nothing yet\n", level));
	CHECK(level->actor_count == 0);
}

TEST_CASE("broken levels fail as a whole, with the line")
{
	struct broken_case_t
	{
		const char *text;
		const char *error;
	};

	broken_case_t cases[] =
	{
		{ "actor {\n component Laser { }\n}", "line 2: unknown component 'Laser'" },
		{ "actor { component }", "line 1: expected a word '}'" },
		{ "actor { transform { position { x 1 } }", "line 1: expected '}' (end of the text)" },
		{ "camera { view_height big }", "line 1: not a valid number 'big'" },
		{ "actor { }\n}", "line 2: '}' without its '{' '}'" },
		{ "actor { component Mesh { file_name \"a\" } component Mesh { } component Mesh { } component Mesh { } component Mesh { }"
		  " component Mesh { } component Mesh { } component Mesh { } component Mesh { } }",
			"line 1: too many components in this actor (LEVEL_MAX_COMPONENTS_PER_ACTOR) 'Mesh'" },
	};

	for(u32 idx = 0;
		idx < ArrayCount(cases);
		++idx)
	{
		CAPTURE(cases[idx].text);
		serializer_reader_t reader;
		CHECK_FALSE(TestsReadLevel((char*)cases[idx].text, TestsLevel(0), &reader));
		CHECK(TestsText(reader.error) == cases[idx].error);
	}
}

TEST_CASE("a level_desc_t has room for as many actors as it was made with; a copy to one with less room is not made")
{
	SCRATCH_ARENA(&g_memory.transient);
	level_desc_t *big = LevelDescCreate(temp_arena, 300);
	REQUIRE(big != nullptr);
	CHECK_EQ(big->actor_capacity, 300u);
	CHECK_EQ(big->actor_count, 0u);
	string_t text = TestsText("");
	for(u32 idx = 0;
		idx < 200;
		++idx)
	{
		TestsAppend(&text, "actor { }\n");
	}
	serializer_reader_t reader = SerializerReaderBegin(TestsText(text.to_cstr()).buffer, TestsLevelStrings(), 0);
	reader.size = text.size;
	REQUIRE(LevelFileRead(&reader, big));
	CHECK_EQ(big->actor_count, 200u);

	level_desc_t *small = LevelDescCreate(temp_arena, 100);
	REQUIRE(small != nullptr);
	small->actor_count = 7;
	CHECK_FALSE(LevelDescCopy(small, big));
	CHECK_EQ(small->actor_count, 7u); // not changed
	level_desc_t *copy = LevelDescCreate(temp_arena, 200);
	REQUIRE(LevelDescCopy(copy, big));
	CHECK_EQ(copy->actor_count, 200u);
	CHECK(copy->actors != big->actors);

	arena_t tiny = {};
	u8 bytes[64];
	tiny.data = bytes;
	tiny.size = sizeof(bytes);
	CHECK(LevelDescCreate(&tiny, 10) == nullptr); // no room: said, not an assert
}

TEST_CASE("more actors than the level has room for (limits.max_actors) is an error, not an overflow")
{
	string_t text = TestsText("");
	for(u32 idx = 0;
		idx < TESTS_MAX_ACTORS + 1;
		++idx)
	{
		TestsAppend(&text, "actor { }\n");
	}

	serializer_reader_t reader;
	CHECK_FALSE(TestsReadLevel(text.to_cstr(), TestsLevel(0), &reader));
	CHECK(TestsText(reader.error) == TestsFormat("line %u: too many actors (limits.max_actors of the configuration) 'actor'", TESTS_MAX_ACTORS + 1));
}

TEST_CASE("every level the game ships loads without errors or warnings")
{
	// The levels in data/levels/ are edited by hand (and later by the editor): a typo shows up here, not at startup.
	const char *k_game_levels[] =
	{
		"../data/levels/test_alley.level",
		"../data/levels/Dungeon1.level",
		"../data/levels/city.level",
	};

	for(u32 idx = 0;
		idx < ArrayCount(k_game_levels);
		++idx)
	{
		CAPTURE(k_game_levels[idx]);
		string_t text = TestsReadTextFile(k_game_levels[idx]);
		serializer_reader_t reader;
		CHECK(TestsReadLevel(text.to_cstr(), TestsLevel(0), &reader));
		CHECK(TestsText(reader.error) == "");
		CHECK(reader.warning_count == 0);
		CHECK(TestsLevel(0)->actor_count > 0);
	}
}

TEST_CASE("a missing file is reported, not a crash")
{
	char error[SERIALIZER_ERROR_MAX];
	CHECK_FALSE(LevelFileLoad(TestsLevelArena(), (char*)"../tests/data/no_such.level", TestsLevelStrings(), TestsLevel(0), error));
	CHECK(TestsText(error) == "could not read the file");
}

/////////////
/// Live level: load into actors, save back (what the engine and the editor use). Actors without components: no
/// renderer involved.

#define TESTS_LIVE_LEVEL "engine_tests_live_level.tmp"

struct tests_live_level_fixture_t
{
	arena_t actors_sandbox_before; // given back at the end (the memory test checks every sandbox is whole)
	actor_manager_t actor_manager;
	camera_t camera;
	lighting_t lighting;
	char *reason = 0; // of the last Save
	live_level_t live;

	tests_live_level_fixture_t()
	{
		TestsInitEngineMemory();
		actors_sandbox_before = *EngineRequestMemory(enum_memory_sandbox_actor_manager);
		ActorManagerInit(&actor_manager, EngineRequestMemory(enum_memory_sandbox_actor_manager), &g_engine->shared_data);
		live = {};
	}

	~tests_live_level_fixture_t()
	{
		*EngineRequestMemory(enum_memory_sandbox_actor_manager) = actors_sandbox_before;
		PlatformDeleteFile((char*)TESTS_LIVE_LEVEL);
	}

	void WriteFile(char *text)
	{
		REQUIRE(PlatformWriteFile((char*)TESTS_LIVE_LEVEL, (void*)text, cstr_size(text)));
	}

	string_t ReadFile()
	{
		buffer_t file = {};
		REQUIRE(PlatformReadFile(TestsLevelArena(), (char*)TESTS_LIVE_LEVEL, &file));
		return TestsText(file);
	}

	b32 Load()
	{
		return LiveLevelLoad(&live, (char*)TESTS_LIVE_LEVEL, TestsLevelArena(), TestsLevelStrings(), &actor_manager, &camera, &lighting, 0);
	}

	b32 Save()
	{
		return LiveLevelSave(&live, TestsLevelArena(), &actor_manager, &camera, &lighting, NAME_NONE, &reason);
	}
};

#define TESTS_LIVE_LEVEL_TEXT \
	"camera { target { x 1 y 0 z 2 } view_height 20 }\n" \
	"actor { transform { position { x 1 y 0 z 0 } } }\n" \
	"actor { transform { position { x 0 y 0 z 5 } } }\n"

TEST_CASE("the light of a level: white if the file says nothing, and then it is not written")
{
	level_desc_t *level = TestsLevel(0);
	REQUIRE(TestsReadLevel("actor { }", level));
	CHECK(LightingIsDefault(&level->lighting));
	CHECK_FALSE(TestsContains(TestsWriteLevel(level).to_cstr(), "lighting"));

	REQUIRE(TestsReadLevel("lighting { ambient { r 0.1 g 0.25 b 7 } }", level));
	CHECK_EQ(level->lighting.ambient.r, 0.1f);
	CHECK_EQ(level->lighting.ambient.g, 0.25f);
	CHECK_EQ(level->lighting.ambient.b, 1.0f); // there is no more than all of it
	CHECK_EQ(level->warning_count, 0u);

	string_t text = TestsWriteLevel(level);
	level_desc_t *again = TestsLevel(1);
	REQUIRE(TestsReadLevel(text.to_cstr(), again));
	CHECK(SerializerMembersEqual(MetaType_lighting_t, &level->lighting, &again->lighting));
}

TEST_CASE("the game mode of a level: by name, none if the file says nothing (then it is not written), kept by capture and instantiate")
{
	level_desc_t *level = TestsLevel(0);
	REQUIRE(TestsReadLevel("actor { }", level));
	CHECK(NameIsNone(level->game_mode));
	CHECK_FALSE(TestsContains(TestsWriteLevel(level).to_cstr(), "game_mode"));

	REQUIRE(TestsReadLevel("game_mode \"Battle\"\nactor { }", level));
	REQUIRE(!NameIsNone(level->game_mode));
	CHECK(TestsText(NameText(level->game_mode)) == "Battle");
	string_t text = TestsWriteLevel(level);
	CHECK(TestsContains(text.to_cstr(), "game_mode \"Battle\""));
	level_desc_t *again = TestsLevel(1);
	REQUIRE(TestsReadLevel(text.to_cstr(), again));
	CHECK(NameEquals(again->game_mode, level->game_mode)); // interned: the same string

	actor_manager_t actor_manager;
	arena_t sandbox_before = *EngineRequestMemory(enum_memory_sandbox_actor_manager);
	ActorManagerInit(&actor_manager, EngineRequestMemory(enum_memory_sandbox_actor_manager), &g_engine->shared_data);
	camera_t camera = {};
	lighting_t lighting = {};
	name_t game_mode = NAME_NONE;
	REQUIRE(LevelInstantiate(level, &actor_manager, &camera, &lighting, &game_mode));
	CHECK(NameEquals(game_mode, level->game_mode));
	REQUIRE(LevelCapture(&actor_manager, &camera, &lighting, game_mode, again));
	CHECK(NameEquals(again->game_mode, level->game_mode));
	*EngineRequestMemory(enum_memory_sandbox_actor_manager) = sandbox_before;
}

TEST_CASE("two lights are equal if their members are: not the bytes between them, also in a struct inside another")
{
	light_component_t a;
	light_component_t b;
	bytes_set(&a, 0xAA, sizeof(a));
	bytes_set(&b, 0x55, sizeof(b));
	light_component_t light = LightComponent();
	light_component_t *both[2] = { &a, &b };
	for(u32 idx = 0;
		idx < 2;
		++idx)
	{
		both[idx]->light.color = light.light.color;
		both[idx]->light.intensity = light.light.intensity;
		both[idx]->light.radius = light.light.radius;
		both[idx]->light.offset = light.light.offset;
		both[idx]->light.b_shadows = false;
	}
	CHECK(SerializerMembersEqual(MetaType_light_component_t, &a, &b));
	b.light.b_shadows = true;
	CHECK_FALSE(SerializerMembersEqual(MetaType_light_component_t, &a, &b));
}

TEST_CASE("a light component goes to the file and back")
{
	level_desc_t *level = TestsLevel(0);
	REQUIRE(TestsReadLevel("actor { component Light { light { color { g 0.5 } radius 8 offset { y 2 } b_shadows true } } }", level));
	REQUIRE_EQ(level->actors[0].component_count, 1u);
	light_t *light = &((light_component_t*)level->actors[0].components[0].data)->light;
	CHECK_EQ(light->color.r, 1.0f); // what is missing keeps its default
	CHECK_EQ(light->color.g, 0.5f);
	CHECK_EQ(light->intensity, LIGHT_DEFAULT_INTENSITY);
	CHECK_EQ(light->radius, 8.0f);
	CHECK(light->b_shadows);
	CHECK_FALSE(LightComponent().light.b_shadows);

	string_t text = TestsWriteLevel(level);
	level_desc_t *again = TestsLevel(1);
	REQUIRE(TestsReadLevel(text.to_cstr(), again));
	CHECK(SerializerMembersEqual(MetaType_light_component_t, level->actors[0].components[0].data,
	                             again->actors[0].components[0].data));
}

TEST_CASE_FIXTURE(tests_live_level_fixture_t, "live level: load, move, save, load again: the change is there")
{
	WriteFile(TESTS_LIVE_LEVEL_TEXT);
	REQUIRE(Load());
	CHECK_EQ(live.state, (u32)LiveLevel_Loaded);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 2);
	CHECK_VEC3(camera.target, 1.0f, 0.0f, 2.0f);

	actor_t *second = TestsAliveActor(&actor_manager, 1);
	transform_t moved = second->transform;
	moved.position = { -3.5f, 0.25f, 5.0f };
	ActorManagerActorSetTransform(&actor_manager, second->handle, &moved);
	REQUIRE(Save());
	CHECK(reason == nullptr);
	CHECK_FALSE(PlatformFileExists((char*)TESTS_LIVE_LEVEL ".tmp"));

	// "Restart": a fresh world from the saved file.
	*EngineRequestMemory(enum_memory_sandbox_actor_manager) = actors_sandbox_before;
	ActorManagerInit(&actor_manager, EngineRequestMemory(enum_memory_sandbox_actor_manager), &g_engine->shared_data);
	REQUIRE(Load());
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 2);
	CHECK_VEC3(TestsAliveActor(&actor_manager, 0)->transform.position, 1.0f, 0.0f, 0.0f);
	CHECK_VEC3(TestsAliveActor(&actor_manager, 1)->transform.position, -3.5f, 0.25f, 5.0f);
	CHECK_VEC3(camera.target, 1.0f, 0.0f, 2.0f);
	CHECK_EQ(camera.view_height, 20.0f);
}

TEST_CASE_FIXTURE(tests_live_level_fixture_t, "live level: unknown keys -> loads, but saving is refused and the file stays")
{
	char *text = (char*)TESTS_LIVE_LEVEL_TEXT "light { color red }\n";
	WriteFile(text);
	REQUIRE(Load());
	CHECK_EQ(live.state, (u32)LiveLevel_LoadedWithWarnings);
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 2);

	CHECK_FALSE(Save());
	CHECK(TestsContains(reason, "unknown keys")); // what the editor shows
	CHECK_EQ(ReadFile(), text);
}

TEST_CASE_FIXTURE(tests_live_level_fixture_t, "live level: a broken file -> empty world, saving refused, the file stays")
{
	char *text = (char*)TESTS_LIVE_LEVEL_TEXT "actor { transform { position { x oops } } }\n";
	WriteFile(text);
	CHECK_FALSE(Load());
	CHECK_EQ(live.state, (u32)LiveLevel_Failed);
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 0);

	CHECK_FALSE(Save());
	CHECK_EQ(ReadFile(), text);
}

TEST_CASE_FIXTURE(tests_live_level_fixture_t, "live level: a missing file -> saving refused, nothing created")
{
	PlatformDeleteFile((char*)TESTS_LIVE_LEVEL);
	CHECK_FALSE(Load());
	CHECK_EQ(live.state, (u32)LiveLevel_Failed);
	CHECK_FALSE(Save());
	CHECK_FALSE(PlatformFileExists((char*)TESTS_LIVE_LEVEL));
}

TEST_CASE("an actor's type goes through the file, the live actor and back; without one nothing is written")
{
	level_desc_t *level = TestsLevel(0);
	REQUIRE(TestsReadLevel("actor { type \"../data/actors/no_such_kind.asset\" }\nactor { }\n", level));
	REQUIRE_EQ(level->actor_count, 2u);
	CHECK_EQ(level->warning_count, 0u); // the kind's file does not have to exist
	REQUIRE(!NameIsNone(level->actors[0].type));
	name_t type = level->actors[0].type;
	CHECK(cstr_compare(NameText(type), "../data/actors/no_such_kind.asset"));
	CHECK(NameIsNone(level->actors[1].type));

	string_t text = TestsWriteLevel(level);
	CHECK(TestsContains(text.to_cstr(), "\ttype \"../data/actors/no_such_kind.asset\"\n"));
	CHECK(TestsCount(text.to_cstr(), "\ttype ") == 1); // only the first one's

	arena_t *sandbox = EngineRequestMemory(enum_memory_sandbox_actor_manager);
	arena_t sandbox_before = *sandbox;
	static actor_manager_t actor_manager;
	ActorManagerInit(&actor_manager, EngineRequestMemory(enum_memory_sandbox_actor_manager), &g_engine->shared_data);
	camera_t camera = {};
	lighting_t lighting = {};
	REQUIRE(LevelInstantiate(level, &actor_manager, &camera, &lighting, 0));
	actor_t *first = TestsAliveActor(&actor_manager, 0);
	CHECK(NameEquals(first->type, type));
	CHECK_EQ(first->id, 0u); // ids go from 0 up, whatever TESTS_MAX_ACTORS is
	CHECK_EQ(TestsAliveActor(&actor_manager, 1)->id, 1u);
	CHECK(NameEquals(ActorManagerFindActor(&actor_manager, ActorManagerDuplicateActor(&actor_manager, ActorHandleOf(first)))->type, type));

	level_actor_desc_t desc;
	REQUIRE(LevelActorCapture(first, &desc));
	CHECK(NameEquals(desc.type, type));
	desc.type = NAME_NONE;
	LevelActorApply(&actor_manager, first->handle, &desc); // what undo does
	CHECK(NameIsNone(first->type));
	*sandbox = sandbox_before;
}

#define TESTS_SPAWN_ASSET "engine_tests_spawn.tmp"

/* An actor manager of its own in the engine's sandbox (given back at the end), and an actor asset on disk to spawn. */
struct tests_spawn_fixture_t
{
	arena_t sandbox_before;
	actor_manager_t *actor_manager;

	tests_spawn_fixture_t()
	{
		TestsInitEngineMemory();
		static actor_manager_t static_actors;
		actor_manager = &static_actors;
		sandbox_before = *EngineRequestMemory(enum_memory_sandbox_actor_manager);
		REQUIRE(ActorManagerInit(actor_manager, EngineRequestMemory(enum_memory_sandbox_actor_manager), &g_engine->shared_data));
		char *text = (char*)"version 1 asset Actor { transform { position { x 0 y 0.45 z 0 } rotation { x 0 y 10 z 0 }"
			" scale { x 2 y 2 z 2 } } component Controllable { } }";
		REQUIRE(PlatformWriteFile((char*)TESTS_SPAWN_ASSET, text, cstr_size(text)));
	}

	~tests_spawn_fixture_t()
	{
		PlatformDeleteFile((char*)TESTS_SPAWN_ASSET);
		*EngineRequestMemory(enum_memory_sandbox_actor_manager) = sandbox_before;
	}
};

TEST_CASE_FIXTURE(tests_spawn_fixture_t, "spawning from an actor asset: its components, the place's position and rotation plus its own, its scale")
{
	transform_t place = TransformIdentity();
	place.position = { 1.0f, 0.0f, 2.0f };
	place.rotation = { 0.0f, 90.0f, 0.0f };
	actor_handle_t handle = ActorManagerSpawnActor(actor_manager, TestsLevelStrings(), (char*)TESTS_SPAWN_ASSET, &place);
	actor_t *actor = ActorManagerFindActor(actor_manager, handle);
	REQUIRE(actor);
	CHECK(ACTOR_FIND_COMPONENT(actor, Controllable) != nullptr);
	CHECK_EQ(actor->transform.position.x, 1.0f);
	CHECK(actor->transform.position.y == doctest::Approx(0.45f));
	CHECK_EQ(actor->transform.position.z, 2.0f);
	CHECK(actor->transform.rotation.y == doctest::Approx(100.0f));
	CHECK_EQ(actor->transform.scale.x, 2.0f);
	CHECK(NameEquals(actor->type, NameFromText(TestsLevelStrings(), (char*)TESTS_SPAWN_ASSET))); // where it came from
	CHECK((ActorManagerActorFlags(actor_manager, handle) & ActorFlag_Spawned) != 0);
}

TEST_CASE_FIXTURE(tests_spawn_fixture_t, "spawning: an asset that cannot be read, or no free actor, makes nothing")
{
	transform_t place = TransformIdentity();
	CHECK(ActorHandleIsNone(ActorManagerSpawnActor(actor_manager, TestsLevelStrings(), (char*)"engine_tests_no_such.asset", &place)));
	CHECK(ActorHandleIsNone(ActorManagerSpawnActor(actor_manager, TestsLevelStrings(), 0, &place)));
	CHECK_EQ(ActorManagerLiveCount(actor_manager), 0u);
	for(u32 idx = 0;
		idx < TESTS_MAX_ACTORS;
		++idx)
	{
		REQUIRE_FALSE(ActorHandleIsNone(ActorManagerCreateActor(actor_manager, &place)));
	}
	CHECK(ActorHandleIsNone(ActorManagerSpawnActor(actor_manager, TestsLevelStrings(), (char*)TESTS_SPAWN_ASSET, &place)));
}

TEST_CASE_FIXTURE(tests_spawn_fixture_t, "what is spawned is the game's: a capture of the level (save, --dump, Play) leaves it out")
{
	transform_t place = TransformIdentity();
	actor_handle_t level_actor = ActorManagerCreateActor(actor_manager, &place);
	REQUIRE_FALSE(ActorHandleIsNone(level_actor));
	REQUIRE_FALSE(ActorHandleIsNone(ActorManagerSpawnActor(actor_manager, TestsLevelStrings(), (char*)TESTS_SPAWN_ASSET, &place)));
	CHECK_EQ(ActorManagerLiveCount(actor_manager), 2u);

	camera_t camera = {};
	CameraIsometricInit(&camera, vec3_t{ 0.0f, 0.0f, 0.0f });
	lighting_t lighting = {};
	level_desc_t *level = TestsLevel(0);
	REQUIRE(LevelCapture(actor_manager, &camera, &lighting, NAME_NONE, level));
	CHECK_EQ(level->actor_count, 1u);
	CHECK_FALSE(TestsContains(TestsWriteLevel(level).to_cstr(), "Controllable"));
}

TEST_SUITE_END();
