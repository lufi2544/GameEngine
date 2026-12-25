/* The browser's data, without UI (editor_browser.h): its folders, what a search and the filters find, and the new assets. */

#if WITH_EDITOR

TEST_SUITE_BEGIN("editor_browser");

struct tests_browser_t : tests_editor_fixture_t
{
	editor_browser_t browser = {};

	tests_browser_t()
	{
		asset_registry = TestsAssets({ { AssetType_Actor, "../data/actors/kira.asset" },
		                       { AssetType_Mesh, "../data/meshes/city/house.asset" },
		                       { AssetType_Mesh, "../data/meshes/crate.asset" },
		                       { AssetType_Mesh, "../data/meshes_old/crate.asset" },
		                       { AssetType_Texture, "../data/textures/Kira_walk.asset" } });
		browser.folder = NameFromText(TestsLevelStrings(), (char*)"../data");
	}

	// The paths of these names, with a space between them.
	string_t Folders()
	{
		SCRATCH_ARENA(&g_memory.transient);
		u32 count = 0;
		name_t *folders = EditorBrowserFolders(temp_arena, asset_registry, TestsLevelStrings(), &count);
		string_t found = TestsFormat("");
		for(u32 idx = 0;
			idx < count;
			++idx)
		{
			found = TestsFormat("%s%s ", found.to_cstr(), NameText(folders[idx]));
		}
		return found;
	}

	string_t Find()
	{
		SCRATCH_ARENA(&g_memory.transient);
		u32 folder_count = 0;
		name_t *folders = EditorBrowserFolders(temp_arena, asset_registry, TestsLevelStrings(), &folder_count);
		u32 count = 0;
		editor_browser_item_t *items = EditorBrowserFind(temp_arena, &browser, asset_registry, folders, folder_count, &count);
		string_t found = TestsFormat("");
		for(u32 idx = 0;
			idx < count;
			++idx)
		{
			CHECK_EQ(items[idx].asset != nullptr, TestsText(NameText(items[idx].path)).to_cstr()[NameSize(items[idx].path) - 1] == 't');
			found = TestsFormat("%s%s ", found.to_cstr(), NameText(items[idx].path));
		}
		return found;
	}

	string_t Search(const char *text)
	{
		text_format(browser.search, sizeof(browser.search), "%s", text);
		return Find();
	}
};

TEST_CASE_FIXTURE(tests_browser_t, "folders: the ones with assets and the ones they are in, each before what is inside it")
{
	CHECK(Folders() == "../data ../data/actors ../data/meshes ../data/meshes/city ../data/meshes_old ../data/textures ");
}

TEST_CASE_FIXTURE(tests_browser_t, "an open folder shows its folders and then its assets, not what is deeper")
{
	CHECK(Find() == "../data/actors ../data/meshes ../data/meshes_old ../data/textures ");
	browser.folder = NameFromText(TestsLevelStrings(), (char*)"../data/meshes");
	CHECK(Find() == "../data/meshes/city ../data/meshes/crate.asset ");
}

TEST_CASE_FIXTURE(tests_browser_t, "search: every word somewhere in the name, without case, from the open folder down")
{
	CHECK(Search("kira") == "../data/actors/kira.asset ../data/textures/Kira_walk.asset ");
	CHECK(Search("WALK  kira") == "../data/textures/Kira_walk.asset ");
	CHECK(Search("kira crate") == "");
	CHECK(Search("crate") == "../data/meshes/crate.asset ../data/meshes_old/crate.asset ");
	browser.folder = NameFromText(TestsLevelStrings(), (char*)"../data/meshes");
	CHECK(Search("crate") == "../data/meshes/crate.asset "); // "meshes_old" is not inside "meshes"
	CHECK(Search("   ") == "../data/meshes/city/house.asset ../data/meshes/crate.asset ");
}

TEST_CASE_FIXTURE(tests_browser_t, "filters: several classes at once, with the search too; cleared, everything again")
{
	browser.b_types[EditorBrowserTypeSlot(AssetType_Texture)] = true;
	CHECK(EditorBrowserIsFiltering(&browser));
	CHECK(Find() == "../data/textures/Kira_walk.asset ");
	browser.b_types[EditorBrowserTypeSlot(AssetType_Actor)] = true;
	CHECK(Find() == "../data/actors/kira.asset ../data/textures/Kira_walk.asset ");
	CHECK(Search("walk") == "../data/textures/Kira_walk.asset ");
	EditorBrowserClearFilters(&browser);
	CHECK_FALSE(EditorBrowserIsFiltering(&browser));
	CHECK(Find() == "../data/actors ../data/meshes ../data/meshes_old ../data/textures ");
}

TEST_CASE_FIXTURE(tests_browser_t, "the button of a class: only that one; the same again, all; with Ctrl, one more or one less")
{
	EditorBrowserPickType(&browser, AssetType_Texture, false);
	CHECK(Find() == "../data/textures/Kira_walk.asset ");
	EditorBrowserPickType(&browser, AssetType_Actor, false); // in its place
	CHECK(Find() == "../data/actors/kira.asset ");
	EditorBrowserPickType(&browser, AssetType_Texture, true);
	CHECK(Find() == "../data/actors/kira.asset ../data/textures/Kira_walk.asset ");
	EditorBrowserPickType(&browser, AssetType_Texture, false); // of the two, this one stays
	CHECK(Find() == "../data/textures/Kira_walk.asset ");
	EditorBrowserPickType(&browser, AssetType_Texture, false);
	CHECK_FALSE(EditorBrowserIsFiltering(&browser));
	EditorBrowserPickType(&browser, AssetType_Actor, true);
	EditorBrowserPickType(&browser, AssetType_Actor, true);
	CHECK_FALSE(EditorBrowserIsFiltering(&browser));

	// What is searched stays.
	CHECK(Search("kira") == "../data/actors/kira.asset ../data/textures/Kira_walk.asset ");
	EditorBrowserPickType(&browser, AssetType_Actor, false);
	CHECK(Find() == "../data/actors/kira.asset ");
}

TEST_CASE_FIXTURE(tests_browser_t, "whose a blueprint is: of a Data Asset, by the events of its file, read again when it is written")
{
	tests_asset_event_t asset_event;
	char *path = (char*)"engine_tests_owner.tmp";
	asset_t asset = {};
	asset.type = AssetType_Blueprint;
	asset.path = NameFromText(TestsLevelStrings(), path);
	engine_shared_data_t *shared_data = TestsSharedData();

	TestsWriteTextFile(path, "version 1\nasset Blueprint { nodes { { id 1 function \"OnBegin\" } } }");
	CHECK_FALSE(EditorBrowserBlueprintOwner(&browser, shared_data, &asset, 1));

	// Written since: another time than the one it was read with.
	TestsWriteTextFile(path, "version 1\nasset Blueprint { nodes { { id 1 function \"TestsOnAsset\" } } }");
	browser.blueprints[0].write_time = 0;
	asset_type_desc_t *owner = EditorBrowserBlueprintOwner(&browser, shared_data, &asset, 2);
	REQUIRE(owner);
	CHECK(TestsText(owner->file_name) == "InputAction");
	CHECK(NameIsNone(browser.blueprints[1].path)); // the same place

	// One that cannot be read is nobody's; and what is not a blueprint is not even read.
	TestsWriteTextFile(path, "broken");
	browser.blueprints[0].write_time = 0;
	CHECK_FALSE(EditorBrowserBlueprintOwner(&browser, shared_data, &asset, 3));
	asset.type = AssetType_Mesh;
	CHECK_FALSE(EditorBrowserBlueprintOwner(&browser, shared_data, &asset, 4));
	PlatformDeleteFile(path);
}

TEST_CASE("new assets: each class is made valid, in that folder, and never over another")
{
	TestsInitEngineMemory();
	engine_shared_data_t *shared_data = TestsSharedData();
	char *folder = (char*)"../bin/tests_browser_new";
	u32 types[] = { AssetType_Actor, AssetType_Animation, AssetType_Widget, AssetType_Level };
	for(u32 idx = 0;
		idx < ArrayCount(types);
		++idx)
	{
		char *reason = 0;
		name_t first = EditorBrowserNewAsset(shared_data, folder, (char*)"thing", types[idx], &reason);
		name_t second = EditorBrowserNewAsset(shared_data, folder, (char*)"thing", types[idx], &reason);
		REQUIRE(!NameIsNone(first));
		REQUIRE(!NameIsNone(second));
		CHECK_FALSE(NameEquals(first, second));

		// What was written can be read as what it is.
		SCRATCH_ARENA(&g_memory.transient);
		char error[SERIALIZER_ERROR_MAX];
		char *path = NameText(first);
		b32 b_read = false;
		switch(types[idx])
		{
			case AssetType_Actor:     { b_read = ActorAssetLoad(shared_data, path, push_struct_zeroed(temp_arena, level_actor_desc_t), error); } break;
			case AssetType_Animation: { b_read = AnimationAssetLoad(shared_data, path, push_struct_zeroed(temp_arena, animation_t), error); } break;
			case AssetType_Widget:    { b_read = WidgetAssetLoad(shared_data, path, push_struct_zeroed(temp_arena, widget_asset_t), error); } break;
			case AssetType_Level:
			{
				level_desc_t *level = LevelDescCreate(temp_arena, 1);
				b_read = LevelFileLoad(temp_arena, path, SUBSYSTEM(shared_data, StringTable), level, error);
			} break;
		}
		CHECK(b_read);
		PlatformDeleteFile(NameText(first));
		PlatformDeleteFile(NameText(second));
	}
	char *reason = 0;
	CHECK(NameIsNone(EditorBrowserNewAsset(shared_data, folder, (char*)"", AssetType_Actor, &reason)));
	CHECK(reason != nullptr);
	CHECK(NameIsNone(EditorBrowserNewAsset(shared_data, folder, (char*)"thing", AssetType_Mesh, &reason))); // it comes from an .obj
}

TEST_SUITE_END();

#endif // WITH_EDITOR
