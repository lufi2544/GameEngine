/* asset_references.h: which asset uses which, out of what their files say. */

#if WITH_EDITOR

TEST_SUITE_BEGIN("asset_references");

#define TESTS_REFERENCES_ROOT "engine_tests_references.tmp"

struct tests_references_t
{
	asset_registry_t *asset_registry;
	asset_references_t *asset_references;

	tests_references_t()
	{
		static asset_registry_t static_registry; // big: not on the stack
		static asset_references_t static_references;
		TestsInitEngineMemory();
		asset_registry = &static_registry;
		asset_references = &static_references;
		AssetRegistryInit(asset_registry, 0, 0);
		*asset_references = {};
		PlatformCreateDirectory(TESTS_REFERENCES_ROOT);
	}

	~tests_references_t()
	{
		for(u32 idx = 0;
			idx < asset_registry->count;
			++idx)
		{
			if(TestsContains(NameText(asset_registry->assets[idx].path), (char*)TESTS_REFERENCES_ROOT))
			{
				PlatformDeleteFile(NameText(asset_registry->assets[idx].path));
			}
		}
		TestsRemoveDirectory((char*)TESTS_REFERENCES_ROOT);
	}

	name_t Path(const char *file)
	{
		return NameFromText(TestsLevelStrings(), TestsFormat(TESTS_REFERENCES_ROOT "/%s", file).to_cstr());
	}

	// A file in the registry, whatever it says: only its text counts.
	void Add(u32 type, const char *file, const char *text)
	{
		asset_t *asset = &asset_registry->assets[asset_registry->count++];
		*asset = {};
		asset->type = type;
		asset->path = Path(file);
		asset->name = NameText(asset->path) + cstr_size((char*)TESTS_REFERENCES_ROOT "/");
		TestsWriteTextFile(NameText(asset->path), (char*)text);
	}

	void Build()
	{
		u64 used = g_memory.transient.used;
		AssetReferencesBegin(asset_references, asset_registry);
		while(!AssetReferencesStep(asset_references, asset_registry, TestsSharedData(), 0.0)) // a file each time
		{
		}
		CHECK_EQ(g_memory.transient.used, used);
	}

	// "from>to*count " of each one.
	string_t List(const char *file, b32 b_used_by)
	{
		SCRATCH_ARENA(&g_memory.transient);
		u32 count = 0;
		asset_reference_t *found = b_used_by ? AssetReferencesUsedBy(temp_arena, asset_references, Path(file), &count) :
		                                       AssetReferencesUses(temp_arena, asset_references, Path(file), &count);
		string_t text = TestsFormat("");
		u32 root = cstr_size((char*)TESTS_REFERENCES_ROOT "/");
		for(u32 idx = 0;
			idx < count;
			++idx)
		{
			text = TestsFormat("%s%s>%s*%u%s ", text.to_cstr(), NameText(found[idx].from) + root, NameText(found[idx].to) + root, found[idx].count,
			                   found[idx].b_by_name ? "n" : "");
		}
		return text;
	}
};

TEST_CASE_FIXTURE(tests_references_t, "what a file says between quotes is what it uses, wherever it is: once each, with how many times")
{
	Add(AssetType_Actor, "a.asset", "component X { mesh \"" TESTS_REFERENCES_ROOT "/m.asset\" list { \"" TESTS_REFERENCES_ROOT "/t.asset\" \""
	    TESTS_REFERENCES_ROOT "/m.asset\" } } # \"" TESTS_REFERENCES_ROOT "/l.level\"\n name \"m.asset\" text \"\"");
	Add(AssetType_Mesh, "m.asset", "x \"" TESTS_REFERENCES_ROOT "/t.asset\"");
	Add(AssetType_Texture, "t.asset", "");
	Add(AssetType_Level, "l.level", "actor { type \"" TESTS_REFERENCES_ROOT "/a.asset\" }");
	Build();
	CHECK(List("a.asset", false) == "a.asset>m.asset*2 a.asset>t.asset*1 "); // not the comment, nor a file name alone
	CHECK(List("t.asset", true) == "a.asset>t.asset*1 m.asset>t.asset*1 ");
	CHECK(List("a.asset", true) == "l.level>a.asset*1 ");
	CHECK(List("t.asset", false) == "");
	CHECK(List("l.level", true) == "");
	CHECK_EQ(asset_references->count, 4u);
	CHECK_EQ(asset_references->broken_count, 0u);

	// Again: only the one that changed is read.
	Build();
	CHECK_EQ(asset_references->read_count, 0u);
	PlatformSleep(20); // another time of writing
	TestsWriteTextFile(NameText(Path("a.asset")), (char*)"");
	Build();
	CHECK(List("a.asset", false) == "");
	CHECK_EQ(asset_references->count, 2u);
	CHECK_EQ(asset_references->read_count, 1u);
}

TEST_CASE_FIXTURE(tests_references_t, "a level is used by its name too; an asset does not use itself, and two can use each other")
{
	Add(AssetType_Mesh, "drain.asset", "");
	Add(AssetType_Level, "drain.level", "name \"drain\" door { level \"market\" } door { level \"mark\" }");
	Add(AssetType_Level, "market.level", "door { level \"drain\" } other \"" TESTS_REFERENCES_ROOT "/drain.level\" me \"" TESTS_REFERENCES_ROOT "/market.level\"");
	Build();
	CHECK(List("drain.level", false) == "drain.level>market.level*1n ");
	CHECK(List("market.level", false) == "market.level>drain.level*2 "); // by its path once: that is what counts
	CHECK(List("drain.asset", true) == "");
}

TEST_CASE_FIXTURE(tests_references_t, "broken: something of the project that is not there; what is not an asset but exists is fine")
{
	Add(AssetType_Actor, "a.asset", "a \"../data/nobody/none.asset\" b \"../data/nobody/none.asset\" c \"../data/engine.config\" d \"../other/x.asset\"");
	Build();
	REQUIRE_EQ(asset_references->broken_count, 1u);
	CHECK(TestsText(NameText(asset_references->broken[0].to)) == "../data/nobody/none.asset");
	CHECK(NameEquals(asset_references->broken[0].from, Path("a.asset")));
	CHECK_EQ(asset_references->broken[0].count, 2u);
	CHECK_EQ(asset_references->count, 0u);
}

TEST_CASE_FIXTURE(tests_references_t, "what an asset uses is known by reading only its file; who uses it, when the pass is over")
{
	Add(AssetType_Level, "l.level", "\"" TESTS_REFERENCES_ROOT "/t.asset\"");
	Add(AssetType_Mesh, "m.asset", "\"" TESTS_REFERENCES_ROOT "/t.asset\"");
	Add(AssetType_Texture, "t.asset", "");
	AssetReferencesBegin(asset_references, asset_registry);
	AssetReferencesReadFile(asset_references, asset_registry, TestsSharedData(), Path("m.asset"));
	CHECK_EQ(asset_references->read_count, 1u);
	CHECK(List("m.asset", false) == "m.asset>t.asset*1 ");
	CHECK(List("t.asset", true) == "m.asset>t.asset*1 ");
	while(!AssetReferencesStep(asset_references, asset_registry, TestsSharedData(), 0.0))
	{
	}
	CHECK_EQ(asset_references->read_count, 3u); // it was not read twice
	CHECK(List("t.asset", true) == "m.asset>t.asset*1 l.level>t.asset*1 ");
}

TEST_CASE_FIXTURE(tests_references_t, "an asset that goes or comes: only the ones that say it are read again")
{
	Add(AssetType_Level, "l.level", "\"" TESTS_REFERENCES_ROOT "/t.asset\" level \"new\"");
	Add(AssetType_Mesh, "m.asset", "");
	Add(AssetType_Texture, "t.asset", "");
	Build();
	CHECK(List("t.asset", true) == "l.level>t.asset*1 ");
	asset_t gone = asset_registry->assets[2];
	asset_registry->count = 2;
	Build();
	CHECK_EQ(asset_references->read_count, 1u);
	CHECK_EQ(asset_references->count, 0u);

	// A level: any of them may have said its name.
	asset_registry->assets[asset_registry->count++] = gone;
	Add(AssetType_Level, "new.level", "");
	Build();
	CHECK(List("l.level", false) == "l.level>t.asset*1 l.level>new.level*1n ");
}

TEST_CASE_FIXTURE(tests_references_t, "with no room for more it is said, and what fit stays")
{
	string_t text = TestsFormat("");
	for(u32 idx = 0;
		idx < ASSET_REFERENCES_BROKEN_MAX + 1;
		++idx)
	{
		text = TestsFormat("%s \"../data/nobody/%u\"", text.to_cstr(), idx);
	}
	Add(AssetType_Actor, "a.asset", text.to_cstr());
	Build();
	CHECK(asset_references->b_full);
	CHECK_EQ(asset_references->broken_count, (u32)ASSET_REFERENCES_BROKEN_MAX);
}

/* The tab's trees (editor_references.h), without its UI. */
struct tests_references_tab_t : tests_references_t
{
	tests_subsystem_scope_t registry_scope;
	editor_references_t *tab;

	tests_references_tab_t() : registry_scope(Subsystem_AssetRegistry, asset_registry)
	{
		static editor_references_t static_tab;
		tab = &static_tab;
		bytes_set(tab, 0, sizeof(*tab));
		tab->shared_data = TestsSharedData();

		// A level with an actor and a texture; the actor with the texture and a mesh, that has the texture; and two levels in a ring.
		Add(AssetType_Actor, "a.asset", "\"" TESTS_REFERENCES_ROOT "/t.asset\" \"" TESTS_REFERENCES_ROOT "/m.asset\"");
		Add(AssetType_Mesh, "m.asset", "\"" TESTS_REFERENCES_ROOT "/t.asset\"");
		Add(AssetType_Texture, "t.asset", "");
		Add(AssetType_Level, "l.level", "\"" TESTS_REFERENCES_ROOT "/t.asset\" \"" TESTS_REFERENCES_ROOT "/a.asset\" \"other\"");
		Add(AssetType_Level, "other.level", "\"l\"");
		Build();
		tab->asset_references = *asset_references;
	}

	// The lines: their depth, their name, + if they unfold, - unfolded, * if they are above.
	string_t Rows(b32 b_used_by)
	{
		SCRATCH_ARENA(&g_memory.transient);
		u32 count = 0;
		editor_references_row_t *rows = EditorReferencesRows(temp_arena, tab, b_used_by, &count);
		string_t text = TestsFormat("");
		for(u32 idx = 0;
			idx < count;
			++idx)
		{
			text = TestsFormat("%s%u%s%s ", text.to_cstr(), rows[idx].depth, EditorFileName(NameText(rows[idx].asset)),
			                   rows[idx].b_open ? "-" : rows[idx].b_more ? "+" : rows[idx].b_again ? "*" : "");
		}
		return text;
	}

	void Toggle(b32 b_used_by, u32 row)
	{
		SCRATCH_ARENA(&g_memory.transient);
		u32 count = 0;
		editor_references_row_t *rows = EditorReferencesRows(temp_arena, tab, b_used_by, &count);
		REQUIRE(row < count);
		EditorReferencesToggle(tab, rows[row].key);
	}
};

TEST_CASE_FIXTURE(tests_references_tab_t, "the trees: by class, unfolded line by line, and what is above in its branch does not unfold again")
{
	EditorReferencesShow(tab, Path("l.level"));
	CHECK(Rows(false) == "0a.asset+ 0t.asset 0other.level+ ");
	CHECK(Rows(true) == "0other.level+ ");
	Toggle(false, 0);
	CHECK(Rows(false) == "0a.asset- 1m.asset+ 1t.asset 0t.asset 0other.level+ ");
	Toggle(false, 1);
	Toggle(false, 5);
	CHECK(Rows(false) == "0a.asset- 1m.asset- 2t.asset 1t.asset 0t.asset 0other.level- 1l.level* ");
	CHECK(Rows(true) == "0other.level+ "); // each side its own
	Toggle(false, 0);
	CHECK(Rows(false) == "0a.asset+ 0t.asset 0other.level- 1l.level* ");
}

TEST_CASE_FIXTURE(tests_references_tab_t, "another one in the middle, and back; the same one again is nothing")
{
	EditorReferencesShow(tab, Path("l.level"));
	EditorReferencesShow(tab, Path("l.level"));
	CHECK_EQ(tab->back_count, 0u);
	Toggle(false, 0);
	EditorReferencesShow(tab, Path("t.asset"));
	CHECK(Rows(true) == "0a.asset+ 0m.asset+ 0l.level+ ");
	CHECK(Rows(false) == "");
	EditorReferencesBack(tab);
	CHECK(NameEquals(tab->center, Path("l.level")));
	EditorReferencesBack(tab);
	CHECK(NameEquals(tab->center, Path("l.level")));

	// More than there is room for: the oldest are forgotten.
	for(u32 idx = 0;
		idx < EDITOR_REFERENCES_BACK_MAX + 3;
		++idx)
	{
		EditorReferencesShow(tab, Path((idx & 1) ? "a.asset" : "m.asset"));
	}
	CHECK_EQ(tab->back_count, (u32)EDITOR_REFERENCES_BACK_MAX);
}

TEST_CASE_FIXTURE(tests_references_tab_t, "all of a class, however deep, once each")
{
	EditorReferencesShow(tab, Path("other.level"));
	tab->show_type = AssetType_Texture;
	CHECK(Rows(false) == "0t.asset ");
	tab->show_type = AssetType_Mesh;
	CHECK(Rows(false) == "0m.asset ");
	EditorReferencesShow(tab, Path("t.asset"));
	tab->show_type = AssetType_Level;
	CHECK(Rows(true) == "0l.level 0other.level ");
	CHECK(Rows(false) == "");
}

TEST_CASE_FIXTURE(tests_references_t, "the project: nothing uses what does not exist")
{
	REQUIRE(AssetRegistryScan(asset_registry, (char*)"../data", TestsSharedData()));
	Build();
	CHECK_FALSE(asset_references->b_full);
	CHECK(asset_references->count > 300);
	for(u32 idx = 0;
		idx < asset_references->broken_count;
		++idx)
	{
		FAIL_CHECK(TestsFormat("%s uses %s, that does not exist", NameText(asset_references->broken[idx].from), NameText(asset_references->broken[idx].to)).to_cstr());
	}
}

TEST_SUITE_END();

#endif // WITH_EDITOR
