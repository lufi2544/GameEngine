/* scene_file.h: .scene text <-> scene data (step 1 of loading). Data only: nothing here creates actors or touches the
 * renderer; that is SceneInstantiate, tested by rendering from data. */

TEST_SUITE_BEGIN("scene_file");

#define TESTS_ALLEY_SCENE "../tests/data/test_alley.scene"

static string_table_t*
TestsSceneStrings()
{
	static string_table_t table;
	static bool b_initialized = false;
	if(!b_initialized)
	{
		TestsInitEngineMemory();
		table = {};
		StringTableInit(&table);
		b_initialized = true;
	}
	return &table;
}

static arena_t*
TestsSceneArena()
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

/** scene_desc_t is big (every actor slot): one static instance per need instead of the stack. */
static scene_desc_t*
TestsScene(u32 slot)
{
	static scene_desc_t scenes[2];
	memset(&scenes[slot], 0xCD, sizeof(scene_desc_t)); // garbage: reading must set everything it uses
	return &scenes[slot];
}

static b32
TestsReadScene(const std::string &text, scene_desc_t *scene, serializer_reader_t *out_reader = 0)
{
	buffer_t buffer;
	buffer.data = (u8*)text.data();
	buffer.size = text.size();
	serializer_reader_t reader = SerializerReaderBegin(buffer, TestsSceneStrings());
	b32 b_ok = SceneFileRead(&reader, scene);
	if(out_reader)
	{
		*out_reader = reader;
	}
	return b_ok;
}

static std::string
TestsWriteScene(scene_desc_t *scene)
{
	serializer_writer_t writer = SerializerWriterBegin(TestsSceneArena(), Kilobyte(256));
	SceneFileWrite(&writer, scene);
	REQUIRE_FALSE(writer.b_error);
	buffer_t text = SerializerWriterResult(&writer);
	return std::string((const char*)text.data, (size_t)text.size);
}

static std::string
TestsReadTextFile(const char *path)
{
	buffer_t file = {};
	REQUIRE(PlatformReadFile(TestsSceneArena(), (char*)path, &file));
	return std::string((const char*)file.data, (size_t)file.size);
}

static mesh_component_t*
TestsMesh(scene_actor_desc_t *actor, u32 idx)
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

TEST_CASE("the test alley loads with its camera, actors, transforms and meshes")
{
	scene_desc_t *scene = TestsScene(0);
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(SceneFileLoad(TestsSceneArena(), (char*)TESTS_ALLEY_SCENE, TestsSceneStrings(), scene, error));

	// Camera: the values from the file, the rest from the isometric defaults, position already derived.
	camera_t expected_camera;
	CameraIsometricInit(&expected_camera, { 0.0f, 0.0f, 0.0f });
	expected_camera.view_height = 14.0f;
	CameraUpdate(&expected_camera);
	CHECK(scene->camera.view_height == 14.0f);
	CHECK(scene->camera.yaw == expected_camera.yaw);
	CHECK(memcmp(&scene->camera.position, &expected_camera.position, sizeof(vec3_t)) == 0);

	REQUIRE(scene->actor_count == 8);

	// The floor slab.
	scene_actor_desc_t *floor = &scene->actors[0];
	CHECK_VEC3(floor->transform.position, 0.0f, -0.1f, 0.0f);
	CHECK_VEC3(floor->transform.rotation, 0.0f, 0.0f, 0.0f);
	CHECK_VEC3(floor->transform.scale, 4.0f, 0.1f, 4.0f);
	REQUIRE(floor->component_count == 1);
	mesh_component_t *floor_mesh = TestsMesh(floor, 0);
	REQUIRE(floor_mesh->file_name);
	CHECK(strcmp(floor_mesh->file_name->to_cstr(), "../data/cube_simple_uv.obj") == 0);
	CHECK(strcmp(floor_mesh->texture_name->to_cstr(), "../data/floor_tiles.png") == 0);
	CHECK(floor_mesh->scene_proxy == nullptr); // runtime data: defaults, not from the file
	CHECK(floor_mesh->vertex_num == 0);

	// The stacked crate, last in the file.
	scene_actor_desc_t *stacked = &scene->actors[7];
	CHECK_VEC3(stacked->transform.position, -0.5f, 1.35f, 2.5f);
	CHECK(strcmp(TestsMesh(stacked, 0)->texture_name->to_cstr(), "../data/crate.png") == 0);

	// Every crate uses the same string table entries: the strings are not duplicated.
	CHECK(TestsMesh(&scene->actors[3], 0)->texture_name == TestsMesh(&scene->actors[4], 0)->texture_name);
}

TEST_CASE("the test alley file is exactly what the writer produces")
{
	// Keeps the file in the canonical format: a later save (editor) changes only what was edited.
	scene_desc_t *scene = TestsScene(0);
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(SceneFileLoad(TestsSceneArena(), (char*)TESTS_ALLEY_SCENE, TestsSceneStrings(), scene, error));

	std::string file = TestsReadTextFile(TESTS_ALLEY_SCENE);
	std::string without_comment_lines;
	size_t at = 0;
	while(at < file.size())
	{
		size_t end = file.find('\n', at);
		end = (end == std::string::npos) ? file.size() : end + 1;
		if(file[at] != '#')
		{
			without_comment_lines += file.substr(at, end - at);
		}
		at = end;
	}

	CHECK(TestsWriteScene(scene) == without_comment_lines);
}

TEST_CASE("write, read: the same scene")
{
	scene_desc_t *original = TestsScene(0);
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(SceneFileLoad(TestsSceneArena(), (char*)TESTS_ALLEY_SCENE, TestsSceneStrings(), original, error));
	original->actors[2].transform.rotation = { 0.1f, -1.0f / 3.0f, 3.14159265f };
	original->camera.target = { 1.25f, 0.0f, -7.5f };
	CameraUpdate(&original->camera);

	scene_desc_t *read = TestsScene(1);
	REQUIRE(TestsReadScene(TestsWriteScene(original), read));

	CHECK(memcmp(&read->camera, &original->camera, sizeof(camera_t)) == 0);
	REQUIRE(read->actor_count == original->actor_count);
	for(u32 idx = 0;
		idx < read->actor_count;
		++idx)
	{
		CAPTURE(idx);
		CHECK(memcmp(&read->actors[idx].transform, &original->actors[idx].transform, sizeof(transform_t)) == 0);
		REQUIRE(read->actors[idx].component_count == original->actors[idx].component_count);
		CHECK(TestsMesh(&read->actors[idx], 0)->file_name == TestsMesh(&original->actors[idx], 0)->file_name);
		CHECK(TestsMesh(&read->actors[idx], 0)->texture_name == TestsMesh(&original->actors[idx], 0)->texture_name);
	}
}

TEST_CASE("save to disk and load back")
{
	scene_desc_t *original = TestsScene(0);
	char error[SERIALIZER_ERROR_MAX];
	REQUIRE(SceneFileLoad(TestsSceneArena(), (char*)TESTS_ALLEY_SCENE, TestsSceneStrings(), original, error));
	REQUIRE(SceneFileSave(TestsSceneArena(), (char*)"engine_tests_scene.tmp", original));

	scene_desc_t *read = TestsScene(1);
	b32 b_loaded = SceneFileLoad(TestsSceneArena(), (char*)"engine_tests_scene.tmp", TestsSceneStrings(), read, error);
	DeleteFileA("engine_tests_scene.tmp");
	REQUIRE(b_loaded);
	CHECK(read->actor_count == original->actor_count);
	CHECK(memcmp(&read->actors[5].transform, &original->actors[5].transform, sizeof(transform_t)) == 0);
}

TEST_CASE("defaults: no camera, actor without transform, component with missing members")
{
	scene_desc_t *scene = TestsScene(0);
	REQUIRE(TestsReadScene("actor { component Mesh { file_name \"a.obj\" } }", scene));

	camera_t default_camera;
	CameraIsometricInit(&default_camera, { 0.0f, 0.0f, 0.0f });
	CHECK(memcmp(&scene->camera, &default_camera, sizeof(camera_t)) == 0);

	REQUIRE(scene->actor_count == 1);
	transform_t identity = TransformIdentity();
	CHECK(memcmp(&scene->actors[0].transform, &identity, sizeof(transform_t)) == 0);
	CHECK(TestsMesh(&scene->actors[0], 0)->texture_name == nullptr);
}

static sprite_component_t*
TestsSprite(scene_actor_desc_t *actor, u32 idx)
{
	REQUIRE(idx < actor->component_count);
	REQUIRE(actor->components[idx].type == ComponentType_Sprite);
	return (sprite_component_t*)actor->components[idx].data;
}

TEST_CASE("sprite components: read, defaults, and together with a mesh")
{
	scene_desc_t *scene = TestsScene(0);
	REQUIRE(TestsReadScene(
		"actor { transform { position { x 0.5 y 0 z -1.5 } } component Sprite { texture_name \"../data/sprite_test.png\" height 2.5 } }\n"
		"actor { component Sprite { texture_name \"../data/sprite_test.png\" } }\n"
		"actor { component Mesh { file_name \"a.obj\" } component Sprite { } }\n", scene));
	REQUIRE(scene->actor_count == 3);

	sprite_component_t *first = TestsSprite(&scene->actors[0], 0);
	CHECK(strcmp(first->texture_name->to_cstr(), "../data/sprite_test.png") == 0);
	CHECK(first->height == 2.5f);
	CHECK(first->proxy == nullptr); // runtime data, never from the file

	// No height: the default one. Same texture text: the same string table entry.
	sprite_component_t *second = TestsSprite(&scene->actors[1], 0);
	CHECK(second->height == SPRITE_DEFAULT_HEIGHT);
	CHECK(second->texture_name == first->texture_name);

	// A mesh and a sprite on the same actor.
	REQUIRE(scene->actors[2].component_count == 2);
	CHECK(scene->actors[2].components[0].type == ComponentType_Mesh);
	CHECK(TestsSprite(&scene->actors[2], 1)->texture_name == nullptr);
}

TEST_CASE("sprite components: write, read, the same")
{
	scene_desc_t *original = TestsScene(0);
	REQUIRE(TestsReadScene("actor { component Sprite { texture_name \"../data/sprite_test.png\" height 1.25 } }", original));

	std::string text = TestsWriteScene(original);
	CHECK(text.find("\tcomponent Sprite\n\t{\n\t\ttexture_name \"../data/sprite_test.png\"\n\t\theight 1.25\n\t}\n") != std::string::npos);

	scene_desc_t *read = TestsScene(1);
	REQUIRE(TestsReadScene(text, read));
	REQUIRE(read->actor_count == 1);
	CHECK(TestsSprite(&read->actors[0], 0)->texture_name == TestsSprite(&original->actors[0], 0)->texture_name);
	CHECK(TestsSprite(&read->actors[0], 0)->height == 1.25f);
}

TEST_CASE("unknown keys are skipped with a warning")
{
	scene_desc_t *scene = TestsScene(0);
	serializer_reader_t reader;
	REQUIRE(TestsReadScene("light { color red }\nactor { tag hero transform { position { x 2 } } }", scene, &reader));
	CHECK(reader.warning_count == 2);
	CHECK(scene->warning_count == 2); // kept with the scene: saving it would lose those keys
	REQUIRE(scene->actor_count == 1);
	CHECK(scene->actors[0].transform.position.x == 2.0f);
}

TEST_CASE("an empty file is an empty scene")
{
	scene_desc_t *scene = TestsScene(0);
	REQUIRE(TestsReadScene("# nothing yet\n", scene));
	CHECK(scene->actor_count == 0);
}

TEST_CASE("broken scenes fail as a whole, with the line")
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
		{ "actor { component Mesh { file_name \"a\" } component Mesh { } component Mesh { } component Mesh { } component Mesh { } }",
			"line 1: too many components in this actor (SCENE_MAX_COMPONENTS_PER_ACTOR) 'Mesh'" },
	};

	for(u32 idx = 0;
		idx < ArrayCount(cases);
		++idx)
	{
		std::string case_text = cases[idx].text;
		CAPTURE(case_text);
		serializer_reader_t reader;
		CHECK_FALSE(TestsReadScene(case_text, TestsScene(0), &reader));
		CHECK(std::string(reader.error) == cases[idx].error);
	}
}

TEST_CASE("more actors than SCENE_MAX_ACTORS is an error, not an overflow")
{
	std::string text;
	for(u32 idx = 0;
		idx < SCENE_MAX_ACTORS + 1;
		++idx)
	{
		text += "actor { }\n";
	}

	serializer_reader_t reader;
	CHECK_FALSE(TestsReadScene(text, TestsScene(0), &reader));
	CHECK(std::string(reader.error) == "line " + std::to_string(SCENE_MAX_ACTORS + 1) + ": too many actors (SCENE_MAX_ACTORS) 'actor'");
}

TEST_CASE("every scene the game ships loads without errors or warnings")
{
	// The scenes in data/scenes/ are edited by hand (and later by the editor): a typo shows up here, not at startup.
	const char *k_game_scenes[] =
	{
		"../data/scenes/test_alley.scene",
	};

	for(u32 idx = 0;
		idx < ArrayCount(k_game_scenes);
		++idx)
	{
		std::string path = k_game_scenes[idx];
		CAPTURE(path);
		std::string text = TestsReadTextFile(k_game_scenes[idx]);
		serializer_reader_t reader;
		CHECK(TestsReadScene(text, TestsScene(0), &reader));
		CHECK(std::string(reader.error) == "");
		CHECK(reader.warning_count == 0);
		CHECK(TestsScene(0)->actor_count > 0);
	}
}

TEST_CASE("a missing file is reported, not a crash")
{
	char error[SERIALIZER_ERROR_MAX];
	CHECK_FALSE(SceneFileLoad(TestsSceneArena(), (char*)"../tests/data/no_such.scene", TestsSceneStrings(), TestsScene(0), error));
	CHECK(std::string(error) == "could not read the file");
}

/////////////
/// Live scene: load into actors, save back (what the engine and the editor use). Actors without components: no
/// renderer involved.

#define TESTS_LIVE_SCENE "engine_tests_live_scene.tmp"

struct tests_live_scene_fixture_t
{
	arena_t actors_sandbox_before; // given back at the end (the memory test checks every sandbox is whole)
	actor_manager_t actors;
	camera_t camera;
	live_scene_t live;

	tests_live_scene_fixture_t()
	{
		TestsInitEngineMemory();
		actors_sandbox_before = *EngineRequestMemory(enum_memory_sandbox_actors);
		ActorManagerInit(&actors);
		live = {};
	}

	~tests_live_scene_fixture_t()
	{
		*EngineRequestMemory(enum_memory_sandbox_actors) = actors_sandbox_before;
		DeleteFileA(TESTS_LIVE_SCENE);
	}

	void WriteFile(const std::string &text)
	{
		REQUIRE(PlatformWriteFile((char*)TESTS_LIVE_SCENE, (void*)text.data(), text.size()));
	}

	std::string ReadFile()
	{
		buffer_t file = {};
		REQUIRE(PlatformReadFile(TestsSceneArena(), (char*)TESTS_LIVE_SCENE, &file));
		return std::string((char*)file.data, (size_t)file.size);
	}

	b32 Load()
	{
		return LiveSceneLoad(&live, (char*)TESTS_LIVE_SCENE, TestsSceneArena(), TestsSceneStrings(), &actors, &camera);
	}

	b32 Save()
	{
		return LiveSceneSave(&live, TestsSceneArena(), &actors, &camera);
	}
};

#define TESTS_LIVE_SCENE_TEXT \
	"camera { target { x 1 y 0 z 2 } view_height 20 }\n" \
	"actor { transform { position { x 1 y 0 z 0 } } }\n" \
	"actor { transform { position { x 0 y 0 z 5 } } }\n"

TEST_CASE_FIXTURE(tests_live_scene_fixture_t, "live scene: load, move, save, load again: the change is there")
{
	WriteFile(TESTS_LIVE_SCENE_TEXT);
	REQUIRE(Load());
	CHECK_EQ(live.state, (u32)LiveScene_Loaded);
	REQUIRE_EQ(ActorManagerLiveCount(&actors), 2);
	CHECK_VEC3(camera.target, 1.0f, 0.0f, 2.0f);

	actor_t *second = ActorManagerLiveActor(&actors, 1);
	transform_t moved = second->transform;
	moved.position = { -3.5f, 0.25f, 5.0f };
	ActorSetTransform(second, &moved);
	REQUIRE(Save());
	CHECK_FALSE(PlatformFileExists((char*)TESTS_LIVE_SCENE ".tmp"));

	// "Restart": a fresh world from the saved file.
	*EngineRequestMemory(enum_memory_sandbox_actors) = actors_sandbox_before;
	ActorManagerInit(&actors);
	REQUIRE(Load());
	REQUIRE_EQ(ActorManagerLiveCount(&actors), 2);
	CHECK_VEC3(ActorManagerLiveActor(&actors, 0)->transform.position, 1.0f, 0.0f, 0.0f);
	CHECK_VEC3(ActorManagerLiveActor(&actors, 1)->transform.position, -3.5f, 0.25f, 5.0f);
	CHECK_VEC3(camera.target, 1.0f, 0.0f, 2.0f);
	CHECK_EQ(camera.view_height, 20.0f);
}

TEST_CASE_FIXTURE(tests_live_scene_fixture_t, "live scene: unknown keys -> loads, but saving is refused and the file stays")
{
	std::string text = TESTS_LIVE_SCENE_TEXT "light { color red }\n";
	WriteFile(text);
	REQUIRE(Load());
	CHECK_EQ(live.state, (u32)LiveScene_LoadedWithWarnings);
	CHECK_EQ(ActorManagerLiveCount(&actors), 2);

	CHECK_FALSE(Save());
	CHECK_EQ(ReadFile(), text);
}

TEST_CASE_FIXTURE(tests_live_scene_fixture_t, "live scene: a broken file -> empty world, saving refused, the file stays")
{
	std::string text = TESTS_LIVE_SCENE_TEXT "actor { transform { position { x oops } } }\n";
	WriteFile(text);
	CHECK_FALSE(Load());
	CHECK_EQ(live.state, (u32)LiveScene_Failed);
	CHECK_EQ(ActorManagerLiveCount(&actors), 0);

	CHECK_FALSE(Save());
	CHECK_EQ(ReadFile(), text);
}

TEST_CASE_FIXTURE(tests_live_scene_fixture_t, "live scene: a missing file -> saving refused, nothing created")
{
	DeleteFileA(TESTS_LIVE_SCENE);
	CHECK_FALSE(Load());
	CHECK_EQ(live.state, (u32)LiveScene_Failed);
	CHECK_FALSE(Save());
	CHECK_FALSE(PlatformFileExists((char*)TESTS_LIVE_SCENE));
}

TEST_SUITE_END();
