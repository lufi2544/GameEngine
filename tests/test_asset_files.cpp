/* asset_files.h: assets renamed and duplicated, with the files that name them. */

#if WITH_EDITOR

TEST_SUITE_BEGIN("asset_files");

#define TESTS_FILES_ROOT "engine_tests_files.tmp/"

struct tests_files_t
{
	asset_registry_t *asset_registry;
	tests_subsystem_scope_t *registry_scope;
	asset_files_renamed_t renamed;

	tests_files_t()
	{
		static asset_registry_t static_registry; // big: not on the stack
		TestsInitEngineMemory();
		asset_registry = &static_registry;
		AssetRegistryInit(asset_registry, 0, 0);
		static u8 scope_memory[sizeof(tests_subsystem_scope_t)];
		registry_scope = new(scope_memory) tests_subsystem_scope_t(Subsystem_AssetRegistry, asset_registry);
		PlatformCreateDirectory((char*)TESTS_FILES_ROOT);
	}

	~tests_files_t()
	{
		registry_scope->~tests_subsystem_scope_t();
		SCRATCH_ARENA(&g_memory.transient);
		platform_directory_list_t list = {};
		PlatformListDirectory(temp_arena, (char*)TESTS_FILES_ROOT, &list);
		for(u32 idx = 0;
			idx < list.count;
			++idx)
		{
			PlatformDeleteFile(NameText(Path(list.entries[idx].name)));
		}
		TestsRemoveDirectory((char*)TESTS_FILES_ROOT);
	}

	name_t Path(const char *file)
	{
		return NameFromText(TestsLevelStrings(), TestsFormat(TESTS_FILES_ROOT "%s", file).to_cstr());
	}

	void Write(const char *file, const char *text)
	{
		TestsWriteTextFile(NameText(Path(file)), (char*)text);
	}

	void Add(u32 type, const char *file, const char *text)
	{
		asset_t *asset = &asset_registry->assets[asset_registry->count++];
		*asset = {};
		asset->type = type;
		asset->path = Path(file);
		asset->name = EditorFileName(NameText(asset->path));
		Write(file, text);
	}

	string_t Read(const char *file)
	{
		SCRATCH_ARENA(&g_memory.transient);
		buffer_t text = {};
		return PlatformReadFile(temp_arena, NameText(Path(file)), &text) ? TestsText((char*)text.data, text.size) : TestsText((char*)"(none)");
	}

	b32 Rename(const char *file, const char *name)
	{
		return AssetFilesRename(TestsTextArena(), TestsSharedData(), (char*)TESTS_FILES_ROOT, Path(file), (char*)name, &renamed);
	}

	u32 Users(const char *file)
	{
		SCRATCH_ARENA(&g_memory.transient);
		name_t *users = 0;
		u32 count = 0;
		CHECK(AssetFilesUsers(temp_arena, asset_registry, TestsLevelStrings(), (char*)TESTS_FILES_ROOT, Path(file), &users, &count));
		return count;
	}

	// The files there are, whatever was written aside included.
	u32 Files()
	{
		SCRATCH_ARENA(&g_memory.transient);
		platform_directory_list_t list = {};
		PlatformListDirectory(temp_arena, (char*)TESTS_FILES_ROOT, &list);
		return list.count;
	}
};

TEST_CASE_FIXTURE(tests_files_t, "renamed: whoever names it changes, and only that of its text")
{
	Add(AssetType_Texture, "crate.asset", "me");
	Add(AssetType_Actor, "a.asset", "# \"" TESTS_FILES_ROOT "crate.asset\"\nx   \"" TESTS_FILES_ROOT "crate.asset\"\r\n\t{ \"" TESTS_FILES_ROOT
	    "crate.asset\" \"" TESTS_FILES_ROOT "crate_b.asset\" name \"crate\" }  ");
	Add(AssetType_Level, "l.level", "\"" TESTS_FILES_ROOT "crate.asset\"");
	Add(AssetType_Mesh, "other.asset", "\"crate.asset\"");
	Write("game.config", "widget \"" TESTS_FILES_ROOT "crate.asset\"");
	Write("notes.txt", "\"" TESTS_FILES_ROOT "crate.asset\"");
	CHECK_EQ(Users("crate.asset"), 3u);
	CHECK_EQ(Users("other.asset"), 0u);

	REQUIRE(Rename("crate.asset", "big box.asset")); // with its extension or without it
	CHECK(TestsText(NameText(renamed.path)) == TESTS_FILES_ROOT "big box.asset");
	CHECK_EQ(renamed.changed_count, 3u);
	CHECK(Read("crate.asset") == "(none)");
	CHECK(Read("big box.asset") == "me");
	CHECK(Read("a.asset") == "# \"" TESTS_FILES_ROOT "crate.asset\"\nx   \"" TESTS_FILES_ROOT "big box.asset\"\r\n\t{ \"" TESTS_FILES_ROOT
	      "big box.asset\" \"" TESTS_FILES_ROOT "crate_b.asset\" name \"crate\" }  ");
	CHECK(Read("l.level") == "\"" TESTS_FILES_ROOT "big box.asset\"");
	CHECK(Read("other.asset") == "\"crate.asset\"");
	CHECK(Read("game.config") == "widget \"" TESTS_FILES_ROOT "big box.asset\"");
	CHECK(Read("notes.txt") == "\"" TESTS_FILES_ROOT "crate.asset\""); // not an asset
	CHECK_EQ(Files(), 6u); // nothing aside
}

TEST_CASE_FIXTURE(tests_files_t, "a level is renamed where it is said by its name too: what is not a level keeps it")
{
	Add(AssetType_Level, "drain.level", "door { level \"drain\" }");
	Add(AssetType_Level, "b.level", "door { level \"drain\" } name \"drain\" door { level \"drain_2\" }");
	Add(AssetType_Blueprint, "bp.asset", "{ name \"level\" text \"drain\" } { name \"title\" text \"drain\" }");
	Write("engine.config", "start_level \"drain.level\"");
	REQUIRE(Rename("drain.level", "sewer"));
	CHECK(Read("sewer.level") == "door { level \"sewer\" }");
	CHECK(Read("b.level") == "door { level \"sewer\" } name \"drain\" door { level \"drain_2\" }");
	CHECK(Read("bp.asset") == "{ name \"level\" text \"sewer\" } { name \"title\" text \"drain\" }");
	CHECK(Read("engine.config") == "start_level \"sewer.level\"");
	CHECK_EQ(renamed.changed_count, 3u); // itself apart
}

struct tests_files_tags_t : tests_files_t
{
	gameplay_tags_t *gameplay_tags;

	tests_files_tags_t()
	{
		static gameplay_tags_t static_tags;
		gameplay_tags = &static_tags;
		*gameplay_tags = {};
		gameplay_tags->string_table = TestsLevelStrings();
		text_format(gameplay_tags->path, sizeof(gameplay_tags->path), "%s", TESTS_FILES_ROOT GAMEPLAY_TAGS_FILE);
		char reason[GAMEPLAY_TAGS_REASON_MAX];
		GameplayTagsAdd(gameplay_tags, (char*)"Enemy.Boss", reason);
		GameplayTagsAdd(gameplay_tags, (char*)"Player", reason);
		GameplayTagsSave(gameplay_tags);
	}

	b32 RenameTag(const char *tag, const char *text)
	{
		return AssetFilesRenameTag(TestsTextArena(), TestsSharedData(), (char*)TESTS_FILES_ROOT, gameplay_tags, NameFromText(TestsLevelStrings(), (char*)tag),
		                           (char*)text, &renamed);
	}

	u32 TagUsers(const char *tag)
	{
		SCRATCH_ARENA(&g_memory.transient);
		name_t *users = 0;
		u32 count = 0;
		CHECK(AssetFilesTagUsers(temp_arena, asset_registry, TestsLevelStrings(), (char*)TESTS_FILES_ROOT, NameFromText(TestsLevelStrings(), (char*)tag), &users,
		                         &count));
		return count;
	}
};

TEST_CASE_FIXTURE(tests_files_tags_t, "a tag renamed: it and the ones under it, in the list and where they are said as a tag; the rest keeps its text")
{
	Add(AssetType_Level, "a.level", "name \"Enemy\" component Tags { tags { \"Enemy.Boss\"  \"Player\" \"Enemy\" \"Enemy_2\" } }");
	Add(AssetType_Blueprint, "b.asset", "{ name \"tag\" text \"Enemy.Boss\" } { name \"title\" text \"Enemy\" }");
	Add(AssetType_Actor, "c.asset", "component Tags { tags { \"Player\" } }");
	CHECK_EQ(TagUsers("Enemy"), 2u);
	CHECK_EQ(TagUsers("Enemy.Boss"), 2u);
	CHECK_EQ(TagUsers("Player"), 2u);

	REQUIRE(RenameTag("Enemy", "Foe.Old"));
	CHECK(TestsText(NameText(renamed.path)) == "Foe.Old");
	CHECK_EQ(renamed.changed_count, 2u);
	CHECK(Read("a.level") == "name \"Enemy\" component Tags { tags { \"Foe.Old.Boss\"  \"Player\" \"Foe.Old\" \"Enemy_2\" } }");
	CHECK(Read("b.asset") == "{ name \"tag\" text \"Foe.Old.Boss\" } { name \"title\" text \"Enemy\" }");
	CHECK(Read("c.asset") == "component Tags { tags { \"Player\" } }");
	CHECK(GameplayTagsFind(gameplay_tags, NameFromText(TestsLevelStrings(), (char*)"Foe.Old.Boss")));
	CHECK_FALSE(GameplayTagsFind(gameplay_tags, NameFromText(TestsLevelStrings(), (char*)"Enemy")));

	// Its file says the same as the list.
	REQUIRE(GameplayTagsLoad(gameplay_tags));
	CHECK(GameplayTagsFind(gameplay_tags, NameFromText(TestsLevelStrings(), (char*)"Foe.Old.Boss")));
	CHECK_EQ(gameplay_tags->count, 4u);
	CHECK_EQ(Files(), 4u); // nothing aside

	// The ones a file says, each once.
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t text = {};
	u32 count = 0;
	REQUIRE(PlatformReadFile(temp_arena, NameText(Path("a.level")), &text));
	AssetFilesTagsOf(temp_arena, TestsLevelStrings(), text, &count);
	CHECK_EQ(count, 4u);
}

TEST_CASE_FIXTURE(tests_files_tags_t, "a tag NOT renamed: the list and the files as they were")
{
	Add(AssetType_Level, "a.level", "component Tags { tags { \"Enemy\" } }");
	const char *wrong[] = { "Player", "Bad name", "", "Enemy.Under" };
	for(u32 idx = 0;
		idx < ArrayCount(wrong);
		++idx)
	{
		CAPTURE(wrong[idx]);
		CHECK_FALSE(RenameTag("Enemy", wrong[idx]));
		CHECK(renamed.reason[0]);
		CHECK(Read("a.level") == "component Tags { tags { \"Enemy\" } }");
		CHECK_EQ(gameplay_tags->count, 3u);
	}
}

TEST_CASE_FIXTURE(tests_files_t, "not renamed: the reason, and every file as it was")
{
	Add(AssetType_Texture, "crate.asset", "me");
	Add(AssetType_Texture, "taken.asset", "other");
	Add(AssetType_Actor, "a.asset", "\"" TESTS_FILES_ROOT "crate.asset\"");
	Add(AssetType_Actor, "b.asset", "\"" TESTS_FILES_ROOT "crate.asset\"");
	CHECK_FALSE(Rename("crate.asset", ""));
	CHECK(TestsText(renamed.reason) == "it needs a name");
	CHECK_FALSE(Rename("crate.asset", "crate"));
	CHECK_FALSE(Rename("crate.asset", "taken"));
	CHECK(TestsText(renamed.reason) == "taken.asset is already there");
	CHECK_FALSE(Rename("gone.asset", "x"));

	// The second one cannot be written aside: a folder has its place.
	PlatformCreateDirectory((char*)TESTS_FILES_ROOT "b.asset.renaming");
	CHECK_FALSE(Rename("crate.asset", "box"));
	CHECK(TestsText(renamed.reason) == "b.asset could not be written");
	TestsRemoveDirectory((char*)TESTS_FILES_ROOT "b.asset.renaming");

	// The asset cannot take its name: the files that had changed go back.
	PlatformDeleteFile(NameText(Path("crate.asset")));
	CHECK_FALSE(Rename("crate.asset", "box"));
	CHECK(Read("box.asset") == "(none)");
	CHECK(Read("a.asset") == "\"" TESTS_FILES_ROOT "crate.asset\"");
	CHECK(Read("b.asset") == "\"" TESTS_FILES_ROOT "crate.asset\"");
	CHECK_EQ(Files(), 3u);
}

TEST_CASE_FIXTURE(tests_files_t, "only its capitals change, and what a file cannot be called")
{
	Add(AssetType_Texture, "crate.asset", "me");
	Add(AssetType_Actor, "a.asset", "\"" TESTS_FILES_ROOT "crate.asset\"");
	REQUIRE(Rename("crate.asset", "Crate"));
	CHECK(Read("a.asset") == "\"" TESTS_FILES_ROOT "Crate.asset\"");
	asset_registry->assets[0].path = renamed.path;
	REQUIRE(Rename("Crate.asset", "a/b:c"));
	CHECK(Read("a_b_c.asset") == "me");
}

TEST_CASE_FIXTURE(tests_files_t, "a copy beside it, with a free name; nobody uses it")
{
	Add(AssetType_Texture, "crate.asset", "me");
	Add(AssetType_Level, "l.level", "\"" TESTS_FILES_ROOT "crate.asset\"");
	char *reason = 0;
	CHECK(TestsText(NameText(AssetFilesDuplicate(TestsSharedData(), Path("crate.asset"), &reason))) == TESTS_FILES_ROOT "crate_2.asset");
	CHECK(TestsText(NameText(AssetFilesDuplicate(TestsSharedData(), Path("crate.asset"), &reason))) == TESTS_FILES_ROOT "crate_3.asset");
	CHECK(TestsText(NameText(AssetFilesDuplicate(TestsSharedData(), Path("l.level"), &reason))) == TESTS_FILES_ROOT "l_2.level");
	CHECK(Read("crate_2.asset") == "me");
	CHECK(NameIsNone(AssetFilesDuplicate(TestsSharedData(), Path("gone.asset"), &reason)));
	CHECK(TestsText(reason) == "it is not there any more");
}

TEST_CASE_FIXTURE(tests_files_t, "deleted: to the trash if nobody uses it, and back")
{
	Add(AssetType_Texture, "crate.asset", "me");
	Add(AssetType_Actor, "a.asset", "\"" TESTS_FILES_ROOT "crate.asset\"");
	Write("engine.config", "start_level \"l.level\"");
	Add(AssetType_Level, "l.level", "");
	char reason[ASSET_FILES_REASON_MAX];
	CHECK(NameIsNone(AssetFilesDelete(TestsSharedData(), (char*)TESTS_FILES_ROOT, Path("crate.asset"), reason)));
	CHECK(TestsText(reason) == "a.asset uses it");
	CHECK(Read("crate.asset") == "me");
	CHECK(NameIsNone(AssetFilesDelete(TestsSharedData(), (char*)TESTS_FILES_ROOT, Path("l.level"), reason)));
	CHECK(TestsText(reason) == "engine.config uses it");
	CHECK_FALSE(PlatformFileExists((char*)TESTS_FILES_ROOT ".trash"));

	// Nobody uses it now. The scan does not see the trash.
	Write("a.asset", "");
	name_t trash = AssetFilesDelete(TestsSharedData(), (char*)TESTS_FILES_ROOT, Path("crate.asset"), reason);
	CHECK(TestsText(NameText(trash)) == TESTS_FILES_ROOT ".trash/crate.asset");
	CHECK(Read("crate.asset") == "(none)");

	// Another one with its name: it does not go over the first, and that one cannot go back meanwhile.
	Write("crate.asset", "second");
	CHECK_FALSE(AssetFilesPutBack(trash, Path("crate.asset"), reason));
	name_t second = AssetFilesDelete(TestsSharedData(), (char*)TESTS_FILES_ROOT, Path("crate.asset"), reason);
	CHECK(TestsText(NameText(second)) == TESTS_FILES_ROOT ".trash/crate.asset~2");
	REQUIRE(AssetFilesPutBack(trash, Path("crate.asset"), reason));
	CHECK(Read("crate.asset") == "me");
	CHECK_FALSE(AssetFilesPutBack(trash, Path("b.asset"), reason)); // it is not there any more
	PlatformDeleteFile(NameText(second));
	TestsRemoveDirectory((char*)TESTS_FILES_ROOT ".trash");
}

TEST_CASE_FIXTURE(tests_files_t, "the trash is no assets: neither the scan nor the import see it")
{
	PlatformCreateDirectory((char*)TESTS_FILES_ROOT ".trash");
	Write(".trash/old.level", "");
	Write("new.level", "");
	REQUIRE(AssetRegistryScan(asset_registry, (char*)TESTS_FILES_ROOT, TestsSharedData()));
	CHECK_EQ(asset_registry->count, 1u);
	PlatformDeleteFile(NameText(Path(".trash/old.level")));
	TestsRemoveDirectory((char*)TESTS_FILES_ROOT ".trash");
}

TEST_SUITE_END();

#endif // WITH_EDITOR
