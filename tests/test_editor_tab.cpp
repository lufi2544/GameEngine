/* editor_tab.h: which editor each class of asset has, and the tabs without windows of the system: opened, once each, in order, closed, their
 * memory used again, and what they edit kept as text for a game with other types. The Data Asset is the Notes of
 * test_data_asset_inspector.cpp. No GPU. */
#if WITH_EDITOR

TEST_SUITE_BEGIN("editor_tab");

struct tests_editor_tabs_t : tests_data_asset_inspector_t
{
	editor_tabs_t *editor_tabs;
	asset_t *notes;

	tests_editor_tabs_t()
	{
		static editor_tabs_t static_tabs;
		static u8 *memory_data = (u8*)push_size(&g_memory.permanent, EDITOR_TABS_MEMORY + Kilobyte(64));
		arena_t memory = {};
		memory.data = memory_data;
		memory.size = EDITOR_TABS_MEMORY + Kilobyte(64);
		editor_tabs = &static_tabs;
		REQUIRE(EditorTabsInit(editor_tabs, &memory));
		notes = AssetRegistryFind(asset_registry, NameFromText(TestsLevelStrings(), (char*)TESTS_DATA_ASSET_INSPECTOR_FILE));
		REQUIRE(notes);
	}

	editor_tab_t *OpenNotes()
	{
		char *reason = 0;
		REQUIRE(EditorTabsOpen(editor_tabs, g_tests_engine, notes, &reason));
		editor_tab_t *tab = EditorTabsFind(editor_tabs, notes->path);
		REQUIRE(tab);
		return tab;
	}

	tests_notes_asset_t *Notes(editor_tab_t *tab)
	{
		return (tests_notes_asset_t*)((data_asset_inspector_t*)tab->state)->working;
	}
};

TEST_CASE_FIXTURE(tests_editor_tabs_t, "each class has its editor; what the game declares, the Data Asset's")
{
	CHECK_EQ(EditorTabKindOfAsset(AssetType_Actor), (u32)EditorTab_Actor);
	CHECK_EQ(EditorTabKindOfAsset(AssetType_Mesh), (u32)EditorTab_Mesh);
	CHECK_EQ(EditorTabKindOfAsset(AssetType_Texture), (u32)EditorTab_Texture);
	CHECK_EQ(EditorTabKindOfAsset(AssetType_Animation), (u32)EditorTab_Animation);
	CHECK_EQ(EditorTabKindOfAsset(AssetType_Widget), (u32)EditorTab_Widget);
	CHECK_EQ(EditorTabKindOfAsset(AssetType_AddonShape), (u32)EditorTab_None);
	CHECK_EQ(EditorTabKindOfAsset(TESTS_GAME_ASSET_TYPE), (u32)EditorTab_DataAsset);
}

TEST_CASE_FIXTURE(tests_editor_tabs_t, "a tab opens in front, in its place, and closed leaves the one on its left")
{
	editor_tab_t *tab = OpenNotes();
	u32 tab_idx = (u32)(tab - editor_tabs->tabs);
	CHECK_EQ(editor_tabs->windows[WINDOW_MAIN].active, tab_idx);
	{
		SCRATCH_ARENA(&g_memory.transient);
		u32 count = 0;
		u32 *tabs = EditorTabsOfWindow(temp_arena, editor_tabs, WINDOW_MAIN, &count);
		REQUIRE(count == 2);
		CHECK_EQ(tabs[0], (u32)EDITOR_TAB_LEVEL);
		CHECK_EQ(tabs[1], tab_idx);
	}

	EditorTabsClose(editor_tabs, tab_idx);
	CHECK(EditorTabsFind(editor_tabs, notes->path) == nullptr);
	CHECK_EQ(editor_tabs->windows[WINDOW_MAIN].active, (u32)EDITOR_TAB_LEVEL);
	EditorTabsClose(editor_tabs, EDITOR_TAB_LEVEL); // the level's never closes
	CHECK_EQ(editor_tabs->tabs[EDITOR_TAB_LEVEL].kind, (u32)EditorTab_Level);
}

TEST_CASE_FIXTURE(tests_editor_tabs_t, "a closed tab's memory waits for the render thread, and is whole for the next one")
{
	for(u32 round = 0;
		round < 5;
		++round)
	{
		editor_tab_t *tab = OpenNotes();
		CHECK_EQ(tab, &editor_tabs->tabs[1]);
		EditorTabsClose(editor_tabs, 1);
		CHECK_EQ(tab->closing_frames, (u32)EDITOR_TAB_CLOSE_FRAMES);

		// Before those frames it is another one's place.
		CHECK_EQ(OpenNotes(), &editor_tabs->tabs[2]);
		EditorTabsClose(editor_tabs, 2);
		tab->closing_frames = 0;
		editor_tabs->tabs[2].closing_frames = 0;
	}
}

TEST_CASE_FIXTURE(tests_editor_tabs_t, "with every tab taken, another one is not opened and says why")
{
	for(u32 idx = 0;
		idx < EDITOR_TABS_MAX;
		++idx)
	{
		OpenNotes();
	}
	char *reason = 0;
	CHECK_FALSE(EditorTabsOpen(editor_tabs, g_tests_engine, notes, &reason));
	CHECK(reason != nullptr);
	for(u32 idx = 0;
		idx < EDITOR_TABS_MAX;
		++idx)
	{
		EditorTabsClose(editor_tabs, 1 + idx);
	}
}

TEST_CASE_FIXTURE(tests_editor_tabs_t, "what is edited goes through text to the game's new types, still not saved")
{
	editor_tab_t *tab = OpenNotes();
	CHECK_FALSE(EditorTabsAnyDirty(editor_tabs));
	REQUIRE(DataAssetInspectorAdd((data_asset_inspector_t*)tab->state, 1));
	Notes(tab)->level = 8;
	((data_asset_inspector_t*)tab->state)->history.saved = -1;
	CHECK(EditorTabsAnyDirty(editor_tabs));

	SCRATCH_ARENA(&g_memory.transient);
	buffer_t *texts = EditorTabsWriteTexts(temp_arena, editor_tabs);
	EditorTabsReadTexts(editor_tabs, g_tests_engine, texts);
	REQUIRE(EditorTabsFind(editor_tabs, notes->path) == tab);
	CHECK(Notes(tab)->level == 8);
	CHECK(TestsText(NameText(Notes(tab)->notes[1].text)) == "second");
	CHECK(EditorTabsAnyDirty(editor_tabs));
	EditorTabsClose(editor_tabs, 1);
}

TEST_CASE_FIXTURE(tests_editor_tabs_t, "an actor type opens in a world of its own")
{
	char *path = (char*)TESTS_DATA_ASSET_INSPECTOR_ROOT "/tab_actor.asset";
	level_actor_desc_t desc = {};
	desc.transform = TransformIdentity();
	desc.transform.position.y = 0.5f;
	REQUIRE(ActorAssetSave(path, &desc));
	asset_t asset = {};
	asset.type = AssetType_Actor;
	asset.path = NameFromText(TestsLevelStrings(), path);
	char *reason = 0;
	REQUIRE(EditorTabsOpen(editor_tabs, g_tests_engine, &asset, &reason));
	editor_tab_t *tab = EditorTabsFind(editor_tabs, asset.path);
	REQUIRE(tab);
	REQUIRE(tab->world);
	CHECK_EQ(ActorManagerLiveCount(tab->world), 1u);
	EditorTabsClose(editor_tabs, 1);
	PlatformDeleteFile(path);
}

TEST_CASE("a UI whose mouse and keys are elsewhere keeps both from the scene")
{
	tests_ui_t window;
	window.input.b_mouse_elsewhere = true;
	window.input.b_keyboard_elsewhere = true;
	UIDrawClear(&g_tests_ui_draw);
	UIBeginFrame(&window.ui, &window.input, &g_tests_ui_draw);
	CHECK(UIWantsMouse(&window.ui));
	CHECK(UIWantsKeyboard(&window.ui));
	UIEndFrame(&window.ui);
}

TEST_SUITE_END();

#endif // WITH_EDITOR
