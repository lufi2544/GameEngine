/* editor.h: the editor logic, with the mouse, the keys and the renderer's pick answers simulated. No GPU: the
 * test says "the ID buffer answered X for frame N" the way RendererGetPickResult would. The actors have no
 * components, so moving them sends no render commands. Only in the editor build: engine_tests is built with it. */

#if WITH_EDITOR

TEST_SUITE_BEGIN("editor");

#define TESTS_EDITOR_WIDTH  1280
#define TESTS_EDITOR_HEIGHT 720

// The editor's Inspector in a test: the UI and its draw list. Given to the fixture (editor_ui), every Update builds
// the UI before EditorUpdate, as EditorRunFrame does.
struct tests_editor_ui_t
{
	tests_ui_t resources;
	ui_draw_list_t *draw; // big: not on the stack

	tests_editor_ui_t(editor_t *editor)
	{
		editor->ui = resources.ui;
		editor->b_ui_ready = true;
		static ui_draw_list_t static_draw;
		draw = &static_draw;
		UIDrawClear(draw);
	}

	void Build(editor_t *editor, editor_frame_t *frame)
	{
		UIDrawClear(draw);
		EditorBuildUI(editor, frame, draw, &resources.font);
	}
};

static void
TestsEditorPixelOf(camera_t *camera, vec3_t point, s32 *x, s32 *y); // further down, with the gizmo tests

struct tests_asset_t
{
	u32 type; // enum_asset_type
	const char *path;
};

struct tests_editor_fixture_t
{
	arena_t actors_sandbox_before; // ActorManagerInit takes memory from the actors sandbox: given back at the end
	actor_manager_t actor_manager;
	lighting_t lighting;
	name_t game_mode; // the level's: NAME_NONE = the game's default
	camera_t camera;
	editor_t editor;
	editor_frame_t frame;
	u32 frame_number;

	actor_t *first;
	actor_t *second;
	actor_t *third;

	// The latest pick answer the "renderer" gives.
	b32 b_answer;
	u32 answer_id;
	u32 answer_frame;

	tests_editor_ui_t *editor_ui; // 0: no UI, as before the Inspector
	asset_registry_t *asset_registry;
	tests_assets_scope_t assets_scope; // own g_assets and asset manager (test_actors.cpp), put back at the end
	string_table_t *string_table;      // frame.strings (0: strings in the Inspector are not editable)
	b32 b_game_reloaded;          // frame.b_game_reloaded: new game code came in
	b32 b_game_building;          // frame.b_game_building: what the engine says

	tests_editor_fixture_t()
	{
		TestsInitEngineMemory();
		actors_sandbox_before = *EngineRequestMemory(enum_memory_sandbox_actor_manager);
		ActorManagerInit(&actor_manager, EngineRequestMemory(enum_memory_sandbox_actor_manager), &g_engine->shared_data);
		first = TestsEditorActor(0.0f, 0.0f, 0.0f);
		second = TestsEditorActor(3.0f, 0.0f, 1.0f);
		third = TestsEditorActor(-2.0f, 1.0f, 4.0f);

		lighting = LightingDefault();
		game_mode = NAME_NONE;
		CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
		static level_desc_t *snapshot = TestsNewLevel(); // big: not on the stack
		static editor_command_t history[EDITOR_UNDO_MAX];
		EditorStateInit(&editor, snapshot, history);
		frame_number = 0;
		b_answer = false;
		answer_id = 0;
		answer_frame = 0;
		editor_ui = 0;
		string_table = 0;
		asset_registry = 0;
		b_game_reloaded = false;
		b_game_building = false;

		InputReleaseAll();
		InputBeginFrame();
		SetMousePosition(0, 0);
	}

	~tests_editor_fixture_t()
	{
		InputReleaseAll();
		InputBeginFrame();
		*EngineRequestMemory(enum_memory_sandbox_actor_manager) = actors_sandbox_before;
	}

	actor_t *TestsEditorActor(f32 x, f32 y, f32 z)
	{
		transform_t transform = TransformIdentity();
		transform.position = { x, y, z };
		actor_t *actor = ActorManagerFindActor(&actor_manager, ActorManagerCreateActor(&actor_manager, &transform));
		REQUIRE(actor != nullptr);
		return actor;
	}

	// A registry without disk: these paths (interned), in this order (sorted by type, as a scan leaves them). Also the
	// engine's (g_assets): the components find their files in it.
	template<size_t count>
	asset_registry_t *TestsAssets(const tests_asset_t (&list)[count])
	{
		static asset_registry_t registry;
		AssetRegistryInit(&registry, 0, 0);
		for(size_t idx = 0;
			idx < count;
			++idx)
		{
			asset_t *asset = &registry.assets[registry.count++];
			*asset = {};
			asset->type = list[idx].type;
			asset->path = NameFromText(TestsLevelStrings(), (char*)list[idx].path);
			asset->name = NameText(asset->path);
			for(char *at = asset->name;
				*at;
				++at)
			{
				if(*at == '/')
				{
					asset->name = at + 1;
				}
			}
			if(AssetTypeDesc(asset->type)->file_name)
			{
				asset->desc.type = asset->type;
				asset->desc.texture.source = NameFromText(TestsLevelStrings(), (char*)"tests_source");
			}
		}
		g_engine->shared_data.subsystems.subsystems[Subsystem_AssetRegistry] = &registry; // assets_scope puts the one before back
		return &registry;
	}

	// The renderer answers: under the pixel requested in frame `asked_in` there was `id`.
	void Answer(u32 id, u32 asked_in)
	{
		b_answer = true;
		answer_id = id;
		answer_frame = asked_in;
	}

	// One editor frame. Input set by the test after BeginFrame and before Update is this frame's input.
	void BeginFrame()
	{
		InputBeginFrame();
	}

	void Update()
	{
		static debug_draw_list_t debug_draw;
		DebugDrawClear(&debug_draw);

		frame = {};
		frame.shared_data = &g_engine->shared_data;
	frame.actor_manager = &actor_manager;
		frame.camera = &camera;
		frame.lighting = &lighting;
		frame.game_mode = &game_mode;
		frame.window_width = TESTS_EDITOR_WIDTH;
		frame.window_height = TESTS_EDITOR_HEIGHT;
		frame.frame_number = ++frame_number;
		frame.b_pick_answer = b_answer;
		frame.picked_id = answer_id;
		frame.picked_frame = answer_frame;
		frame.debug_draw = &debug_draw;
		frame.dt = 1.0f / 120.0f;
		frame.string_table = string_table;
		frame.asset_registry = asset_registry;
		frame.b_game_reloaded = b_game_reloaded;
		frame.b_game_building = b_game_building;
		if(editor_ui)
		{
			editor_ui->Build(&editor, &frame);
		}
		EditorUpdate(&editor, &frame);
	}

	// A whole frame with no new input.
	void Step()
	{
		BeginFrame();
		Update();
	}

	void Click(s32 x, s32 y)
	{
		BeginFrame();
		SetMousePosition(x, y);
		SetMouseButtonState(MouseButton_Left, true);
		Update();
		BeginFrame();
		SetMouseButtonState(MouseButton_Left, false);
		Update();
	}

	// Twice the same: a double click.
	void DoubleClick(s32 x, s32 y)
	{
		Click(x, y);
		Click(x, y);
	}

	// The double click on this asset in the browser.
	void OpenAsset(const char *path);

	// The browser with this folder open.
	void OpenFolder(const char *path)
	{
		editor.browser.folder = NameFromText(SUBSYSTEM(TestsSharedData(), StringTable), (char*)path);
		Step();
		Step();
	}

	// Tab from nothing selected: the first actor.
	void SelectFirst()
	{
		PressKey(InputKey_Tab);
		REQUIRE(EditorSelectedActor(&editor) == first);
	}

	void PressKey(u8 key)
	{
		BeginFrame();
		SetKeyState(key, true);
		Update();
		BeginFrame();
		SetKeyState(key, false);
		Update();
	}

	// Ctrl+key (Ctrl+Shift+key with b_shift): undo, redo...
	void PressCtrlKey(u8 key, bool b_shift = false)
	{
		BeginFrame();
		SetKeyState(InputKey_Ctrl, true);
		SetKeyState(InputKey_Shift, b_shift);
		SetKeyState(key, true);
		Update();
		BeginFrame();
		SetKeyState(key, false);
		SetKeyState(InputKey_Shift, false);
		SetKeyState(InputKey_Ctrl, false);
		Update();
	}

	// The selected actor dragged along the gizmo's X arrow, from the point `from` of the axis to `to`, and let go.
	void DragSelectedX(f32 from, f32 to)
	{
		vec3_t origin = EditorSelectedActor(&editor)->transform.position;
		s32 x = 0;
		s32 y = 0;
		TestsEditorPixelOf(&camera, { origin.x + from, origin.y, origin.z }, &x, &y);
		Answer(EDITOR_PICK_ID_GIZMO_X, frame_number);
		BeginFrame();
		SetMousePosition(x, y);
		Update();
		REQUIRE_EQ(editor.select.hot_axis, (u32)GizmoAxis_X);
		BeginFrame();
		SetMouseButtonState(MouseButton_Left, true);
		Update();
		REQUIRE_EQ(editor.select.drag_axis, (u32)GizmoAxis_X);
		for(int step = 1; step <= 3; ++step)
		{
			f32 at = from + (to - from) * (f32)step / 3.0f;
			TestsEditorPixelOf(&camera, { origin.x + at, origin.y, origin.z }, &x, &y);
			BeginFrame();
			SetMousePosition(x, y);
			Update();
		}
		BeginFrame();
		SetMouseButtonState(MouseButton_Left, false);
		Update();
		Answer(ENTITY_ID_NONE, frame_number);
	}

	// Click on the clickable box that shows this text (a button).
	void ClickText(const char *text);

	// The Settings from the menu bar, or away with them.
	void OpenSettings();

	// Click on a field (no drag: typing), type `text` and press Enter.
	void TypeInto(ui_box_t *field, const char *text)
	{
		REQUIRE(field != nullptr);
		Click((s32)(field->rect.x0 + 20), (s32)(field->rect.y0 + 5));
		BeginFrame();
		for(const char *at = text;
			*at;
			++at)
		{
			InputAddTextChar((u8)*at);
		}
		SetKeyState(InputKey_Enter, true);
		Update();
		BeginFrame();
		SetKeyState(InputKey_Enter, false);
		Update();
	}
};

/** The first box that says it, on screen (UIFindBoxByText). */
static ui_box_t*
TestsEditorFindUIBox(ui_state_t *ui, char *text, b32 b_clickable)
{
	return UIFindBoxByText(ui, text, b_clickable, 0);
}


static ui_box_t*
TestsEditorFindUIKey(ui_state_t *ui, u64 key)
{
	for(u32 idx = 0;
		idx < UI_MAX_BOXES;
		++idx)
	{
		if(ui->boxes[idx].b_in_use && (ui->boxes[idx].key == key))
		{
			return &ui->boxes[idx];
		}
	}
	return 0;
}

void
tests_editor_fixture_t::OpenSettings()
{
	editor.b_settings_open = !editor.b_settings_open; // what the menu bar does (EditorTabsApplyMenu)
	Step();
	Step();
}

void
tests_editor_fixture_t::ClickText(const char *text)
{
	ui_box_t *button = TestsEditorFindUIBox(&editor.ui, (char*)text, true);
	REQUIRE(button);
	Click((s32)button->rect.x0 + 5, (s32)button->rect.y0 + 5);
}



// The Inspector's drag field of a transform member of this actor (Inspector / actor_<id> / vector / field).
// The key the boxes of an editor panel hang from: its contents box (it scrolls, so it is keyed).
static u64
TestsEditorPanelKey(char *title)
{
	return UIKeyFromString(UIKeyFromString(UIKeyFromString(0, "###ui_root"), title), "###ui_panel_contents");
}

// The card of an asset (or folder) in the browser, 0 if it is not shown.
static ui_box_t*
TestsEditorCard(ui_state_t *ui, const char *path)
{
	string_t key_text = TestsFormat("###asset_%s", path);
	u64 items = UIKeyFromString(UIKeyFromString(UIKeyFromString(0, "###ui_root"), "###browser"), "###browser_items");
	return TestsEditorFindUIKey(ui, UIKeyFromString(items, (char*)key_text.to_cstr()));
}

void
tests_editor_fixture_t::OpenAsset(const char *path)
{
	ui_box_t *card = TestsEditorCard(&editor.ui, path);
	REQUIRE(card);
	DoubleClick((s32)card->rect.x0 + 5, (s32)card->rect.y0 + 5);
}

static ui_box_t*
TestsEditorTransformField(ui_state_t *ui, actor_t *actor, char *vector, char *field)
{
	u64 inspector_key = TestsEditorPanelKey("Inspector");
	string_t actor_key_text = TestsFormat("###actor_%u", actor->id);
	u64 actor_key = UIKeyFromString(inspector_key, (char*)actor_key_text.to_cstr());
	u64 vector_key = UIKeyFromString(actor_key, vector);
	return TestsEditorFindUIKey(ui, UIKeyFromString(vector_key, field));
}

// Boxes of this frame's tree showing `text` (keyed or not: keyless boxes are only in the tree), and how many have a key.
static void
TestsEditorCountTreeText(ui_box_t *box, char *text, u32 *count, u32 *keyed)
{
	for(ui_box_t *child = box->first;
		child;
		child = child->next)
	{
		if(TestsText(child->text, child->text_length) == text)
		{
			++*count;
			if(child->key != 0)
			{
				++*keyed;
			}
		}
		TestsEditorCountTreeText(child, text, count, keyed);
	}
}

// The Actors panel's row of this actor.
static ui_box_t*
TestsEditorListRow(ui_state_t *ui, actor_t *actor)
{
	u64 panel_key = TestsEditorPanelKey("Actors");
	string_t row_key = TestsFormat("###list_actor_%u", actor->id);
	return TestsEditorFindUIKey(ui, UIKeyFromString(panel_key, (char*)row_key.to_cstr()));
}

static void
TestsEditorNoAttach(engine_shared_data_t *shared_data, actor_t *actor, void *component)
{
}

/////////////
/// Math

TEST_CASE("the mouse ray of a pixel lands on that pixel")
{
	camera_t camera;
	CameraIsometricInit(&camera, { 2.0f, 0.0f, -1.0f });
	f32 aspect = (f32)TESTS_EDITOR_WIDTH / (f32)TESTS_EDITOR_HEIGHT;
	mat4_t view_projection;
	CameraComputeViewProjection(&camera, aspect, &view_projection);

	s32 pixels[][2] = { { 0, 0 }, { 640, 360 }, { 1279, 719 }, { 100, 600 } };
	for(u32 idx = 0;
		idx < (ArrayCount(pixels));
		++idx)
	{
		s32 x = pixels[idx][0];
		s32 y = pixels[idx][1];
		ray_t ray = CameraScreenRay(&camera, x, y, TESTS_EDITOR_WIDTH, TESTS_EDITOR_HEIGHT);
		CHECK_VEC3(ray.direction, CameraViewDirection(&camera).x, CameraViewDirection(&camera).y, CameraViewDirection(&camera).z);

		// Any point along the ray projects to the centre of the pixel.
		for(f32 t = 0.0f; t < 60.0f; t += 20.0f)
		{
			vec3_t p = ray.direction;
			Vec3MultiplyF32(&p, t);
			Vec3Add(ray.origin, p, &p);
			vec3_t ndc = TestsCameraProject(&camera, aspect, p);
			f32 px = (ndc.x + 1.0f) * 0.5f * TESTS_EDITOR_WIDTH;
			f32 py = (1.0f - ndc.y) * 0.5f * TESTS_EDITOR_HEIGHT;
			CHECK(px == doctest::Approx((f32)x + 0.5f).epsilon(1e-3));
			CHECK(py == doctest::Approx((f32)y + 0.5f).epsilon(1e-3));
		}
	}
}

TEST_CASE("axis under a ray: the point of the axis the ray passes through")
{
	camera_t camera;
	CameraIsometricInit(&camera, { 0.0f, 0.0f, 0.0f });
	vec3_t view = CameraViewDirection(&camera);

	vec3_t origin = { 1.0f, 0.5f, -2.0f };
	vec3_t axes[] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
	for(u32 idx = 0;
		idx < (ArrayCount(axes));
		++idx)
	{
		// A ray along the view that goes through origin + 2.5 * axis.
		vec3_t on_axis = axes[idx];
		Vec3MultiplyF32(&on_axis, 2.5f);
		Vec3Add(origin, on_axis, &on_axis);
		vec3_t back = view;
		Vec3MultiplyF32(&back, -30.0f);
		ray_t ray;
		Vec3Add(on_axis, back, &ray.origin);
		ray.direction = view;

		f32 parameter = 0.0f;
		REQUIRE(EditorAxisParameterUnderRay(ray, origin, axes[idx], &parameter));
		CHECK(parameter == doctest::Approx(2.5f).epsilon(1e-4));
	}

	// An axis pointing at the camera: no answer.
	ray_t ray = { { 0, 0, 0 }, view };
	f32 parameter = 123.0f;
	CHECK_FALSE(EditorAxisParameterUnderRay(ray, origin, view, &parameter));
	CHECK_EQ(parameter, 123.0f);
}

/////////////
/// Selection

TEST_CASE_FIXTURE(tests_editor_fixture_t, "starts with nothing selected: no outline, no gizmo")
{
	Step();
	CHECK(EditorSelectedActor(&editor) == nullptr);
	CHECK_EQ(frame.selected_entity_id, (u32)ENTITY_ID_NONE);
	CHECK_EQ(frame.debug_draw->vertex_count, 0);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "asks every frame for what is under the mouse")
{
	BeginFrame();
	SetMousePosition(321, 123);
	Update();
	CHECK(frame.b_pick_request);
	CHECK_EQ(frame.pick_x, 321);
	CHECK_EQ(frame.pick_y, 123);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "a click selects what was under the mouse when it was clicked")
{
	Step();

	// The renderer still shows an answer from before the click (the third actor under the mouse back then).
	Answer(ActorEntityId(third), frame_number);
	Click(500, 300);
	u32 click_frame = frame_number - 1;
	CHECK(EditorSelectedActor(&editor) == nullptr); // an old answer does not select anything

	// The answer to the click's own request arrives a few frames later.
	Step();
	Answer(ActorEntityId(second), click_frame);
	Step();
	CHECK(EditorSelectedActor(&editor) == second);
	CHECK_EQ(frame.selected_entity_id, ActorEntityId(second));

	// A newer answer about something else, with no click: the selection stays.
	Answer(ActorEntityId(third), frame_number);
	Step();
	CHECK(EditorSelectedActor(&editor) == second);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "a click whose actor is gone when the answer comes selects nothing, even if another took its slot")
{
	Step();
	Click(500, 300);
	u32 click_frame = frame_number - 1;
	u32 clicked_id = ActorEntityId(second); // what the renderer drew under the mouse

	// Before the answer: the actor goes, and its slot is taken by a new one.
	u32 slot = second->id;
	ActorManagerDestroyActor(&actor_manager, ActorHandleOf(second));
	for(u32 idx = 0;
		idx < ACTOR_REUSE_DELAY_FRAMES;
		++idx)
	{
		ActorManagerBeginFrame(&actor_manager);
	}
	actor_t *newcomer = TestsEditorActor(7.0f, 0.0f, 7.0f);
	REQUIRE_EQ(newcomer->id, slot);

	Answer(clicked_id, click_frame);
	Step();
	CHECK(EditorSelectedActor(&editor) == nullptr);
	CHECK(ActorHandleIsNone(editor.selected));
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "a click on nothing deselects")
{
	SelectFirst();
	Click(10, 10);
	Answer(ENTITY_ID_NONE, frame_number - 1);
	Step();
	CHECK(EditorSelectedActor(&editor) == nullptr);
	CHECK_EQ(frame.selected_entity_id, (u32)ENTITY_ID_NONE);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Tab and Shift+Tab go round the actors")
{
	Step();
	REQUIRE(EditorSelectedActor(&editor) == nullptr);

	PressKey(InputKey_Tab);
	CHECK(EditorSelectedActor(&editor) == first);
	PressKey(InputKey_Tab);
	CHECK(EditorSelectedActor(&editor) == second);
	PressKey(InputKey_Tab);
	CHECK(EditorSelectedActor(&editor) == third);
	PressKey(InputKey_Tab);
	CHECK(EditorSelectedActor(&editor) == first);

	BeginFrame();
	SetKeyState(InputKey_Shift, true);
	Update();
	PressKey(InputKey_Tab);
	CHECK(EditorSelectedActor(&editor) == third);
}

/////////////
/// Gizmo

// Mouse at the pixel where `point` is drawn.
static void
TestsEditorPixelOf(camera_t *camera, vec3_t point, s32 *x, s32 *y)
{
	f32 aspect = (f32)TESTS_EDITOR_WIDTH / (f32)TESTS_EDITOR_HEIGHT;
	vec3_t ndc = TestsCameraProject(camera, aspect, point);
	*x = (s32)((ndc.x + 1.0f) * 0.5f * TESTS_EDITOR_WIDTH);
	*y = (s32)((1.0f - ndc.y) * 0.5f * TESTS_EDITOR_HEIGHT);
}

// The gizmo draws exactly these pick ids this frame (each one, and no other).
template<size_t count>
static b32
TestsEditorGizmoIdsAre(debug_draw_list_t *list, const u32 (&expected)[count])
{
	b32 b_drawn[count] = {};
	for(u32 idx = 0;
		idx < list->vertex_count;
		++idx)
	{
		size_t at = 0;
		while((at < count) && (expected[at] != list->vertices[idx].pick_id))
		{
			++at;
		}
		if(at == count)
		{
			return false;
		}
		b_drawn[at] = true;
	}
	for(size_t idx = 0;
		idx < count;
		++idx)
	{
		if(!b_drawn[idx])
		{
			return false;
		}
	}
	return true;
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the gizmo is drawn with the pick ids of its arrows")
{
	SelectFirst();
	CHECK(TestsEditorGizmoIdsAre(frame.debug_draw, { EDITOR_PICK_ID_GIZMO_X, EDITOR_PICK_ID_GIZMO_Y, EDITOR_PICK_ID_GIZMO_Z }));
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "dragging an arrow moves the actor along that axis only")
{
	SelectFirst();

	// The mouse is over the X arrow (the renderer says so), on the point 0.5 along it.
	s32 x = 0;
	s32 y = 0;
	TestsEditorPixelOf(&camera, { 0.5f, 0.0f, 0.0f }, &x, &y);
	Answer(EDITOR_PICK_ID_GIZMO_X, frame_number);
	BeginFrame();
	SetMousePosition(x, y);
	Update();
	CHECK_EQ(editor.select.hot_axis, (u32)GizmoAxis_X);

	BeginFrame();
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	REQUIRE_EQ(editor.select.drag_axis, (u32)GizmoAxis_X);

	// Drag to where the point 2.0 along X is drawn: the actor moves 1.5 along X (within a pixel).
	s32 to_x = 0;
	s32 to_y = 0;
	TestsEditorPixelOf(&camera, { 2.0f, 0.0f, 0.0f }, &to_x, &to_y);
	BeginFrame();
	SetMousePosition(to_x, to_y);
	Update();
	f32 pixel = CameraWorldUnitsPerPixel(&camera, TESTS_EDITOR_HEIGHT);
	CHECK(first->transform.position.x == doctest::Approx(1.5f).epsilon(2.0f * pixel));
	CHECK_EQ(first->transform.position.y, 0.0f);
	CHECK_EQ(first->transform.position.z, 0.0f);

	// The mouse also wanders off the axis: only the X part of the movement counts.
	BeginFrame();
	SetMousePosition(to_x, to_y - 200);
	Update();
	CHECK_EQ(first->transform.position.y, 0.0f);
	CHECK_EQ(first->transform.position.z, 0.0f);

	// Let go: the drag ends, a click elsewhere later does not move it.
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	Update();
	CHECK_EQ(editor.select.drag_axis, (u32)GizmoAxis_None);
	f32 released_x = first->transform.position.x;
	BeginFrame();
	SetMousePosition(0, 0);
	Update();
	CHECK_EQ(first->transform.position.x, released_x);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "dragging the vertical arrow, with Ctrl: snapped to EDITOR_SNAP")
{
	SelectFirst();
	s32 x = 0;
	s32 y = 0;
	TestsEditorPixelOf(&camera, { 0.0f, 0.3f, 0.0f }, &x, &y);
	Answer(EDITOR_PICK_ID_GIZMO_Y, frame_number);
	BeginFrame();
	SetMousePosition(x, y);
	SetKeyState(InputKey_Ctrl, true);
	Update();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	REQUIRE_EQ(editor.select.drag_axis, (u32)GizmoAxis_Y);

	TestsEditorPixelOf(&camera, { 0.0f, 1.43f, 0.0f }, &x, &y);
	BeginFrame();
	SetMousePosition(x, y);
	Update();
	CHECK_EQ(first->transform.position.y, 1.0f); // 1.13 up from 0 -> 1.0 on the 0.5 grid
	CHECK_EQ(first->transform.position.x, 0.0f);
	CHECK_EQ(first->transform.position.z, 0.0f);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Space goes round the gizmo modes, each with its own handles and pick ids")
{
	SelectFirst();
	CHECK_EQ(editor.select.gizmo_mode, (u32)GizmoMode_Move);
	CHECK(TestsEditorGizmoIdsAre(frame.debug_draw, { EDITOR_PICK_ID_GIZMO_X, EDITOR_PICK_ID_GIZMO_Y,
	                             EDITOR_PICK_ID_GIZMO_Z }));

	// A lit move arrow goes off with the mode change: the ids of the other modes are not that arrow.
	Answer(EDITOR_PICK_ID_GIZMO_X, frame_number);
	Step();
	REQUIRE_EQ(editor.select.hot_axis, (u32)GizmoAxis_X);
	PressKey(InputKey_Space);
	CHECK_EQ(editor.select.gizmo_mode, (u32)GizmoMode_Rotate);
	CHECK_EQ(editor.select.hot_axis, (u32)GizmoAxis_None); // the old answer (a move arrow) is not a ring
	CHECK(TestsEditorGizmoIdsAre(frame.debug_draw, { EDITOR_PICK_ID_GIZMO_ROTATE_BASE + 1,
	                             EDITOR_PICK_ID_GIZMO_ROTATE_BASE + 2,
	                             EDITOR_PICK_ID_GIZMO_ROTATE_BASE + 3 }));
	PressKey(InputKey_Space);
	CHECK_EQ(editor.select.gizmo_mode, (u32)GizmoMode_Scale);
	CHECK(TestsEditorGizmoIdsAre(frame.debug_draw, { EDITOR_PICK_ID_GIZMO_SCALE_BASE + 1,
	                             EDITOR_PICK_ID_GIZMO_SCALE_BASE + 2,
	                             EDITOR_PICK_ID_GIZMO_SCALE_BASE + 3,
	                             EDITOR_PICK_ID_GIZMO_SCALE_BASE + 4 }));
	PressKey(InputKey_Space);
	CHECK_EQ(editor.select.gizmo_mode, (u32)GizmoMode_Move);

	// A click whose answer is a handle of any mode is not an actor: the selection stays.
	Answer(ActorEntityId(second), frame_number);
	Step();
	Click(400, 400);
	Answer(EDITOR_PICK_ID_GIZMO_SCALE_BASE + GizmoAxis_All, frame_number - 1);
	Step();
	CHECK(EditorSelectedActor(&editor) == first);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "rotate: dragging along the Y ring turns the actor so the point under the mouse follows it")
{
	SelectFirst();
	PressKey(InputKey_Space);
	REQUIRE_EQ(editor.select.gizmo_mode, (u32)GizmoMode_Rotate);
	f32 radius = camera.view_height * EDITOR_GIZMO_LENGTH * EDITOR_GIZMO_RING_RADIUS;

	// On the ring at +X (the ring of Y lies on the floor plane through the actor).
	s32 x = 0;
	s32 y = 0;
	TestsEditorPixelOf(&camera, { radius, 0.0f, 0.0f }, &x, &y);
	Answer(EDITOR_PICK_ID_GIZMO_ROTATE_BASE + GizmoAxis_Y, frame_number);
	BeginFrame();
	SetMousePosition(x, y);
	Update();
	REQUIRE_EQ(editor.select.hot_axis, (u32)GizmoAxis_Y);
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	REQUIRE_EQ(editor.select.drag_axis, (u32)GizmoAxis_Y);

	// A quarter turn on the ring, in two steps: from +X to -Z. With these matrices +90 degrees around Y takes +X to -Z,
	// so the point that was under the mouse is under it again.
	f32 diagonal = radius * 0.70710678f;
	TestsEditorPixelOf(&camera, { diagonal, 0.0f, -diagonal }, &x, &y);
	BeginFrame();
	SetMousePosition(x, y);
	Update();
	TestsEditorPixelOf(&camera, { 0.0f, 0.0f, -radius }, &x, &y);
	BeginFrame();
	SetMousePosition(x, y);
	Update();
	CHECK(first->transform.rotation.y == doctest::Approx(1.5707964f).epsilon(0.02f));
	CHECK_EQ(first->transform.rotation.x, 0.0f);
	CHECK_EQ(first->transform.rotation.z, 0.0f);
	CHECK(editor.b_dirty);

	mat4_t rotation = {};
	Mat4Identity(&rotation);
	Mat4RotationY(&rotation, first->transform.rotation.y);
	// Column major: the image of +X is the first column.
	CHECK(rotation.d[0] == doctest::Approx(0.0f).epsilon(0.02f));
	CHECK(rotation.d[2] == doctest::Approx(-1.0f).epsilon(0.02f));

	// Ctrl: on the 15 degree grid. Back a little (to ~-50 degrees from the start) -> 45.
	f32 c = F32Cos(50.0f / EDITOR_DEGREES_PER_RADIAN);
	f32 s = F32Sin(50.0f / EDITOR_DEGREES_PER_RADIAN);
	TestsEditorPixelOf(&camera, { radius * c, 0.0f, -radius * s }, &x, &y);
	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	SetMousePosition(x, y);
	Update();
	CHECK(first->transform.rotation.y * EDITOR_DEGREES_PER_RADIAN == doctest::Approx(45.0f));

	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	SetKeyState(InputKey_Ctrl, false);
	Update();
	CHECK_EQ(editor.select.drag_axis, (u32)GizmoAxis_None);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "scale: an axis handle scales that axis by how far the mouse goes; never below the minimum")
{
	SelectFirst();
	PressKey(InputKey_Space);
	PressKey(InputKey_Space);
	REQUIRE_EQ(editor.select.gizmo_mode, (u32)GizmoMode_Scale);
	f32 length = camera.view_height * EDITOR_GIZMO_LENGTH;

	s32 x = 0;
	s32 y = 0;
	TestsEditorPixelOf(&camera, { length, 0.0f, 0.0f }, &x, &y);
	Answer(EDITOR_PICK_ID_GIZMO_SCALE_BASE + GizmoAxis_X, frame_number);
	BeginFrame();
	SetMousePosition(x, y);
	Update();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	REQUIRE_EQ(editor.select.drag_axis, (u32)GizmoAxis_X);

	TestsEditorPixelOf(&camera, { length * 2.0f, 0.0f, 0.0f }, &x, &y);
	BeginFrame();
	SetMousePosition(x, y);
	Update();
	CHECK(first->transform.scale.x == doctest::Approx(2.0f).epsilon(0.02f));
	CHECK_EQ(first->transform.scale.y, 1.0f);
	CHECK_EQ(first->transform.scale.z, 1.0f);
	CHECK_EQ(first->transform.position.x, 0.0f); // scaling does not move it

	// Ctrl: on the 0.1 grid.
	TestsEditorPixelOf(&camera, { length * 1.53f, 0.0f, 0.0f }, &x, &y);
	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	SetMousePosition(x, y);
	Update();
	CHECK(first->transform.scale.x == doctest::Approx(1.5f));
	SetKeyState(InputKey_Ctrl, false);

	// Past the centre: the minimum, never 0 or negative.
	TestsEditorPixelOf(&camera, { -length, 0.0f, 0.0f }, &x, &y);
	BeginFrame();
	SetMousePosition(x, y);
	Update();
	CHECK_EQ(first->transform.scale.x, EDITOR_SCALE_MIN);

	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	Update();
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "scale: the middle cube scales the three axes, mouse up = bigger")
{
	SelectFirst();
	PressKey(InputKey_Space);
	PressKey(InputKey_Space);
	Answer(EDITOR_PICK_ID_GIZMO_SCALE_BASE + GizmoAxis_All, frame_number);
	BeginFrame();
	SetMousePosition(640, 360);
	Update();
	REQUIRE_EQ(editor.select.hot_axis, (u32)GizmoAxis_All);
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	REQUIRE_EQ(editor.select.drag_axis, (u32)GizmoAxis_All);

	BeginFrame();
	SetMousePosition(700, 310); // 50 up (sideways does not count)
	Update();
	CHECK(first->transform.scale.x == doctest::Approx(1.5f));
	CHECK(first->transform.scale.y == doctest::Approx(1.5f));
	CHECK(first->transform.scale.z == doctest::Approx(1.5f));

	BeginFrame();
	SetMousePosition(700, 2000); // far down: the minimum
	Update();
	CHECK_EQ(first->transform.scale.y, EDITOR_SCALE_MIN);

	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	Update();
	CHECK_EQ(editor.select.drag_axis, (u32)GizmoAxis_None);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "a click on an arrow does not change the selection")
{
	SelectFirst();
	Answer(EDITOR_PICK_ID_GIZMO_Z, frame_number);
	Step();
	// Not on the arrow anymore when clicked (hot axis cleared by a newer answer): the click waits for its answer...
	Answer(ActorEntityId(second), frame_number);
	Step();
	Click(400, 400);
	// ... which says "the Z arrow": that is not an actor, the selection stays.
	Answer(EDITOR_PICK_ID_GIZMO_Z, frame_number - 1);
	Step();
	CHECK(EditorSelectedActor(&editor) == first);
}

/////////////
/// Save and window

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Ctrl+S asks the engine to save, once, without panning the camera")
{
	Step();
	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	Update();
	CHECK_FALSE(frame.b_save_request);

	BeginFrame();
	SetKeyState(InputKey_S, true);
	Update();
	CHECK(frame.b_save_request);

	// Still held: one save per press.
	Step();
	CHECK_FALSE(frame.b_save_request);

	// Ctrl held: the camera did not pan with the S.
	CHECK_VEC3(camera.target, 0.0f, 0.0f, 0.0f);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "moving an actor marks unsaved changes; selecting does not")
{
	SelectFirst();
	PressKey(InputKey_Tab);
	CHECK_FALSE(editor.b_dirty);

	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab); // second -> third -> first
	REQUIRE(EditorSelectedActor(&editor) == first);
	CHECK_FALSE(editor.b_dirty);
	s32 x = 0;
	s32 y = 0;
	TestsEditorPixelOf(&camera, { 0.5f, 0.0f, 0.0f }, &x, &y);
	Answer(EDITOR_PICK_ID_GIZMO_X, frame_number);
	BeginFrame();
	SetMousePosition(x, y);
	Update();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	CHECK_FALSE(editor.b_dirty); // grabbing the arrow is not a change yet
	TestsEditorPixelOf(&camera, { 2.0f, 0.0f, 0.0f }, &x, &y);
	BeginFrame();
	SetMousePosition(x, y);
	Update();
	CHECK(editor.b_dirty);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "minimized window (0 x 0): no picking, no gizmo, no crash")
{
	SelectFirst();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, true);
	frame = {};
	static debug_draw_list_t debug_draw;
	DebugDrawClear(&debug_draw);
	frame.shared_data = &g_engine->shared_data;
	frame.actor_manager = &actor_manager;
	frame.camera = &camera;
	frame.lighting = &lighting;
	frame.game_mode = &game_mode;
	frame.window_width = 0;
	frame.window_height = 0;
	frame.frame_number = ++frame_number;
	frame.debug_draw = &debug_draw;
	EditorUpdate(&editor, &frame);
	CHECK_FALSE(frame.b_pick_request);
	CHECK_EQ(debug_draw.vertex_count, 0);
	CHECK(EditorSelectedActor(&editor) == first);
}

/////////////
/// UI inspector

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the inspector edits reflected transform values and owns the mouse")
{
	SelectFirst();
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step(); // first layout

	ui_box_t *x_field = TestsEditorTransformField(&editor.ui, first, "position", "x");
	REQUIRE(x_field);
	REQUIRE(x_field->rect.x1 > x_field->rect.x0);
	s32 field_x = (s32)(x_field->rect.x0 + 20);
	s32 field_y = (s32)(x_field->rect.y0 + 5);

	BeginFrame();
	SetMousePosition(field_x, field_y);
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	CHECK(frame.b_ui_wants_mouse);
	CHECK_FALSE(frame.b_pick_request);

	BeginFrame();
	SetMousePosition(field_x + 100, field_y);
	Update();
	CHECK(editor.b_dirty);
	CHECK(first->transform.position.x > 0.9f);
	CHECK(frame.b_ui_wants_mouse);
	static level_desc_t *captured = TestsNewLevel();
	CHECK(LevelCapture(&actor_manager, &camera, &lighting, NAME_NONE, captured));
	CHECK(captured->actors[0].transform.position.x > 0.9f);
	CHECK_EQ(editor.history.count, 0u); // still dragging: the command is not finished

	// More drag, then let go: the whole drag is one command, undone at once.
	BeginFrame();
	SetMousePosition(field_x + 160, field_y);
	Update();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	Update();
	CHECK_EQ(editor.history.count, 1u);
	f32 dragged_x = first->transform.position.x;
	PressCtrlKey(InputKey_Z);
	CHECK_EQ(first->transform.position.x, 0.0f);
	PressCtrlKey(InputKey_Y);
	CHECK_EQ(first->transform.position.x, dragged_x);

	// The wheel over the panel is the UI's: no zoom.
	BeginFrame();
	AddMouseWheel(1.0f);
	f32 view_height = camera.view_height;
	Update();
	CHECK_EQ(camera.view_height, view_height);
	CHECK_FALSE(frame.b_pick_request);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Tab while dragging an inspector value lets it go, the next actor stays put")
{
	SelectFirst();
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	ui_box_t *x_field = TestsEditorTransformField(&editor.ui, first, "position", "x");
	REQUIRE(x_field);
	s32 field_x = (s32)(x_field->rect.x0 + 20);
	s32 field_y = (s32)(x_field->rect.y0 + 5);

	BeginFrame();
	SetMousePosition(field_x, field_y);
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	BeginFrame();
	SetMousePosition(field_x + 100, field_y);
	Update();
	REQUIRE(first->transform.position.x > 0.9f);
	vec3_t first_position = first->transform.position;

	// Tab with the button still down, then keep dragging.
	BeginFrame();
	SetKeyState(InputKey_Tab, true);
	Update();
	REQUIRE(EditorSelectedActor(&editor) == second);
	BeginFrame();
	SetKeyState(InputKey_Tab, false);
	SetMousePosition(field_x + 200, field_y);
	Update();
	BeginFrame();
	SetMousePosition(field_x + 250, field_y); // a written value would be 2.5: not second's own x (3)
	Update();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	Update();

	CHECK_VEC3(second->transform.position, 3.0f, 0.0f, 1.0f);
	CHECK_VEC3(first->transform.position, first_position.x, first_position.y, first_position.z);
	CHECK(TestsEditorTransformField(&editor.ui, second, "position", "x") != nullptr);
	CHECK(TestsEditorTransformField(&editor.ui, first, "position", "x") == nullptr);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "components are shown without keys: two of the same type do not collide")
{
	transform_t transform = TransformIdentity();
	actor_t *actor = ActorManagerFindActor(&actor_manager, ActorManagerCreateActor(&actor_manager, &transform));
	REQUIRE(actor != nullptr);
	for(u32 idx = 0;
		idx < 2;
		++idx)
	{
		sprite_component_t sprite = SpriteComponent();
		ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &sprite, sizeof(sprite), ComponentType_Sprite, TestsEditorNoAttach);
	}
	REQUIRE_EQ(actor->components_num, 2u);

	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	PressKey(InputKey_Tab); // first
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab); // the new actor
	REQUIRE(EditorSelectedActor(&editor) == actor);
	Step();

	u32 sprite_names = 0;
	u32 keyed_names = 0;
	TestsEditorCountTreeText(editor.ui.root, "Sprite", &sprite_names, &keyed_names);
	CHECK_EQ(sprite_names, 2u);
	CHECK_EQ(keyed_names, 0u);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "typing into an inspector value: the letters are not editor keys, Enter applies")
{
	SelectFirst();
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	ui_box_t *x_field = TestsEditorTransformField(&editor.ui, first, "position", "x");
	REQUIRE(x_field);

	// A click (no drag) on the field: typing.
	Click((s32)(x_field->rect.x0 + 20), (s32)(x_field->rect.y0 + 5));
	REQUIRE(frame.b_ui_wants_keyboard);
	CHECK_FALSE(editor.b_dirty);

	// P, Tab, W and Ctrl+S while typing: nothing of the editor happens.
	vec3_t camera_target = camera.target;
	BeginFrame();
	InputAddTextChar('p');
	SetKeyState(InputKey_P, true);
	SetKeyState(InputKey_Tab, true);
	SetKeyState(InputKey_W, true);
	SetKeyState(InputKey_Ctrl, true);
	SetKeyState(InputKey_S, true);
	Update();
	CHECK_FALSE(editor.b_playing);
	CHECK(EditorSelectedActor(&editor) == first);
	CHECK_FALSE(frame.b_save_request);
	CHECK_VEC3(camera.target, camera_target.x, camera_target.y, camera_target.z);
	BeginFrame();
	SetKeyState(InputKey_P, false);
	SetKeyState(InputKey_Tab, false);
	SetKeyState(InputKey_W, false);
	SetKeyState(InputKey_Ctrl, false);
	SetKeyState(InputKey_S, false);
	Update();
	CHECK(frame.b_ui_wants_keyboard);

	// The typed text replaced the value ('p' is not part of a number): type it, Enter applies.
	BeginFrame();
	InputAddTextChar('2');
	InputAddTextChar('.');
	InputAddTextChar('5');
	SetKeyState(InputKey_Enter, true);
	Update();
	CHECK_FALSE(frame.b_ui_wants_keyboard);
	CHECK(first->transform.position.x == doctest::Approx(2.5f));
	CHECK(editor.b_dirty);
	BeginFrame();
	SetKeyState(InputKey_Enter, false);
	Update();

	// Free again: Tab is the editor's.
	PressKey(InputKey_Tab);
	CHECK(EditorSelectedActor(&editor) == second);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "a sprite's height is edited in the inspector and sent to the renderer")
{
	tests_mailbox_fixture_t mailbox_fixture; // own mailbox: the edit sends a renderer command
	reserver_t *previous_reserver = g_engine_reserver;
	reserver_t reserver = {};
	reserver.id = -1;
	g_engine_reserver = &reserver;
	string_table = TestsLevelStrings();

	transform_t transform = TransformIdentity();
	actor_t *actor = ActorManagerFindActor(&actor_manager, ActorManagerCreateActor(&actor_manager, &transform));
	REQUIRE(actor != nullptr);
	sprite_component_t sprite = SpriteComponent();
	TestsAssets({ { AssetType_Texture, "../data/tests_old.png" } });
	sprite.texture_name = NameFromText(string_table, (char*)"../data/tests_old.png");
	ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &sprite, sizeof(sprite), ComponentType_Sprite, TestsEditorNoAttach);
	sprite_component_t *attached = (sprite_component_t*)actor->components[0].component;

	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab);
	REQUIRE(EditorSelectedActor(&editor) == actor);
	Step();

	u64 inspector_key = TestsEditorPanelKey("Inspector");
	string_t actor_key_text = TestsFormat("###actor_%u", actor->id);
	u64 actor_key = UIKeyFromString(inspector_key, (char*)actor_key_text.to_cstr());
	u64 component_key = UIKeyFromString(actor_key, "###component_0");
	ui_box_t *height_field = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "height"));
	ui_box_t *texture_field = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "texture_name"));
	REQUIRE(height_field);
	REQUIRE(texture_field);

	// Height: typed. The renderer gets a command (not run here: it would load the PNG).
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	Click((s32)(height_field->rect.x0 + 20), (s32)(height_field->rect.y0 + 5));
	BeginFrame();
	InputAddTextChar('2');
	InputAddTextChar('.');
	InputAddTextChar('5');
	SetKeyState(InputKey_Enter, true);
	Update();
	CHECK_EQ(attached->height, 2.5f);
	CHECK(editor.b_dirty);
	CHECK(g_render_mailbox->command_current[reserver.id] > 0);
	BeginFrame();
	SetKeyState(InputKey_Enter, false);
	Update();

	RenderMailBoxReturnReserver(&reserver);

	// Saved as edited.
	static level_desc_t *captured = TestsNewLevel();
	REQUIRE(LevelCapture(&actor_manager, &camera, &lighting, NAME_NONE, captured));
	REQUIRE_EQ(captured->actor_count, 4u);
	REQUIRE_EQ(captured->actors[3].component_count, 1u);
	sprite_component_t *saved = (sprite_component_t*)captured->actors[3].components[0].data;
	CHECK_EQ(saved->height, 2.5f);
	CHECK(NameEquals(saved->texture_name, attached->texture_name));

	g_engine_reserver = previous_reserver;
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "rotation is shown and typed in degrees; just showing it never changes the saved radians")
{
	transform_t transform = first->transform;
	transform.rotation = { 0.1234567f, 1.5707964f, 0.0f }; // y = pi / 2
	ActorManagerActorSetTransform(&actor_manager, ActorHandleOf(first), &transform);
	u32 x_bits_before;
	bytes_copy(&x_bits_before, &first->transform.rotation.x, sizeof(u32));

	SelectFirst();
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	Step();
	ui_box_t *rotation_y = TestsEditorTransformField(&editor.ui, first, "rotation", "y");
	REQUIRE(rotation_y);
	CHECK(TestsText(rotation_y->text, rotation_y->text_length) == "90");

	u32 x_bits_after;
	bytes_copy(&x_bits_after, &first->transform.rotation.x, sizeof(u32));
	CHECK_EQ(x_bits_after, x_bits_before);
	CHECK_FALSE(editor.b_dirty);

	TypeInto(rotation_y, "45");
	CHECK(first->transform.rotation.y == doctest::Approx(0.7853982f));
	CHECK(editor.b_dirty);
	bytes_copy(&x_bits_after, &first->transform.rotation.x, sizeof(u32));
	CHECK_EQ(x_bits_after, x_bits_before);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "rotation drag with Ctrl snaps to EDITOR_ROTATION_SNAP degrees")
{
	SelectFirst();
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	ui_box_t *rotation_z = TestsEditorTransformField(&editor.ui, first, "rotation", "z");
	REQUIRE(rotation_z);
	s32 x = (s32)(rotation_z->rect.x0 + 20);
	s32 y = (s32)(rotation_z->rect.y0 + 5);

	BeginFrame();
	SetMousePosition(x, y);
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	SetMousePosition(x + 50, y); // 25 degrees -> 30 with the snap
	Update();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false); // released with Ctrl still held: the snapped value stays
	Update();
	BeginFrame();
	SetKeyState(InputKey_Ctrl, false);
	Update();
	CHECK(first->transform.rotation.z * EDITOR_DEGREES_PER_RADIAN == doctest::Approx(30.0f));
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "scale never goes below EDITOR_SCALE_MIN, typed or dragged")
{
	SelectFirst();
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	TypeInto(TestsEditorTransformField(&editor.ui, first, "scale", "x"), "-3");
	CHECK_EQ(first->transform.scale.x, EDITOR_SCALE_MIN);
	TypeInto(TestsEditorTransformField(&editor.ui, first, "scale", "y"), "0");
	CHECK_EQ(first->transform.scale.y, EDITOR_SCALE_MIN);

	ui_box_t *scale_z = TestsEditorTransformField(&editor.ui, first, "scale", "z");
	REQUIRE(scale_z);
	s32 x = (s32)(scale_z->rect.x0 + 20);
	s32 y = (s32)(scale_z->rect.y0 + 5);
	BeginFrame();
	SetMousePosition(x, y);
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	BeginFrame();
	SetMousePosition(x - 500, y); // -5 from 1
	Update();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	Update();
	CHECK_EQ(first->transform.scale.z, EDITOR_SCALE_MIN);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the lit gizmo arrow goes off when the mouse moves onto the UI")
{
	SelectFirst();
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	BeginFrame();
	SetMousePosition(640, 400);
	Update();
	Answer(EDITOR_PICK_ID_GIZMO_X, frame_number);
	Step();
	REQUIRE_EQ(editor.select.hot_axis, (u32)GizmoAxis_X);

	ui_box_t *panel_field = TestsEditorTransformField(&editor.ui, first, "position", "x");
	REQUIRE(panel_field);
	b_answer = false; // over the UI no pick is asked: no new answer comes
	BeginFrame();
	SetMousePosition((s32)panel_field->rect.x0 + 5, (s32)panel_field->rect.y0 + 5);
	Update();
	CHECK(frame.b_ui_wants_mouse);
	CHECK_EQ(editor.select.hot_axis, (u32)GizmoAxis_None);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "asset properties are dropdowns of the assets of their type: pick one, close outside or with Esc")
{
	tests_mailbox_fixture_t mailbox_fixture; // own mailbox: picking sends renderer commands
	reserver_t *previous_reserver = g_engine_reserver;
	reserver_t reserver = {};
	reserver.id = -1;
	g_engine_reserver = &reserver;
	string_table = TestsLevelStrings();
	asset_registry = TestsAssets({ { AssetType_Mesh, "../data/tests_pick.obj" },
	                       { AssetType_Texture, "../data/tests_pick_a.png" },
	                       { AssetType_Texture, "../data/sprites/tests_pick_b.png" } });

	transform_t transform = TransformIdentity();
	actor_t *actor = ActorManagerFindActor(&actor_manager, ActorManagerCreateActor(&actor_manager, &transform));
	REQUIRE(actor != nullptr);
	sprite_component_t sprite = SpriteComponent();
	sprite.texture_name = asset_registry->assets[1].path;
	ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &sprite, sizeof(sprite), ComponentType_Sprite, TestsEditorNoAttach);
	sprite_component_t *attached = (sprite_component_t*)actor->components[0].component;

	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab);
	REQUIRE(EditorSelectedActor(&editor) == actor);
	Step();

	u64 inspector_key = TestsEditorPanelKey("Inspector");
	string_t actor_key_text = TestsFormat("###actor_%u", actor->id);
	u64 actor_key = UIKeyFromString(inspector_key, (char*)actor_key_text.to_cstr());
	u64 component_key = UIKeyFromString(actor_key, "###component_0");
	ui_box_t *field = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "texture_name"));
	REQUIRE(field);
	CHECK(TestsText(field->text, field->text_length) == "tests_pick_a.png"); // by file name
	s32 field_x = (s32)field->rect.x0 + 10;
	s32 field_y = (s32)field->rect.y0 + 5;

	// Open: only textures, by file name, keyed by path.
	Click(field_x, field_y);
	Step();
	u64 popup_root_key = UIKeyFromString(UIKeyFromString(0, "###ui_popup_root"), "###ui_popup_box");
	ui_box_t *b_item = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(popup_root_key, "###../data/sprites/tests_pick_b.png"));
	REQUIRE(b_item);
	CHECK(TestsText(b_item->text, b_item->text_length) == "tests_pick_b.png");
	CHECK(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(popup_root_key, "###../data/tests_pick.obj")) == nullptr);
	CHECK(frame.b_ui_wants_keyboard); // the list takes Esc: the engine must not quit

	// Pick b: assigned, on_changed (a renderer command), unsaved changes, closed.
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	Click((s32)b_item->rect.x0 + 5, (s32)b_item->rect.y0 + 3);
	u32 commands = g_render_mailbox->command_current[reserver.id];
	RenderMailBoxReturnReserver(&reserver);
	CHECK(NameEquals(attached->texture_name, asset_registry->assets[2].path));
	CHECK(editor.b_dirty);
	CHECK(commands > 0);
	Step();
	CHECK_FALSE(frame.b_ui_wants_keyboard);

	// Open, then a click on the world: closes, and does not select or deselect anything.
	Click(field_x, field_y);
	Step();
	REQUIRE(frame.b_ui_wants_keyboard);
	BeginFrame();
	SetMousePosition(640, 600);
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	CHECK(frame.b_ui_wants_mouse);
	CHECK_FALSE(frame.b_pick_request);
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	Update();
	CHECK_FALSE(frame.b_ui_wants_keyboard);
	CHECK(EditorSelectedActor(&editor) == actor);

	// Open, Esc closes; Tab and P were not the editor's while it was open.
	Click(field_x, field_y);
	Step();
	PressKey(InputKey_P);
	CHECK_FALSE(editor.b_playing);
	PressKey(InputKey_Escape);
	CHECK_FALSE(frame.b_ui_wants_keyboard);
	CHECK(NameEquals(attached->texture_name, asset_registry->assets[2].path));

	g_engine_reserver = previous_reserver;
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "a mesh's file and texture are dropdowns too (Mesh is editable)")
{
	transform_t transform = TransformIdentity();
	actor_t *actor = ActorManagerFindActor(&actor_manager, ActorManagerCreateActor(&actor_manager, &transform));
	REQUIRE(actor != nullptr);
	mesh_component_t mesh = MeshComponent();
	ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &mesh, sizeof(mesh), ComponentType_Mesh, TestsEditorNoAttach);
	string_table = TestsLevelStrings();
	asset_registry = TestsAssets({ { AssetType_Mesh, "../data/tests_pick.obj" } });

	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab);
	REQUIRE(EditorSelectedActor(&editor) == actor);
	Step();

	u64 inspector_key = TestsEditorPanelKey("Inspector");
	string_t actor_key_text = TestsFormat("###actor_%u", actor->id);
	u64 actor_key = UIKeyFromString(inspector_key, (char*)actor_key_text.to_cstr());
	u64 component_key = UIKeyFromString(actor_key, "###component_0");
	ui_box_t *file_field = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "file_name"));
	REQUIRE(file_field);
	CHECK((file_field->flags & UIBoxFlag_Clickable) != 0);
	CHECK(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "texture_name")) != nullptr);
	CHECK(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "use_file_name")) != nullptr);
}

/////////////
/// Actors panel, delete, duplicate, names

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the Actors panel lists every actor in order; a click selects")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	ui_box_t *rows[3] = { TestsEditorListRow(&editor.ui, first), TestsEditorListRow(&editor.ui, second),
	                      TestsEditorListRow(&editor.ui, third) };
	REQUIRE(rows[0]);
	REQUIRE(rows[1]);
	REQUIRE(rows[2]);
	CHECK(rows[0]->rect.y0 < rows[1]->rect.y0);
	CHECK(rows[1]->rect.y0 < rows[2]->rect.y0);
	string_t label = TestsFormat("Actor %u", second->id);
	REQUIRE(rows[1]->first);
	CHECK(TestsText(rows[1]->first->text, rows[1]->first->text_length) == label);

	Click((s32)(rows[1]->rect.x0 + 10), (s32)(rows[1]->rect.y0 + 5));
	CHECK(EditorSelectedActor(&editor) == second);
	CHECK_FALSE(frame.b_pick_request); // the click was the panel's, not the world's
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the Actors panel finds by the name and by the components")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	light_component_t light = LightComponent();
	ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(second), &light, sizeof(light), ComponentType_Light, TestsEditorNoAttach);
	first->name = NameFromText(TestsLevelStrings(), (char*)"crate_01");
	text_format(editor.actor_search, sizeof(editor.actor_search), "CRATE");
	Step();
	CHECK(TestsEditorListRow(&editor.ui, first) != nullptr);
	CHECK(TestsEditorListRow(&editor.ui, second) == nullptr);

	text_format(editor.actor_search, sizeof(editor.actor_search), "light");
	Step();
	Step();
	CHECK(TestsEditorListRow(&editor.ui, first) == nullptr);
	CHECK(TestsEditorListRow(&editor.ui, second) != nullptr);

	text_format(editor.actor_search, sizeof(editor.actor_search), "nobody");
	Step();
	Step();
	CHECK(TestsEditorListRow(&editor.ui, second) == nullptr);
	CHECK(TestsEditorFindUIBox(&editor.ui, "Nothing found", false) != nullptr);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "a click on Transform folds it, another one opens it")
{
	SelectFirst();
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	REQUIRE(TestsEditorTransformField(&editor.ui, first, "position", "x"));
	ClickText("v Transform");
	Step();
	CHECK(TestsEditorTransformField(&editor.ui, first, "position", "x") == nullptr);
	ClickText("> Transform");
	Step();
	CHECK(TestsEditorTransformField(&editor.ui, first, "position", "x") != nullptr);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Backspace removes the selected actor; Ctrl+D duplicates it and selects the copy")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab); // second
	REQUIRE(EditorSelectedActor(&editor) == second);

	PressKey(InputKey_Delete); // not this one
	CHECK(ActorManagerActorIsAlive(&actor_manager, ActorHandleOf(second)));
	PressKey(InputKey_Backspace);
	CHECK(EditorSelectedActor(&editor) == nullptr);
	CHECK_FALSE(ActorManagerActorIsAlive(&actor_manager, ActorHandleOf(second)));
	CHECK(editor.b_dirty);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 2u);
	CHECK(TestsAliveActor(&actor_manager, 0) == first);
	CHECK(TestsAliveActor(&actor_manager, 1) == third);
	Step();
	CHECK(TestsEditorListRow(&editor.ui, second) == nullptr);

	// Ctrl+D on the first: a copy at the end of the list, in the same place, selected.
	PressKey(InputKey_Tab);
	REQUIRE(EditorSelectedActor(&editor) == first);
	transform_t moved = first->transform;
	moved.position = { 1.5f, 0.0f, -2.0f };
	ActorManagerActorSetTransform(&actor_manager, ActorHandleOf(first), &moved);
	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	SetKeyState(InputKey_D, true);
	Update();
	BeginFrame();
	SetKeyState(InputKey_D, false);
	SetKeyState(InputKey_Ctrl, false);
	Update();
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 3u);
	actor_t *copy = TestsAliveActor(&actor_manager, 2);
	CHECK(copy != first);
	CHECK(EditorSelectedActor(&editor) == copy);
	CHECK_VEC3(copy->transform.position, 1.5f, 0.0f, -2.0f);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the Duplicate and Delete buttons act on the selected actor; with nothing selected they do nothing")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	ui_box_t *duplicate = TestsEditorFindUIBox(&editor.ui, "Duplicate", true);
	ui_box_t *destroy = TestsEditorFindUIBox(&editor.ui, "Delete", true);
	REQUIRE(duplicate);
	REQUIRE(destroy);
	s32 duplicate_x = (s32)((duplicate->rect.x0 + duplicate->rect.x1) * 0.5f);
	s32 duplicate_y = (s32)((duplicate->rect.y0 + duplicate->rect.y1) * 0.5f);
	s32 destroy_x = (s32)((destroy->rect.x0 + destroy->rect.x1) * 0.5f);
	s32 destroy_y = (s32)((destroy->rect.y0 + destroy->rect.y1) * 0.5f);

	Click(destroy_x, destroy_y);
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);

	PressKey(InputKey_Tab);
	Click(duplicate_x, duplicate_y);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 4u);
	actor_t *copy = TestsAliveActor(&actor_manager, 3);
	CHECK(EditorSelectedActor(&editor) == copy);

	Click(destroy_x, destroy_y);
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);
	CHECK_FALSE(ActorManagerActorIsAlive(&actor_manager, ActorHandleOf(copy)));
	CHECK(EditorSelectedActor(&editor) == nullptr);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Delete and Ctrl+D do nothing while typing or playing")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	string_table = TestsLevelStrings();
	SelectFirst();
	Step();
	u64 inspector_key = TestsEditorPanelKey("Inspector");
	string_t actor_key_text = TestsFormat("###actor_%u", first->id);
	u64 actor_key = UIKeyFromString(inspector_key, (char*)actor_key_text.to_cstr());
	ui_box_t *name_field = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(actor_key, "actor_name"));
	REQUIRE(name_field);

	Click((s32)(name_field->rect.x0 + 20), (s32)(name_field->rect.y0 + 5));
	REQUIRE(frame.b_ui_wants_keyboard);
	PressKey(InputKey_Backspace);
	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	SetKeyState(InputKey_D, true);
	Update();
	BeginFrame();
	SetKeyState(InputKey_D, false);
	SetKeyState(InputKey_Ctrl, false);
	SetKeyState(InputKey_Escape, true);
	Update();
	BeginFrame();
	SetKeyState(InputKey_Escape, false);
	Update();
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);
	CHECK(ActorManagerActorIsAlive(&actor_manager, ActorHandleOf(first)));

	PressKey(InputKey_P);
	REQUIRE(editor.b_playing);
	PressKey(InputKey_Backspace);
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);
	PressKey(InputKey_P);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Save as type: only with a name; the actor's type is an edit that can be undone")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	string_table = TestsLevelStrings();
	SelectFirst();
	Step();
	ui_box_t *button = TestsEditorFindUIBox(&editor.ui, "Save as type", true);
	REQUIRE(button);
	s32 x = (s32)button->rect.x0 + 5;
	s32 y = (s32)button->rect.y0 + 5;
	Click(x, y);
	CHECK_FALSE(frame.b_save_type_request);

	first->name = NameFromText(string_table, (char*)"crate");
	Click(x, y);
	CHECK(frame.b_save_type_request);
	Step();
	CHECK_FALSE(frame.b_save_type_request);

	// What EditorRunFrame does once the engine has written the file.
	editor.selected_before.name = first->name; // the name above was not typed: not part of this edit
	name_t type = NameFromText(string_table, (char*)"../data/actors/crate.asset");
	EditorSetType(&editor, type);
	Step();
	CHECK(NameEquals(first->type, type));
	CHECK(editor.b_dirty);

	EditorUndo(&editor);
	CHECK(NameIsNone(first->type));
	EditorRedo(&editor);
	CHECK(NameEquals(first->type, type));
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Add blueprint asks for one; the one given is an edit that can be undone, and then the button opens it")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	string_table = TestsLevelStrings();
	const char *path = "../data/blueprints/tests_door.asset";
	asset_registry = TestsAssets({ { AssetType_Blueprint, path } });
	SelectFirst();
	Step();
	ui_box_t *button = TestsEditorFindUIBox(&editor.ui, "Add blueprint", true);
	REQUIRE(button);
	s32 x = (s32)button->rect.x0 + 5;
	s32 y = (s32)button->rect.y0 + 5;
	Click(x, y);
	CHECK(frame.b_add_blueprint_request);
	CHECK(NameIsNone(frame.asset_opened));

	// What EditorAddBlueprint does once there is a file.
	name_t blueprint = asset_registry->assets[0].path;
	EditorSetBlueprint(&editor, blueprint);
	blueprint_component_t *component = (blueprint_component_t*)ACTOR_FIND_COMPONENT(first, Blueprint);
	REQUIRE(component);
	CHECK(NameEquals(component->blueprint, blueprint));
	CHECK(editor.b_dirty);
	editor.unreadable_blueprint = blueprint; // there is no such file
	Step();
	CHECK(TestsEditorFindUIBox(&editor.ui, "Add blueprint", true) == nullptr);
	Click(x, y);
	CHECK_FALSE(frame.b_add_blueprint_request);
	CHECK(NameEquals(frame.asset_opened, blueprint));
	CHECK(ActorHandleEqual(frame.asset_opened_by, ActorHandleOf(first)));

	EditorUndo(&editor);
	CHECK(ACTOR_FIND_COMPONENT(first, Blueprint) == nullptr);
	EditorRedo(&editor);
	CHECK(ACTOR_FIND_COMPONENT(first, Blueprint) != nullptr);

	// A component that names nothing: that one is used, not another.
	((blueprint_component_t*)ACTOR_FIND_COMPONENT(first, Blueprint))->blueprint = NAME_NONE;
	Step();
	CHECK(TestsEditorFindUIBox(&editor.ui, "Add blueprint", true) != nullptr);
	EditorSetBlueprint(&editor, blueprint);
	CHECK_EQ(first->components_num, 1u);
}

// An actor type on disk (no components: no render commands) and its card in the browser.
struct tests_editor_place_fixture_t : tests_editor_fixture_t
{
	char *path = (char*)"../saved/engine_tests_place.asset";
	tests_editor_ui_t ui;
	s32 row_x;
	s32 row_y;

	tests_editor_place_fixture_t() : ui(&editor)
	{
		level_actor_desc_t desc = {};
		desc.transform = TransformIdentity();
		desc.transform.position.y = 0.45f;
		desc.transform.scale = { 2.0f, 3.0f, 4.0f };
		REQUIRE(ActorAssetSave(path, &desc));
		editor_ui = &ui;
		string_table = TestsLevelStrings();
		editor.browser.folder = NameFromText(string_table, (char*)"../saved");
		asset_registry = TestsAssets({ { AssetType_Actor, path }, { AssetType_Mesh, "../data/meshes/cube.asset" } });
		Step();
		Step();
		ui_box_t *row = TestsEditorCard(&editor.ui, path);
		REQUIRE(row);
		row_x = (s32)row->rect.x0 + 20;
		row_y = (s32)row->rect.y0 + 5;
	}

	~tests_editor_place_fixture_t()
	{
		PlatformDeleteFile((char*)path);
	}

	void MoveTo(s32 x, s32 y)
	{
		BeginFrame();
		SetMousePosition(x, y);
		Update();
	}

	void MoveToFloor(f32 x, f32 z)
	{
		s32 pixel_x = 0;
		s32 pixel_y = 0;
		TestsEditorPixelOf(&camera, { x, 0.0f, z }, &pixel_x, &pixel_y);
		MoveTo(pixel_x, pixel_y);
	}

	// The row pressed and moved past the drag threshold, still on the panel.
	void Grab()
	{
		BeginFrame();
		SetMousePosition(row_x, row_y);
		SetMouseButtonState(MouseButton_Left, true);
		Update();
		MoveTo(row_x + 10, row_y);
	}

	void Release()
	{
		BeginFrame();
		SetMouseButtonState(MouseButton_Left, false);
		Update();
	}
};

TEST_CASE_FIXTURE(tests_editor_place_fixture_t, "an actor type dragged to the level follows the mouse on the floor; dropping it is one command")
{
	Grab();
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u); // still on the panel
	MoveToFloor(1.2f, 2.1f);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 4u);
	actor_t *placed = TestsAliveActor(&actor_manager, 3);
	CHECK(placed->transform.position.x == doctest::Approx(1.2f).epsilon(0.03));
	CHECK(placed->transform.position.z == doctest::Approx(2.1f).epsilon(0.03));
	CHECK_EQ(placed->transform.position.y, 0.45f); // its type's height
	CHECK_VEC3(placed->transform.scale, 2.0f, 3.0f, 4.0f);
	CHECK_EQ(frame.selected_entity_id, ActorEntityId(placed)); // outlined
	CHECK(EditorSelectedActor(&editor) == nullptr);
	CHECK_EQ(editor.history.count, 0u);
	CHECK_FALSE(editor.b_dirty);

	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	Update();
	CHECK_VEC3(placed->transform.position, 1.0f, 0.45f, 2.0f);

	Release();
	BeginFrame();
	SetKeyState(InputKey_Ctrl, false);
	Update();
	CHECK(EditorSelectedActor(&editor) == placed);
	CHECK(TestsText(NameText(placed->type)) == path);
	CHECK(NameIsNone(placed->name));
	CHECK_EQ(editor.history.count, 1u);
	CHECK(editor.b_dirty);
	CHECK_EQ(editor.place_state, (u32)EditorPlace_None);

	EditorUndo(&editor);
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);
	EditorRedo(&editor);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 4u);
	CHECK_VEC3(TestsAliveActor(&actor_manager, 3)->transform.position, 1.0f, 0.45f, 2.0f);
	CHECK(TestsText(NameText(TestsAliveActor(&actor_manager, 3)->type)) == path);
}

TEST_CASE_FIXTURE(tests_editor_place_fixture_t, "placing: the level is kept without the actor that is still in the hand (Play, or the game's new types)")
{
	Grab();
	MoveToFloor(1.0f, 1.0f);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 4u);
	level_desc_t *level = TestsLevel(0);
	REQUIRE(EditorCaptureLevel(&editor, &frame, level));
	CHECK_EQ(level->actor_count, 3u);
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);
	MoveToFloor(2.0f, 1.0f); // the button is still down: it does not start again
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);
	Release();
	CHECK_EQ(editor.place_state, (u32)EditorPlace_None);
}

TEST_CASE_FIXTURE(tests_editor_place_fixture_t, "placing: Esc or dropping on a panel leaves everything as it was")
{
	Grab();
	MoveToFloor(1.0f, 1.0f);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 4u);
	PressKey(InputKey_Escape);
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);
	MoveToFloor(2.0f, 1.0f); // the button is still down: it does not start again
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);
	Release();
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);
	CHECK_EQ(editor.place_state, (u32)EditorPlace_None);

	Grab();
	MoveToFloor(1.0f, 1.0f);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 4u);
	MoveTo(row_x, row_y);
	Release();
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);

	Grab(); // never left the panel
	Release();
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);

	CHECK(EditorSelectedActor(&editor) == nullptr);
	CHECK_EQ(editor.history.count, 0u);
	CHECK_FALSE(editor.b_dirty);
}

TEST_CASE_FIXTURE(tests_editor_place_fixture_t, "placing: no Play, saving, undo, delete nor isolated view meanwhile")
{
	SelectFirst();
	PressKey(InputKey_I);
	REQUIRE(EditorIsolatedActor(&editor) == first);
	Grab();
	MoveToFloor(1.0f, 1.0f);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 4u);
	CHECK(EditorIsolatedActor(&editor) == nullptr); // the placed one has to be seen
	CHECK_EQ(frame.isolated_entity_id, (u32)ENTITY_ID_NONE);

	PressKey(InputKey_P);
	CHECK_FALSE(editor.b_playing);
	PressKey(InputKey_Backspace);
	PressCtrlKey(InputKey_D);
	PressCtrlKey(InputKey_Z);
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 4u);
	CHECK(ActorManagerActorIsAlive(&actor_manager, ActorHandleOf(first)));
	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	SetKeyState(InputKey_S, true);
	Update();
	CHECK_FALSE(frame.b_save_request);
	CHECK_FALSE(frame.b_pick_request);
	BeginFrame();
	SetKeyState(InputKey_S, false);
	SetKeyState(InputKey_Ctrl, false);
	Update();
	Release();
	CHECK_EQ(editor.history.count, 1u);
}

TEST_CASE_FIXTURE(tests_editor_place_fixture_t, "placing: a type whose file is gone, or a full level, places nothing")
{
	PlatformDeleteFile((char*)path);
	Grab();
	MoveToFloor(1.0f, 1.0f);
	Release();
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);

	level_actor_desc_t desc = {};
	desc.transform = TransformIdentity();
	REQUIRE(ActorAssetSave(path, &desc));
	while(ActorManagerLiveCount(&actor_manager) < TESTS_MAX_ACTORS)
	{
		TestsEditorActor(0.0f, 0.0f, 0.0f);
	}
	Grab();
	MoveToFloor(1.0f, 1.0f);
	Release();
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), TESTS_MAX_ACTORS);
	CHECK_EQ(editor.history.count, 0u);
	CHECK(EditorSelectedActor(&editor) == nullptr);
	CHECK_EQ(editor.place_state, (u32)EditorPlace_None);
}

// The text of a row of the Log panel ("" if it is empty or closed).
static bool
TestsEditorLogRowIs(editor_t *editor, u32 row, char *expected)
{
	char key[32];
	text_format(key, sizeof(key), "###log_row_%u", row);
	ui_box_t *box = TestsEditorFindUIKey(&editor->ui, UIKeyFromString(TestsEditorPanelKey((char*)"Log"), key));
	u32 length = box ? box->text_length : 0;
	return (length == cstr_size(expected)) && (bytes_compare(box ? box->text : (char*)"", expected, length));
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Log panel: F1, the newest lines, scrolling up stays there, Clear and the filters")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	editor.log_first_line = LogLinesWritten(); // the other tests' lines
	Step();
	LOG(LogActor, Warning, "line %u", 0u);
	CHECK(TestsEditorLogRowIs(&editor, 0, (char*)"")); // closed

	PressKey(InputKey_F1);
	REQUIRE(editor.b_log_open);
	Step();
	CHECK(TestsEditorLogRowIs(&editor, 0, (char*)"[LogActor] line 0"));
	CHECK(TestsEditorLogRowIs(&editor, 1, (char*)""));
	ui_box_t *panel = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(UIKeyFromString(0, "###ui_root"), "Log"));
	REQUIRE(panel);
	CHECK(panel->rect.y1 == doctest::Approx((f32)TESTS_EDITOR_HEIGHT - EDITOR_UI_MARGIN));

	for(u32 idx = 1; idx < 30; ++idx)
	{
		LOG(LogActor, Warning, "line %u", idx);
	}
	Step();
	CHECK(TestsEditorLogRowIs(&editor, 0, (char*)"[LogActor] line 20"));
	CHECK(TestsEditorLogRowIs(&editor, EDITOR_LOG_ROWS - 1, (char*)"[LogActor] line 29"));

	// The wheel over it: 3 lines up, no zoom, and a new line does not move them.
	f32 zoom = camera.view_height;
	BeginFrame();
	SetMousePosition((s32)panel->rect.x0 + 30, (s32)panel->rect.y1 - 30);
	AddMouseWheel(1.0f);
	Update();
	CHECK(TestsEditorLogRowIs(&editor, EDITOR_LOG_ROWS - 1, (char*)"[LogActor] line 26"));
	CHECK_EQ(camera.view_height, zoom);
	LOG(LogEditor, Error, "new one");
	Step();
	CHECK(TestsEditorLogRowIs(&editor, EDITOR_LOG_ROWS - 1, (char*)"[LogActor] line 26"));
	BeginFrame();
	AddMouseWheel(100.0f);
	Update();
	CHECK(TestsEditorLogRowIs(&editor, 0, (char*)"[LogActor] line 0")); // the top: full, not further
	BeginFrame();
	AddMouseWheel(-100.0f);
	Update();
	CHECK(editor.b_log_follow);
	CHECK(TestsEditorLogRowIs(&editor, EDITOR_LOG_ROWS - 1, (char*)"[LogEditor] new one"));

	// Filters.
	editor.log_verbosity = LogVerbosity_Error;
	Step();
	CHECK(TestsEditorLogRowIs(&editor, 0, (char*)"[LogEditor] new one"));
	CHECK(TestsEditorLogRowIs(&editor, 1, (char*)""));
	editor.log_verbosity = LogVerbosity_Verbose;
	editor.log_category = LogActor;
	Step();
	CHECK(TestsEditorLogRowIs(&editor, EDITOR_LOG_ROWS - 1, (char*)"[LogActor] line 29"));
	editor.log_category = LogCategory_EngineNum;

	ui_box_t *clear = TestsEditorFindUIBox(&editor.ui, (char*)"Clear", true);
	REQUIRE(clear);
	Click((s32)clear->rect.x0 + 5, (s32)clear->rect.y0 + 5);
	Step();
	CHECK(TestsEditorLogRowIs(&editor, 0, (char*)""));

	PressKey(InputKey_P); // it stays in Play
	LOG(LogActor, Log, "playing");
	Step();
	CHECK(TestsEditorLogRowIs(&editor, 0, (char*)"[LogEditor] Play"));
	CHECK(TestsEditorLogRowIs(&editor, 1, (char*)"[LogActor] playing"));
	PressKey(InputKey_P);
	PressKey(InputKey_F1);
	CHECK_FALSE(editor.b_log_open);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "an asset opened in the browser is asked for once, in a tab or in a window with Ctrl")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	char *file = (char*)"../data/animations/kira.asset";
	asset_registry = TestsAssets({ { AssetType_Animation, file } });
	name_t path = asset_registry->assets[0].path;
	OpenFolder("../data/animations");
	ui_box_t *card = TestsEditorCard(&editor.ui, file);
	REQUIRE(card);
	Click((s32)card->rect.x0 + 3, (s32)card->rect.y0 + 3);
	CHECK(NameEquals(editor.selected_asset, path));
	CHECK(NameIsNone(frame.asset_opened)); // one click only selects
	Click((s32)card->rect.x0 + 3, (s32)card->rect.y0 + 3);
	CHECK(NameEquals(frame.asset_opened, path));
	CHECK_FALSE(frame.b_open_in_window);
	CHECK_FALSE(frame.b_open_level_clicked); // only a level takes the place of the one on screen
	Step();
	CHECK(NameIsNone(frame.asset_opened));
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Build game: F10 asks for it, also in Play; not while one is running")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();

	BeginFrame();
	SetKeyState(InputKey_F10, true);
	Update();
	CHECK(frame.b_build_game_request);
	BeginFrame();
	SetKeyState(InputKey_F10, false);
	Update();
	CHECK_FALSE(frame.b_build_game_request); // once per press

	PressKey(InputKey_P);
	REQUIRE(editor.b_playing);
	BeginFrame();
	SetKeyState(InputKey_F10, true);
	Update();
	CHECK(frame.b_build_game_request);
	BeginFrame();
	SetKeyState(InputKey_F10, false);
	Update();
	PressKey(InputKey_P);

	// Running: the key waits.
	b_game_building = true;
	BeginFrame();
	SetKeyState(InputKey_F10, true);
	Update();
	CHECK_FALSE(frame.b_build_game_request);
	BeginFrame();
	SetKeyState(InputKey_F10, false);
	Update();
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Log panel: the category list opens upwards and picks")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	editor.b_log_open = true;
	Step();
	Step();
	u64 log_key = TestsEditorPanelKey((char*)"Log");
	ui_box_t *field = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(log_key, "###log_category"));
	REQUIRE(field);
	Click((s32)field->rect.x0 + 5, (s32)field->rect.y0 + 5);
	Step();
	REQUIRE(editor.ui.popup_box != nullptr);
	CHECK(editor.ui.popup_rect.y1 <= field->rect.y0 + 0.5f);
	CHECK(editor.ui.popup_rect.y0 >= 0.0f);
	ui_box_t *item = TestsEditorFindUIBox(&editor.ui, (char*)"LogPlatform", true);
	REQUIRE(item);
	Click((s32)item->rect.x0 + 5, (s32)item->rect.y0 + 5);
	CHECK_EQ(editor.log_category, (u32)LogPlatform);
	CHECK(EditorSelectedActor(&editor) == nullptr);
}

struct tests_editor_type_fixture_t : tests_editor_place_fixture_t
{
	// This editor, of the type: as its tab does (editor_tab.h). The three actors of the fixture are in its world too: none can be reached.
	tests_editor_type_fixture_t()
	{
		REQUIRE(EditorTypeBegin(&editor, &frame, NameFromText(TestsLevelStrings(), path), 0));
		Step();
	}

	// An edit of the selected one, as the Inspector leaves it.
	void SetHeight(f32 y)
	{
		transform_t transform = EditorSelectedActor(&editor)->transform;
		transform.position.y = y;
		ActorManagerActorSetTransform(&actor_manager, ActorHandleOf(EditorSelectedActor(&editor)), &transform);
		editor.b_changed = true;
		Step();
	}
};

TEST_CASE_FIXTURE(tests_editor_type_fixture_t, "editing a type: its actor alone, undo up to how it was, and Ctrl+S is the type's")
{
	actor_t *actor = EditorTypeActor(&editor);
	REQUIRE(actor);
	CHECK(EditorSelectedActor(&editor) == actor);
	CHECK_EQ(frame.isolated_entity_id, ActorEntityId(actor));
	CHECK_VEC3(actor->transform.position, 0.0f, 0.45f, 0.0f);
	CHECK_VEC3(actor->transform.scale, 2.0f, 3.0f, 4.0f);
	CHECK_EQ(editor.history.count, 0u);
	CHECK_FALSE(editor.b_dirty);

	SetHeight(1.0f);
	CHECK_EQ(editor.history.count, 1u);
	CHECK(editor.b_dirty);
	PressCtrlKey(InputKey_Z);
	PressCtrlKey(InputKey_Z);
	CHECK_EQ(actor->transform.position.y, 0.45f);
	CHECK_FALSE(editor.b_dirty);
	PressCtrlKey(InputKey_Y);
	CHECK_EQ(actor->transform.position.y, 1.0f);

	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	SetKeyState(InputKey_S, true);
	Update();
	CHECK(frame.b_save_edited_type_request);
	CHECK_FALSE(frame.b_save_request);
	EditorMarkSaved(&editor);
	BeginFrame();
	SetKeyState(InputKey_S, false);
	SetKeyState(InputKey_Ctrl, false);
	Update();
	CHECK_FALSE(editor.b_dirty);

	actor_handle_t handle = ActorHandleOf(actor);
	EditorTypeEnd(&editor);
	CHECK_FALSE(ActorManagerActorIsAlive(&actor_manager, handle));
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);
}

TEST_CASE_FIXTURE(tests_editor_type_fixture_t, "editing a type: nothing of the level is there, and x and z stay at 0")
{
	actor_t *actor = EditorTypeActor(&editor);
	REQUIRE(actor);
	Step();
	CHECK(TestsEditorFindUIBox(&editor.ui, (char*)"Play", true) == nullptr);
	CHECK(TestsEditorFindUIBox(&editor.ui, (char*)"Play cooked", true) == nullptr);
	CHECK(TestsEditorCard(&editor.ui, path) == nullptr);
	PressKey(InputKey_P);
	CHECK_FALSE(editor.b_playing);
	PressKey(InputKey_Tab);
	PressKey(InputKey_Backspace);
	PressKey(InputKey_I);
	PressCtrlKey(InputKey_D);
	PressKey(InputKey_Escape);
	Answer(ActorEntityId(second), frame_number + 1);
	Click(640, 600);
	Step();
	Answer(ENTITY_ID_NONE, frame_number);
	CHECK(EditorSelectedActor(&editor) == actor);
	CHECK(EditorIsolatedActor(&editor) == actor);
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 4u);

	transform_t moved = actor->transform;
	moved.position.x = 3.0f;
	moved.position.z = -2.0f;
	ActorManagerActorSetTransform(&actor_manager, ActorHandleOf(actor), &moved);
	editor.b_changed = true;
	Step();
	CHECK_VEC3(actor->transform.position, 0.0f, 0.45f, 0.0f);
	CHECK_EQ(editor.history.count, 0u); // and it is not a change
	CHECK_FALSE(editor.b_dirty);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "an actor's name is typed in the inspector, shown in the list and saved")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	string_table = TestsLevelStrings();
	SelectFirst();
	Step();
	u64 inspector_key = TestsEditorPanelKey("Inspector");
	string_t actor_key_text = TestsFormat("###actor_%u", first->id);
	u64 actor_key = UIKeyFromString(inspector_key, (char*)actor_key_text.to_cstr());
	ui_box_t *name_field = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(actor_key, "actor_name"));
	REQUIRE(name_field);

	Click((s32)(name_field->rect.x0 + 20), (s32)(name_field->rect.y0 + 5));
	BeginFrame();
	for(char *at = (char*)"crate_01";
		*at;
		++at)
	{
		InputAddTextChar((u8)*at);
	}
	SetKeyState(InputKey_Enter, true);
	Update();
	BeginFrame();
	SetKeyState(InputKey_Enter, false);
	Update();

	REQUIRE(!NameIsNone(first->name));
	CHECK(TestsText(NameText(first->name)) == "crate_01");
	CHECK(editor.b_dirty);
	ui_box_t *row = TestsEditorListRow(&editor.ui, first);
	REQUIRE(row);
	REQUIRE(row->first);
	CHECK(TestsText(row->first->text, row->first->text_length) == "crate_01");

	static level_desc_t *captured = TestsNewLevel();
	REQUIRE(LevelCapture(&actor_manager, &camera, &lighting, NAME_NONE, captured));
	CHECK(NameEquals(captured->actors[0].name, first->name));

	// A duplicate keeps the label; an empty name removes it.
	PressKey(InputKey_Tab); // second
	PressKey(InputKey_Tab); // third
	PressKey(InputKey_Tab); // first
	REQUIRE(EditorSelectedActor(&editor) == first);
	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	SetKeyState(InputKey_D, true);
	Update();
	BeginFrame();
	SetKeyState(InputKey_D, false);
	SetKeyState(InputKey_Ctrl, false);
	Update();
	CHECK(NameEquals(EditorSelectedActor(&editor)->name, first->name));

	PressKey(InputKey_Tab); // wraps to first
	REQUIRE(EditorSelectedActor(&editor) == first);
	Step();
	name_field = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(actor_key, "actor_name")); // its boxes are new
	REQUIRE(name_field);
	Click((s32)(name_field->rect.x0 + 20), (s32)(name_field->rect.y0 + 5));
	BeginFrame();
	InputAddTextChar(INPUT_TEXT_BACKSPACE);
	SetKeyState(InputKey_Enter, true);
	Update();
	BeginFrame();
	SetKeyState(InputKey_Enter, false);
	Update();
	CHECK(NameIsNone(first->name));
}

/////////////
/// New actor, add and remove components

TEST_CASE_FIXTURE(tests_editor_fixture_t, "New makes an empty actor where the camera looks, selected; components are added and removed in the inspector")
{
	tests_mailbox_fixture_t mailbox_fixture; // own mailbox: removing the component sends its destroy
	reserver_t *previous_reserver = g_engine_reserver;
	reserver_t reserver = {};
	reserver.id = -1;
	g_engine_reserver = &reserver;
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	string_table = TestsLevelStrings();
	camera.target = { 2.0f, 0.0f, -1.0f };
	Step();
	ui_box_t *new_button = TestsEditorFindUIBox(&editor.ui, "New", true);
	REQUIRE(new_button);
	Click((s32)new_button->rect.x0 + 5, (s32)new_button->rect.y0 + 5);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 4u);
	actor_t *actor = TestsAliveActor(&actor_manager, 3);
	CHECK(EditorSelectedActor(&editor) == actor);
	CHECK_EQ(actor->components_num, 0u);
	CHECK_VEC3(actor->transform.position, 2.0f, 0.0f, -1.0f);
	CHECK(editor.b_dirty);
	Step();
	REQUIRE(TestsEditorFindUIBox(&editor.ui, "No components", false));

	// Add component -> Sprite: a sprite with its defaults, no texture yet (not drawn: nothing sent to the renderer).
	u64 inspector_key = TestsEditorPanelKey("Inspector");
	string_t actor_key_text = TestsFormat("###actor_%u", actor->id);
	u64 actor_key = UIKeyFromString(inspector_key, (char*)actor_key_text.to_cstr());
	ui_box_t *add = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(actor_key, "add_component"));
	REQUIRE(add);
	Click((s32)add->rect.x0 + 10, (s32)add->rect.y0 + 5);
	Step();
	ui_box_t *sprite_item = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(UIKeyFromString(UIKeyFromString(0, "###ui_popup_root"), "###ui_popup_box"), "Sprite"));
	REQUIRE(sprite_item);
	REQUIRE(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(UIKeyFromString(UIKeyFromString(0, "###ui_popup_root"), "###ui_popup_box"), "Mesh")));
	Click((s32)sprite_item->rect.x0 + 5, (s32)sprite_item->rect.y0 + 3);
	REQUIRE_EQ(actor->components_num, 1u);
	CHECK_EQ(actor->components[0].type, (u8)ComponentType_Sprite);
	sprite_component_t *sprite = (sprite_component_t*)actor->components[0].component;
	CHECK(NameIsNone(sprite->texture_name));
	CHECK_EQ(sprite->height, SPRITE_DEFAULT_HEIGHT);
	Step();
	u64 component_key = UIKeyFromString(actor_key, "###component_0");
	ui_box_t *texture = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "texture_name"));
	REQUIRE(texture);
	CHECK(TestsText(texture->text, texture->text_length) == "(none)");

	// It is saved as it is.
	static level_desc_t *captured = TestsNewLevel();
	REQUIRE(LevelCapture(&actor_manager, &camera, &lighting, NAME_NONE, captured));
	REQUIRE_EQ(captured->actors[3].component_count, 1u);

	// x removes it.
	ui_box_t *remove = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "remove"));
	REQUIRE(remove);
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	Click((s32)remove->rect.x0 + 3, (s32)remove->rect.y0 + 3);
	u32 commands = g_render_mailbox->command_current[reserver.id];
	RenderMailBoxReturnReserver(&reserver);
	CHECK_EQ(actor->components_num, 0u);
	CHECK_EQ(commands, 1u); // the sprite's destroy
	g_engine_reserver = previous_reserver;
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "a game's component: in Add component, all zero, and its integers dragged and typed whole")
{
	tests_game_module_data_scope_t types(TESTS_LIBRARY("test_game_components"));
	SelectFirst();
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	u64 inspector_key = TestsEditorPanelKey("Inspector");
	string_t actor_key_text = TestsFormat("###actor_%u", first->id);
	u64 actor_key = UIKeyFromString(inspector_key, (char*)actor_key_text.to_cstr());
	ui_box_t *add = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(actor_key, "add_component"));
	REQUIRE(add);
	Click((s32)add->rect.x0 + 10, (s32)add->rect.y0 + 5);
	Step();
	ui_box_t *stats_item = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(UIKeyFromString(UIKeyFromString(0, "###ui_popup_root"), "###ui_popup_box"), "Stats"));
	REQUIRE(stats_item);
	u32 components_before = first->components_num;
	Click((s32)stats_item->rect.x0 + 5, (s32)stats_item->rect.y0 + 3);
	REQUIRE_EQ(first->components_num, components_before + 1);
	u32 stats_index = first->components_num - 1;
	CHECK_EQ(first->components[stats_index].type, (u8)TEST_GAME_STATS_TYPE);
	test_stats_component_t *stats = (test_stats_component_t*)first->components[stats_index].component;
	CHECK_EQ(stats->lives, 0); // all zero: no default values
	Step();

	string_t component_key_text = TestsFormat("###component_%u", stats_index);
	u64 component_key = UIKeyFromString(actor_key, (char*)component_key_text.to_cstr());
	ui_box_t *lives = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "lives"));
	REQUIRE(lives);
	TypeInto(lives, "7.6");
	CHECK_EQ(stats->lives, 8); // whole: the nearest one
	TypeInto(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "lives")), "-2");
	CHECK_EQ(stats->lives, -2);

	lives = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "lives"));
	REQUIRE(lives);
	s32 x = (s32)(lives->rect.x0 + 20);
	s32 y = (s32)(lives->rect.y0 + 5);
	BeginFrame();
	SetMousePosition(x, y);
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	BeginFrame();
	SetMousePosition(x + 50, y); // 0.1 per pixel: +5
	Update();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	Update();
	CHECK_EQ(stats->lives, 3);
	CHECK(editor.b_dirty);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Add component stops at what a level file holds")
{
	SelectFirst();
	for(u32 idx = 0; idx < LEVEL_MAX_COMPONENTS_PER_ACTOR; ++idx)
	{
		sprite_component_t sprite = SpriteComponent();
		REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(first), &sprite, sizeof(sprite), ComponentType_Sprite, TestsEditorNoAttach));
	}
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	u64 inspector_key = TestsEditorPanelKey("Inspector");
	string_t actor_key_text = TestsFormat("###actor_%u", first->id);
	u64 actor_key = UIKeyFromString(inspector_key, (char*)actor_key_text.to_cstr());
	CHECK(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(actor_key, "add_component")) == nullptr);
	static level_desc_t *captured = TestsNewLevel();
	CHECK(LevelCapture(&actor_manager, &camera, &lighting, NAME_NONE, captured));
}

/////////////
/// Undo / redo (the record of commands)

TEST_CASE_FIXTURE(tests_editor_fixture_t, "undo / redo: a whole gizmo drag is one command; undo goes back to how it was saved")
{
	SelectFirst();
	CHECK_FALSE(editor.b_dirty);
	DragSelectedX(0.5f, 2.0f);
	f32 moved_x = first->transform.position.x;
	REQUIRE(moved_x > 1.0f);
	CHECK_EQ(editor.history.count, 1u); // one command for every frame of the drag
	CHECK(editor.b_dirty);

	PressCtrlKey(InputKey_Z);
	CHECK_EQ(first->transform.position.x, 0.0f);
	CHECK_EQ(editor.history.position, 0u);
	CHECK_FALSE(editor.b_dirty); // as it is in the file again

	PressCtrlKey(InputKey_Y);
	CHECK_EQ(first->transform.position.x, moved_x);
	CHECK(editor.b_dirty);
	PressCtrlKey(InputKey_Z);
	PressCtrlKey(InputKey_Z, true); // Ctrl+Shift+Z redoes too
	CHECK_EQ(first->transform.position.x, moved_x);

	// Nothing more to redo / undo: nothing happens.
	PressCtrlKey(InputKey_Y);
	CHECK_EQ(editor.history.position, 1u);
	PressCtrlKey(InputKey_Z);
	PressCtrlKey(InputKey_Z);
	CHECK_EQ(editor.history.position, 0u);
	CHECK_EQ(first->transform.position.x, 0.0f);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "undo / redo: a new command drops what could be redone; saving moves where 'not dirty' is")
{
	SelectFirst();
	DragSelectedX(0.5f, 2.0f);
	DragSelectedX(0.5f, 1.5f);
	REQUIRE_EQ(editor.history.count, 2u);
	editor.history.saved = (s32)editor.history.position; // what EditorRunFrame does after a save
	PressCtrlKey(InputKey_Z);
	CHECK(editor.b_dirty);
	PressCtrlKey(InputKey_Y);
	CHECK_FALSE(editor.b_dirty);

	PressCtrlKey(InputKey_Z);
	PressCtrlKey(InputKey_Z);
	DragSelectedX(0.5f, 3.0f); // a new edit after two undos: the two old ones cannot be redone
	CHECK_EQ(editor.history.count, 1u);
	CHECK_EQ(editor.history.saved, -1); // the saved state is not in the record any more
	PressCtrlKey(InputKey_Y);
	CHECK_EQ(editor.history.position, 1u);
	CHECK(editor.b_dirty);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "undo / redo: a deleted actor comes back in its place in the creation order")
{
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab);
	REQUIRE(EditorSelectedActor(&editor) == second);
	PressKey(InputKey_Backspace);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 2u);

	PressCtrlKey(InputKey_Z);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 3u);
	actor_t *back = TestsAliveActor(&actor_manager, 1);
	CHECK(TestsAliveActor(&actor_manager, 0) == first);
	CHECK(TestsAliveActor(&actor_manager, 2) == third);
	CHECK_VEC3(back->transform.position, 3.0f, 0.0f, 1.0f);
	CHECK_FALSE(editor.b_dirty);

	PressCtrlKey(InputKey_Y);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 2u);
	CHECK(TestsAliveActor(&actor_manager, 1) == third);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "undo / redo: duplicate and New are undone; the selection goes if its actor does")
{
	SelectFirst();
	first->name = NAME_NONE; // no strings in this fixture
	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	SetKeyState(InputKey_D, true);
	Update();
	BeginFrame();
	SetKeyState(InputKey_D, false);
	SetKeyState(InputKey_Ctrl, false);
	Update();
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 4u);
	actor_t *copy = EditorSelectedActor(&editor);
	DragSelectedX(0.5f, 2.0f); // the copy moves: a second command

	PressCtrlKey(InputKey_Z);
	CHECK(copy->transform.position.x == doctest::Approx(0.0f));
	PressCtrlKey(InputKey_Z);
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);
	CHECK(EditorSelectedActor(&editor) == nullptr);

	PressCtrlKey(InputKey_Y);
	PressCtrlKey(InputKey_Y);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 4u);
	CHECK(TestsAliveActor(&actor_manager, 3)->transform.position.x > 1.0f); // made again, and moved again
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "undo / redo: adding a component and editing it, then removing it, step by step")
{
	tests_mailbox_fixture_t mailbox_fixture; // removing a sprite sends its destroy
	reserver_t *previous_reserver = g_engine_reserver;
	reserver_t reserver = {};
	reserver.id = -1;
	g_engine_reserver = &reserver;
	REQUIRE(RenderMailBoxAsignReserver(&reserver));

	SelectFirst();
	EditorAddComponent(&editor, ComponentType_Sprite);
	Step();
	REQUIRE_EQ(first->components_num, 1u);
	sprite_component_t *sprite = (sprite_component_t*)first->components[0].component;
	sprite->height = 3.0f; // as the Inspector does: the value, then "changed"
	editor.b_changed = true;
	Step();
	REQUIRE_EQ(editor.history.count, 2u);

	PressCtrlKey(InputKey_Z);
	REQUIRE_EQ(first->components_num, 1u);
	CHECK_EQ(((sprite_component_t*)first->components[0].component)->height, SPRITE_DEFAULT_HEIGHT);
	PressCtrlKey(InputKey_Z);
	CHECK_EQ(first->components_num, 0u);
	PressCtrlKey(InputKey_Y);
	PressCtrlKey(InputKey_Y);
	REQUIRE_EQ(first->components_num, 1u);
	CHECK_EQ(((sprite_component_t*)first->components[0].component)->height, 3.0f);

	RenderMailBoxReturnReserver(&reserver);
	g_engine_reserver = previous_reserver;
}

// Two actors made from a type with a sprite: `first` as it, `second` with its own height.
struct tests_editor_follow_fixture_t : tests_editor_fixture_t
{
	tests_mailbox_fixture_t mailbox_fixture; // the sprites send their commands
	reserver_t *previous_reserver;
	reserver_t reserver;
	tests_editor_ui_t ui;
	char *path = (char*)"../saved/engine_tests_follow.asset";
	level_actor_desc_t before;
	level_actor_desc_t after;

	tests_editor_follow_fixture_t() : ui(&editor)
	{
		previous_reserver = g_engine_reserver;
		reserver = {};
		reserver.id = -1;
		g_engine_reserver = &reserver;
		REQUIRE(RenderMailBoxAsignReserver(&reserver));

		string_table = TestsLevelStrings();
		before = Type(2.0f);
		after = Type(9.0f);
		REQUIRE(ActorAssetSave(path, &before));
		actor_t *actors[] = { first, second };
		for(u32 idx = 0; idx < ArrayCount(actors); ++idx)
		{
			level_actor_desc_t desc = before;
			desc.transform = actors[idx]->transform;
			desc.type = NameFromText(TestsLevelStrings(), path);
			((sprite_component_t*)desc.components[0].data)->height = (idx == 0) ? 2.0f : 5.0f;
			LevelActorApply(&actor_manager, ActorHandleOf(actors[idx]), &desc);
		}
	}

	~tests_editor_follow_fixture_t()
	{
		PlatformDeleteFile(path);
		RenderMailBoxReturnReserver(&reserver);
		g_engine_reserver = previous_reserver;
	}

	level_actor_desc_t Type(f32 height)
	{
		level_actor_desc_t desc = {};
		desc.transform = TransformIdentity();
		desc.component_count = 1;
		desc.components[0].type = ComponentType_Sprite;
		*(sprite_component_t*)desc.components[0].data = SpriteComponent();
		((sprite_component_t*)desc.components[0].data)->height = height;
		return desc;
	}

	f32 Height(actor_t *actor)
	{
		REQUIRE_EQ(actor->components_num, 1u);
		return ((sprite_component_t*)actor->components[0].component)->height;
	}

	u32 Follow()
	{
		return EditorLevelFollowType(&editor, 0, NameFromText(TestsLevelStrings(), path), &before, &after);
	}

	void ClickButton(const char *text)
	{
		ui_box_t *button = TestsEditorFindUIBox(&editor.ui, (char*)text, true);
		REQUIRE(button);
		Click((s32)button->rect.x0 + 5, (s32)button->rect.y0 + 5);
	}
};

TEST_CASE_FIXTURE(tests_editor_follow_fixture_t, "a type that is saved: the ones placed follow it, with what they have of their own; undo does not take it back")
{
	SelectFirst();
	Step();
	transform_t moved = first->transform;
	moved.position.x = 7.0f;
	ActorManagerActorSetTransform(&actor_manager, ActorHandleOf(first), &moved);
	editor.b_changed = true;
	Step();
	REQUIRE_EQ(editor.history.count, 1u);

	CHECK_EQ(Follow(), 1u);
	CHECK_EQ(Height(first), 9.0f);
	CHECK_EQ(first->transform.position.x, 7.0f);
	CHECK_EQ(Height(second), 5.0f);
	CHECK_EQ(third->components_num, 0u);
	CHECK_EQ(editor.history.count, 1u);

	PressCtrlKey(InputKey_Z);
	CHECK_EQ(first->transform.position.x, 0.0f);
	CHECK_EQ(Height(first), 9.0f);
	PressCtrlKey(InputKey_Y);
	CHECK_EQ(Height(first), 9.0f);
}

TEST_CASE_FIXTURE(tests_editor_follow_fixture_t, "a type that is saved while it plays: the game goes on as it was, and it is there at Stop")
{
	PressKey(InputKey_P);
	REQUIRE(editor.b_playing);
	CHECK_EQ(Follow(), 1u);
	CHECK_EQ(Height(first), 2.0f);
	PressKey(InputKey_P);
	REQUIRE_FALSE(editor.b_playing);
	CHECK_EQ(Height(first), 9.0f);
	CHECK_EQ(Height(second), 5.0f);
}

TEST_CASE_FIXTURE(tests_editor_follow_fixture_t, "the Inspector: what is not as in the type has a button to go back; what is as it, none")
{
	editor_ui = &ui;
	SelectFirst();
	Step();
	CHECK(TestsEditorFindUIBox(&editor.ui, (char*)"Back to 2", true) == nullptr);

	EditorSelect(&editor, second);
	Step();
	Step();
	ClickButton("Back to 2");
	Step();
	CHECK_EQ(Height(second), 2.0f);
	CHECK(TestsEditorFindUIBox(&editor.ui, (char*)"Back to 2", true) == nullptr);
	PressCtrlKey(InputKey_Z);
	CHECK_EQ(Height(second), 5.0f);
}

TEST_CASE_FIXTURE(tests_editor_follow_fixture_t, "the Inspector: a component of the type that is not here is put back as the type has it")
{
	editor_ui = &ui;
	ActorManagerActorRemoveComponent(&actor_manager, ActorHandleOf(second), 0);
	EditorSelect(&editor, second);
	Step();
	Step();
	ClickButton("Put back Sprite");
	Step();
	CHECK_EQ(Height(second), 2.0f);
	CHECK(TestsEditorFindUIBox(&editor.ui, (char*)"Put back Sprite", true) == nullptr);

	// One that the type does not have says so.
	blueprint_component_t blueprint = {};
	REQUIRE(ActorManagerActorAddComponent(&actor_manager, ActorHandleOf(second), ComponentType_Blueprint, &blueprint));
	Step();
	CHECK(TestsEditorFindUIBox(&editor.ui, (char*)"only here", false) != nullptr);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "undo / redo: a group is undone and redone as one")
{
	PressKey(InputKey_Tab);
	EditorHistoryGroupBegin(&editor);
	EditorDeleteSelected(&editor, &frame);
	EditorSelect(&editor, third);
	EditorDeleteSelected(&editor, &frame);
	EditorHistoryGroupEnd(&editor);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 1u);
	REQUIRE_EQ(editor.history.count, 2u);

	PressCtrlKey(InputKey_Z);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 3u);
	CHECK_VEC3(TestsAliveActor(&actor_manager, 0)->transform.position, 0.0f, 0.0f, 0.0f);
	CHECK_VEC3(TestsAliveActor(&actor_manager, 2)->transform.position, -2.0f, 1.0f, 4.0f);
	CHECK_EQ(editor.history.position, 0u);
	PressCtrlKey(InputKey_Y);
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 1u);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "undo / redo: the record keeps the last EDITOR_UNDO_MAX commands")
{
	SelectFirst();
	for(u32 idx = 1; idx <= EDITOR_UNDO_MAX + 6; ++idx)
	{
		transform_t transform = first->transform;
		transform.position.x = (f32)idx;
		ActorManagerActorSetTransform(&actor_manager, ActorHandleOf(first), &transform);
		editor.b_changed = true;
		Step();
	}
	CHECK_EQ(editor.history.count, (u32)EDITOR_UNDO_MAX);
	CHECK_EQ(editor.history.saved, -1);
	for(u32 idx = 0; idx < EDITOR_UNDO_MAX + 3; ++idx)
	{
		PressCtrlKey(InputKey_Z);
	}
	CHECK_EQ(editor.history.position, 0u);
	CHECK_EQ(first->transform.position.x, 6.0f); // the first 6 edits fell off the record
	CHECK(editor.b_dirty);                      // and the file's state with them
}

/////////////
/// Isolated view

TEST_CASE_FIXTURE(tests_editor_fixture_t, "I isolates the selected actor: only it is drawn, the camera on it; I again puts the camera back")
{
	camera.target = { 1.0f, 0.0f, 1.0f };
	camera.view_height = 20.0f;
	PressKey(InputKey_I); // nothing selected: nothing to isolate
	CHECK(EditorIsolatedActor(&editor) == nullptr);
	CHECK_EQ(frame.isolated_entity_id, (u32)ENTITY_ID_NONE);

	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab);
	REQUIRE(EditorSelectedActor(&editor) == second);
	PressKey(InputKey_I);
	CHECK(EditorIsolatedActor(&editor) == second);
	CHECK_EQ(frame.isolated_entity_id, ActorEntityId(second));
	CHECK_VEC3(camera.target, 3.0f, 0.0f, 1.0f);

	PressKey(InputKey_I);
	CHECK(EditorIsolatedActor(&editor) == nullptr);
	CHECK_EQ(frame.isolated_entity_id, (u32)ENTITY_ID_NONE);
	CHECK_VEC3(camera.target, 1.0f, 0.0f, 1.0f);
	CHECK_EQ(camera.view_height, 20.0f);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the isolated view ends when another actor is selected, the actor goes, or Play")
{
	camera.target = { 1.0f, 0.0f, 1.0f };
	SelectFirst();
	PressKey(InputKey_I);
	REQUIRE(EditorIsolatedActor(&editor) == first);
	PressKey(InputKey_Tab);
	CHECK(EditorIsolatedActor(&editor) == nullptr);
	CHECK_VEC3(camera.target, 1.0f, 0.0f, 1.0f);

	PressKey(InputKey_I);
	REQUIRE(EditorIsolatedActor(&editor) == second);
	PressKey(InputKey_Backspace);
	CHECK(EditorIsolatedActor(&editor) == nullptr);
	CHECK_EQ(frame.isolated_entity_id, (u32)ENTITY_ID_NONE);
	CHECK_VEC3(camera.target, 1.0f, 0.0f, 1.0f);

	SelectFirst();
	PressKey(InputKey_I);
	REQUIRE(EditorIsolatedActor(&editor) == first);
	PressKey(InputKey_P);
	CHECK(EditorIsolatedActor(&editor) == nullptr);
	CHECK_VEC3(camera.target, 1.0f, 0.0f, 1.0f);
	PressKey(InputKey_P);
}

/////////////
/// The browser

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the browser: a folder opens with a double click, an asset is selected with one; Refresh, Import")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	asset_registry = TestsAssets({ { AssetType_Mesh, "../data/crate.obj" },
	                       { AssetType_Texture, "../data/a.png" },
	                       { AssetType_Texture, "../data/sprites/b.png" } });
	Step();
	Step();
	REQUIRE(TestsEditorCard(&editor.ui, "../data/crate.obj"));
	CHECK(TestsEditorCard(&editor.ui, "../data/sprites/b.png") == nullptr); // in its folder

	OpenAsset("../data/sprites");
	CHECK_FALSE(frame.b_pick_request); // the UI's click
	Step();
	Step();
	ui_box_t *card = TestsEditorCard(&editor.ui, "../data/sprites/b.png");
	REQUIRE(card);
	CHECK(TestsEditorCard(&editor.ui, "../data/crate.obj") == nullptr);
	Click((s32)card->rect.x0 + 10, (s32)card->rect.y0 + 5);
	CHECK(TestsText(NameText(editor.selected_asset)) == "../data/sprites/b.png");
	CHECK(EditorSelectedActor(&editor) == nullptr); // selecting an asset is not selecting an actor

	ui_box_t *refresh = TestsEditorFindUIBox(&editor.ui, "Refresh", true);
	REQUIRE(refresh);
	Click((s32)refresh->rect.x0 + 5, (s32)refresh->rect.y0 + 5);
	CHECK(frame.b_refresh_assets);
	CHECK_FALSE(frame.b_import_assets);
	Step();
	CHECK_FALSE(frame.b_refresh_assets);

	ui_box_t *import = TestsEditorFindUIBox(&editor.ui, "Import", true);
	REQUIRE(import);
	Click((s32)import->rect.x0 + 5, (s32)import->rect.y0 + 5);
	CHECK(frame.b_import_assets);
	CHECK_FALSE(frame.b_refresh_assets);
	Step();
	CHECK_FALSE(frame.b_import_assets);
	CHECK(TestsText(NameText(editor.selected_asset)) == "../data/sprites/b.png"); // kept
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the browser: searching looks in every folder as it is typed; nothing found says so and has the way out")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	asset_registry = TestsAssets({ { AssetType_Mesh, "../data/crate.obj" },
	                       { AssetType_Texture, "../data/sprites/kira_walk.png" } });
	Step();
	Step();
	ui_box_t *search = TestsEditorFindUIBox(&editor.ui, "Search", true);
	REQUIRE(search);
	Click((s32)search->rect.x0 + 5, (s32)search->rect.y0 + 5);
	BeginFrame();
	InputAddTextChar('K');
	Update();
	Step();
	CHECK(TestsEditorCard(&editor.ui, "../data/sprites/kira_walk.png"));
	CHECK(TestsEditorCard(&editor.ui, "../data/crate.obj") == nullptr);

	BeginFrame();
	InputAddTextChar('z');
	Update();
	Step();
	Step();
	CHECK(TestsEditorCard(&editor.ui, "../data/sprites/kira_walk.png") == nullptr);
	u64 items = UIKeyFromString(UIKeyFromString(UIKeyFromString(0, "###ui_root"), "###browser"), "###browser_items");
	ui_box_t *clear = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(UIKeyFromString(items, "###browser_empty"), "###browser_empty_clear"));
	REQUIRE(clear);
	Click((s32)clear->rect.x0 + 5, (s32)clear->rect.y0 + 5);
	Step();
	CHECK(TestsEditorCard(&editor.ui, "../data/crate.obj"));
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the browser: the menu of the right click opens it, in a window too, and copies its path")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	char *path = (char*)"../data/animations/kira.asset";
	asset_registry = TestsAssets({ { AssetType_Animation, path } });
	OpenFolder("../data/animations");
	const char *items[] = { "Open", "Open in a new window", "Copy its path", "Show in its folder" };
	for(u32 idx = 0;
		idx < ArrayCount(items);
		++idx)
	{
		ui_box_t *card = TestsEditorCard(&editor.ui, path);
		REQUIRE(card);
		BeginFrame();
		SetMousePosition((s32)card->rect.x0 + 5, (s32)card->rect.y0 + 5);
		SetMouseButtonState(MouseButton_Right, true);
		Update();
		BeginFrame();
		SetMouseButtonState(MouseButton_Right, false);
		Update();
		ui_box_t *item = TestsEditorFindUIBox(&editor.ui, (char*)items[idx], true);
		REQUIRE(item);
		Click((s32)item->rect.x0 + 5, (s32)item->rect.y0 + 5);
		CHECK_EQ(NameIsNone(frame.asset_opened), (b32)(idx > 1));
		CHECK_EQ(frame.b_open_in_window, (b32)(idx == 1));
		CHECK_EQ(NameIsNone(frame.path_copied), (b32)(idx != 2));
		CHECK_EQ(NameIsNone(frame.path_shown), (b32)(idx != 3));
		Step();
	}
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the browser and the log take turns at the bottom: Ctrl+B and F1; dragging the edge makes it taller")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	asset_registry = TestsAssets({ { AssetType_Mesh, "../data/crate.obj" } });
	Step();
	Step();
	REQUIRE(TestsEditorCard(&editor.ui, "../data/crate.obj"));
	ui_box_t *edge = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(UIKeyFromString(UIKeyFromString(0, "###ui_root"), "###browser"), "###browser_edge"));
	REQUIRE(edge);
	s32 x = (s32)edge->rect.x0 + 300;
	s32 y = (s32)edge->rect.y0 + 2;
	f32 height = editor.browser.height;
	BeginFrame();
	SetMousePosition(x, y);
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	BeginFrame();
	SetMousePosition(x, y - 60);
	Update();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	Update();
	CHECK(editor.browser.height == doctest::Approx(height + 60.0f));

	PressKey(InputKey_F1);
	Step();
	CHECK(editor.b_log_open);
	CHECK_FALSE(editor.browser.b_open);
	CHECK(TestsEditorCard(&editor.ui, "../data/crate.obj") == nullptr);
	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	SetKeyState(InputKey_B, true);
	Update();
	BeginFrame();
	SetKeyState(InputKey_B, false);
	SetKeyState(InputKey_Ctrl, false);
	Update();
	CHECK(editor.browser.b_open);
	CHECK_FALSE(editor.b_log_open);
	CHECK_EQ(editor.mode, (u32)EditorMode_Select); // Ctrl+B is not the brush
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the < button of an asset property assigns the selected asset, only if it is of its type")
{
	tests_mailbox_fixture_t mailbox_fixture; // own mailbox: the change sends a renderer command
	reserver_t *previous_reserver = g_engine_reserver;
	reserver_t reserver = {};
	reserver.id = -1;
	g_engine_reserver = &reserver;
	string_table = TestsLevelStrings();
	asset_registry = TestsAssets({ { AssetType_Mesh, "../data/tests_use.obj" },
	                       { AssetType_Texture, "../data/tests_use.png" } });

	transform_t transform = TransformIdentity();
	actor_t *actor = ActorManagerFindActor(&actor_manager, ActorManagerCreateActor(&actor_manager, &transform));
	REQUIRE(actor != nullptr);
	sprite_component_t sprite = SpriteComponent();
	sprite.texture_name = NameFromText(string_table, (char*)"../data/tests_old.png");
	ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &sprite, sizeof(sprite), ComponentType_Sprite, TestsEditorNoAttach);
	sprite_component_t *attached = (sprite_component_t*)actor->components[0].component;
	name_t old_texture = attached->texture_name;

	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab);
	PressKey(InputKey_Tab);
	REQUIRE(EditorSelectedActor(&editor) == actor);
	Step();

	u64 inspector_key = TestsEditorPanelKey("Inspector");
	string_t actor_key_text = TestsFormat("###actor_%u", actor->id);
	u64 actor_key = UIKeyFromString(inspector_key, (char*)actor_key_text.to_cstr());
	u64 component_key = UIKeyFromString(actor_key, "###component_0");
	ui_box_t *use = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "use_texture_name"));
	REQUIRE(use);
	REQUIRE(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "texture_name")));
	CHECK(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "use_height")) == nullptr); // not an asset
	s32 use_x = (s32)((use->rect.x0 + use->rect.x1) * 0.5f);
	s32 use_y = (s32)((use->rect.y0 + use->rect.y1) * 0.5f);

	// Nothing selected, then a mesh: dimmed, the click does nothing.
	Click(use_x, use_y);
	CHECK(NameEquals(attached->texture_name, old_texture));
	editor.selected_asset = asset_registry->assets[0].path; // the mesh
	Click(use_x, use_y);
	CHECK(NameEquals(attached->texture_name, old_texture));
	CHECK_FALSE(editor.b_dirty);

	// A texture: assigned (the same interned pointer), on_changed sent it to the renderer, unsaved changes.
	editor.selected_asset = asset_registry->assets[1].path;
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	Click(use_x, use_y);
	u32 commands = g_render_mailbox->command_current[reserver.id];
	RenderMailBoxReturnReserver(&reserver);
	CHECK(NameEquals(attached->texture_name, asset_registry->assets[1].path));
	CHECK(editor.b_dirty);
	CHECK(commands > 0);

	// Open, next to it: asks for that texture, and changes nothing. With Ctrl, in a window.
	ui_box_t *open = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "open_texture_name"));
	REQUIRE(open);
	s32 open_x = (s32)((open->rect.x0 + open->rect.x1) * 0.5f);
	s32 open_y = (s32)((open->rect.y0 + open->rect.y1) * 0.5f);
	Click(open_x, open_y);
	CHECK(NameEquals(frame.asset_opened, asset_registry->assets[1].path));
	CHECK_FALSE(frame.b_open_in_window);
	CHECK(NameEquals(attached->texture_name, asset_registry->assets[1].path));

	// One that is not an asset of the project: there is nothing to open.
	attached->texture_name = old_texture;
	Step();
	Click(open_x, open_y);
	CHECK(NameIsNone(frame.asset_opened));

	g_engine_reserver = previous_reserver;
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "an actor without what its blueprint needs: said under it, with a button that adds it and can be undone")
{
	tests_mailbox_fixture_t mailbox_fixture; // own mailbox: the sprite sends renderer commands
	reserver_t *previous_reserver = g_engine_reserver;
	reserver_t reserver = {};
	reserver.id = -1;
	g_engine_reserver = &reserver;
	string_table = TestsLevelStrings();
	arena_t memory = TestsReflectedAssetMemory();
	REQUIRE(AssetManagerInit(assets_scope.asset_manager, &memory, &g_engine->shared_data));
	const char *path = "engine_tests_needs.tmp";
	TestsWriteTextFile((char*)path, "version 1 asset Blueprint { nodes { { id 1 function \"OnBegin\" next { 2 } } { id 2 function \"SpriteSetMirrored\" } } }");
	asset_registry = TestsAssets({ { AssetType_Blueprint, path } });
	blueprint_component_t blueprint = { asset_registry->assets[0].path };
	REQUIRE(ActorManagerActorAddComponent(&actor_manager, ActorHandleOf(first), ComponentType_Blueprint, &blueprint));

	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	PressKey(InputKey_Tab);
	REQUIRE(EditorSelectedActor(&editor) == first);
	Step();
	CHECK(TestsEditorFindUIBox(&editor.ui, (char*)"It needs Sprite", false));
	ui_box_t *add = TestsEditorFindUIBox(&editor.ui, (char*)"Add Sprite", true);
	REQUIRE(add);
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	Click((s32)((add->rect.x0 + add->rect.x1) * 0.5f), (s32)((add->rect.y0 + add->rect.y1) * 0.5f));
	Step();
	CHECK(ACTOR_FIND_COMPONENT(first, Sprite) != nullptr);
	CHECK(TestsEditorFindUIBox(&editor.ui, (char*)"It needs Sprite", false) == nullptr);
	PressCtrlKey(InputKey_Z);
	Step();
	CHECK(ACTOR_FIND_COMPONENT(EditorSelectedActor(&editor), Sprite) == nullptr);
	CHECK(TestsEditorFindUIBox(&editor.ui, (char*)"It needs Sprite", false) != nullptr);
	RenderMailBoxReturnReserver(&reserver);

	// Play says it too, of the first one.
	PressKey(InputKey_P);
	CHECK(TestsContains(editor.notice.text, "its blueprint: it needs Sprite"));
	PressKey(InputKey_P);

	// A box that is wrong: in the Inspector, with the way to it, and in Play.
	AssetManagerClearReflected(assets_scope.asset_manager);
	TestsWriteTextFile((char*)path, "version 1 asset Blueprint { nodes { { id 1 function \"OnBegin\" next { 5 } } } }");
	Step();
	CHECK(TestsEditorFindUIBox(&editor.ui, (char*)"Box 1 of it is wrong", false) != nullptr);
	CHECK(TestsEditorFindUIBox(&editor.ui, (char*)"See it", true) != nullptr);
	PressKey(InputKey_P);
	CHECK(TestsContains(editor.notice.text, "its blueprint: Box 1: It goes on to a box that is not there"));
	PressKey(InputKey_P);

	// What went wrong while it played: over the level until it is closed or opened, there; the next Play begins without any.
	static blueprint_manager_t blueprint_manager;
	tests_subsystem_scope_t blueprint_scope(Subsystem_BlueprintManager, &blueprint_manager);
	BlueprintManagerInit(&blueprint_manager, 0, &g_engine->shared_data);
	BlueprintManagerReportAt(&blueprint_manager, blueprint.blueprint, 1, {}, LogVerbosity_Error, "it broke");
	Step();
	CHECK(TestsEditorFindUIBox(&editor.ui, (char*)"it broke", false) != nullptr);
	Step();
	ui_box_t *open = UIFindBoxByKey(&editor.ui, (char*)"blueprint_error_open");
	REQUIRE(open);
	Click((s32)((open->rect.x0 + open->rect.x1) * 0.5f), (s32)((open->rect.y0 + open->rect.y1) * 0.5f));
	CHECK(NameEquals(frame.asset_opened, blueprint.blueprint));
	CHECK_EQ(frame.asset_opened_node, 1u);
	Step();
	CHECK(UIFindBoxByKey(&editor.ui, (char*)"blueprint_error_open") == nullptr);
	CHECK_EQ(blueprint_manager.error_count, 1u); // it is still in its blueprint
	PressKey(InputKey_P);
	CHECK_EQ(blueprint_manager.error_count, 0u);
	PressKey(InputKey_P);

	// One that cannot be read says nothing, and is not tried each frame.
	AssetManagerClearReflected(assets_scope.asset_manager);
	TestsWriteTextFile((char*)path, "version 1 asset Blueprint { nodes ");
	Step();
	CHECK(NameEquals(editor.unreadable_blueprint, blueprint.blueprint));
	CHECK(TestsEditorFindUIBox(&editor.ui, (char*)"It needs Sprite", false) == nullptr);

	AssetManagerClearReflected(assets_scope.asset_manager);
	PlatformDeleteFile((char*)path);
	g_engine_reserver = previous_reserver;
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "no browser while playing")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	asset_registry = TestsAssets({ { AssetType_Mesh, "../data/crate.obj" } });
	Step();
	REQUIRE(TestsEditorCard(&editor.ui, "../data/crate.obj"));
	PressKey(InputKey_P);
	Step();
	CHECK(TestsEditorCard(&editor.ui, "../data/crate.obj") == nullptr);
	PressKey(InputKey_P);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the Play button and P back use the level snapshot; while it plays there is no Inspector")
{
	SelectFirst();
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	ui_box_t *play = TestsEditorFindUIBox(&editor.ui, "Play", true);
	REQUIRE(play);
	Click((s32)((play->rect.x0 + play->rect.x1) * 0.5f), (s32)((play->rect.y0 + play->rect.y1) * 0.5f));
	REQUIRE(editor.b_playing);
	CHECK(frame.b_run_game);

	transform_t moved = second->transform;
	moved.position = { 9.0f, 2.0f, -3.0f };
	ActorManagerActorSetTransform(&actor_manager, ActorHandleOf(second), &moved);
	Step();
	CHECK(TestsEditorFindUIBox(&editor.ui, "Inspector", false) == nullptr); // nothing over the game: Stop is in the tabs (play.script)
	PressKey(InputKey_P);
	CHECK_FALSE(editor.b_playing);
	CHECK_VEC3(second->transform.position, 3.0f, 0.0f, 1.0f);
	CHECK(EditorSelectedActor(&editor) == first);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the Play button and P in the same frame toggle once")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	ui_box_t *play = TestsEditorFindUIBox(&editor.ui, "Play", true);
	REQUIRE(play);

	BeginFrame();
	SetMousePosition((s32)((play->rect.x0 + play->rect.x1) * 0.5f), (s32)((play->rect.y0 + play->rect.y1) * 0.5f));
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	CHECK_FALSE(editor.b_playing);

	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false); // the button's click...
	SetKeyState(InputKey_P, true);                // ... and P, together
	Update();
	CHECK(frame.b_play_stop_clicked);
	CHECK(editor.b_playing);

	BeginFrame();
	SetKeyState(InputKey_P, false);
	Update();
	CHECK(editor.b_playing);
}

/////////////
/// Open, New level, Save as

// Two levels in the browser.
struct tests_editor_level_fixture_t : tests_editor_fixture_t
{
	tests_editor_ui_t ui;

	tests_editor_level_fixture_t() : ui(&editor)
	{
		editor_ui = &ui;
		string_table = TestsLevelStrings();
		asset_registry = TestsAssets({ { AssetType_Level, "../data/levels/one.level" }, { AssetType_Level, "../data/levels/two.level" } });
		OpenFolder("../data/levels");
	}

	void ClickButton(const char *text)
	{
		ui_box_t *button = TestsEditorFindUIBox(&editor.ui, (char*)text, true);
		REQUIRE(button);
		Click((s32)button->rect.x0 + 5, (s32)button->rect.y0 + 5);
	}
};

TEST_CASE_FIXTURE(tests_editor_level_fixture_t, "Open and New level: asked to the engine; with unsaved changes, twice")
{
	OpenAsset("../data/levels/one.level");
	CHECK(NameEquals(frame.open_level_request, asset_registry->assets[0].path));
	ClickButton("New level");
	CHECK(frame.b_new_level_request);
	CHECK(NameIsNone(frame.open_level_request));

	editor.history.saved = -1; // something is not saved
	Step();
	REQUIRE(editor.b_dirty);
	OpenAsset("../data/levels/one.level");
	CHECK(NameIsNone(frame.open_level_request));
	CHECK(editor.notice.b_discard_warning);
	OpenAsset("../data/levels/one.level");
	CHECK(NameEquals(frame.open_level_request, asset_registry->assets[0].path));

	// Once the warning is gone, it has to warn again.
	editor.notice = {};
	ClickButton("New level");
	CHECK_FALSE(frame.b_new_level_request);
	ClickButton("New level");
	CHECK(frame.b_new_level_request);
}

TEST_CASE_FIXTURE(tests_editor_level_fixture_t, "Save as: only with a name")
{
	ClickButton("Save as");
	CHECK_FALSE(frame.b_save_level_as_request);
	text_format(editor.level_name, sizeof(editor.level_name), "street");
	ClickButton("Save as");
	CHECK(frame.b_save_level_as_request);
	Step();
	CHECK_FALSE(frame.b_save_level_as_request);
}

TEST_CASE_FIXTURE(tests_editor_level_fixture_t, "another level: the editor lets go of the old actors and their history")
{
	SelectFirst();
	transform_t transform = first->transform;
	transform.position.y = 4.0f;
	ActorManagerActorSetTransform(&actor_manager, ActorHandleOf(first), &transform);
	editor.b_changed = true;
	Step();
	REQUIRE_EQ(editor.history.count, 1u);
	PressKey(InputKey_I);
	REQUIRE(EditorIsolatedActor(&editor) == first);

	EditorForgetLevel(&editor);
	CHECK(EditorSelectedActor(&editor) == nullptr);
	CHECK(EditorIsolatedActor(&editor) == nullptr);
	CHECK_EQ(editor.history.count, 0u);
	Step();
	CHECK_FALSE(editor.b_dirty);
}

TEST_CASE_FIXTURE(tests_editor_level_fixture_t, "the game changes level in Play: Stop asks for the one being edited, with its history")
{
	SelectFirst();
	transform_t transform = first->transform;
	transform.position.y = 4.0f;
	ActorManagerActorSetTransform(&actor_manager, ActorHandleOf(first), &transform);
	editor.b_changed = true;
	Step();
	REQUIRE_EQ(editor.history.count, 1u);
	PressKey(InputKey_P);
	REQUIRE(editor.b_playing);

	EditorForgetLevel(&editor); // the engine, when the game's request is done
	ActorManagerDestroyActor(&actor_manager, ActorHandleOf(third));
	BeginFrame();
	SetKeyState(InputKey_P, true);
	Update();
	CHECK_FALSE(editor.b_playing);
	CHECK(frame.b_restore_level_request);
	CHECK_FALSE(frame.b_run_game);
	CHECK_EQ(editor.snapshot->actor_count, 3u);

	EditorForgetLevel(&editor); // the engine again, to put the level back
	CHECK_EQ(editor.history.count, 1u);
	BeginFrame();
	SetKeyState(InputKey_P, false);
	Update();
	CHECK_FALSE(frame.b_restore_level_request);
	CHECK(editor.b_dirty); // as before Play
}

/////////////
/// Play / Stop

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Play: the game runs, without gizmo, outline or picking")
{
	SelectFirst();
	PressKey(InputKey_P);
	REQUIRE(editor.b_playing);

	BeginFrame();
	SetMousePosition(100, 100);
	Update();
	CHECK(frame.b_run_game);
	CHECK_FALSE(frame.b_pick_request);
	CHECK_EQ(frame.selected_entity_id, (u32)ENTITY_ID_NONE);
	CHECK_EQ(frame.debug_draw->vertex_count, 0);

	// While playing, clicks, Tab and Ctrl+S are the game's: the editor does nothing with them.
	Answer(ActorEntityId(third), frame_number);
	Click(100, 100);
	Step();
	PressKey(InputKey_Tab);
	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	Update();
	BeginFrame();
	SetKeyState(InputKey_S, true);
	Update();
	CHECK_FALSE(frame.b_save_request);
	BeginFrame();
	SetKeyState(InputKey_S, false);
	SetKeyState(InputKey_Ctrl, false);
	Update();
	CHECK(EditorSelectedActor(&editor) == first);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Play cooked: a button of its own; the level is made again when it starts and when it ends")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	ui_box_t *button = TestsEditorFindUIBox(&editor.ui, "Play cooked", true);
	REQUIRE(button != nullptr);
	Click((s32)button->rect.x0 + 5, (s32)button->rect.y0 + 5);
	REQUIRE(editor.b_playing);
	CHECK(editor.b_playing_cooked);
	CHECK(frame.b_restore_level_request); // what it uses is looked for again
	Step();
	CHECK_FALSE(frame.b_restore_level_request);
	CHECK(TestsEditorFindUIBox(&editor.ui, "Play cooked", true) == nullptr);

	BeginFrame();
	SetKeyState(InputKey_P, true);
	Update();
	CHECK_FALSE(editor.b_playing);
	CHECK(frame.b_restore_level_request); // though nothing moved: everything exists again
	BeginFrame();
	SetKeyState(InputKey_P, false);
	Update();

	// A normal Play is as always.
	editor.b_playing_cooked = false; // the engine's part (EditorApplyPlayCooked)
	PressKey(InputKey_P);
	REQUIRE(editor.b_playing);
	CHECK_FALSE(editor.b_playing_cooked);
	CHECK_FALSE(frame.b_restore_level_request);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Stop: actors and camera back to how they were at Play, selection kept")
{
	SelectFirst();
	vec3_t camera_target = camera.target;
	f32 camera_zoom = camera.view_height;
	PressKey(InputKey_P);
	REQUIRE(editor.b_playing);

	// The game moves things around.
	transform_t moved = second->transform;
	moved.position = { 9.0f, 2.0f, -3.0f };
	moved.scale = { 2.0f, 2.0f, 2.0f };
	ActorManagerActorSetTransform(&actor_manager, ActorHandleOf(second), &moved);
	CameraPan(&camera, 4.0f, -2.0f);
	CameraZoom(&camera, &CONFIG(&g_tests_engine->shared_data, Engine)->camera, 1.5f);

	PressKey(InputKey_P);
	CHECK_FALSE(editor.b_playing);
	CHECK_VEC3(second->transform.position, 3.0f, 0.0f, 1.0f);
	CHECK_VEC3(second->transform.scale, 1.0f, 1.0f, 1.0f);
	CHECK_VEC3(first->transform.position, 0.0f, 0.0f, 0.0f);
	CHECK_VEC3(camera.target, camera_target.x, camera_target.y, camera_target.z);
	CHECK_EQ(camera.view_height, camera_zoom);

	// Editing again: the selection and its gizmo are back.
	Step();
	CHECK_FALSE(frame.b_run_game);
	CHECK(EditorSelectedActor(&editor) == first);
	CHECK_EQ(frame.selected_entity_id, ActorEntityId(first));
	CHECK(frame.debug_draw->vertex_count > 0);
}

/** The Inspector's field of the level's ambient light (nothing selected). */
static ui_box_t*
TestsEditorAmbientField(ui_state_t *ui, char *channel)
{
	u64 key = UIKeyFromString(TestsEditorPanelKey("Inspector"), "level_lighting");
	return TestsEditorFindUIKey(ui, UIKeyFromString(UIKeyFromString(key, "ambient"), channel));
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the level's ambient light: edited with nothing selected, undone, saved in the level")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	Step();
	TypeInto(TestsEditorAmbientField(&editor.ui, "r"), "0.25");
	CHECK_EQ(lighting.ambient.r, 0.25f);
	CHECK(editor.b_dirty);
	CHECK_EQ(editor.history.count, 1u);
	TypeInto(TestsEditorAmbientField(&editor.ui, "b"), "9");
	CHECK_EQ(lighting.ambient.b, 1.0f);      // 1 at most
	CHECK_EQ(editor.history.count, 1u);      // so nothing changed

	static level_desc_t *captured = TestsNewLevel();
	REQUIRE(LevelCapture(&actor_manager, &camera, &lighting, NAME_NONE, captured));
	CHECK_EQ(captured->lighting.ambient.r, 0.25f);

	// With an actor selected it is still the level's.
	EditorSelect(&editor, first);
	PressCtrlKey(InputKey_Z);
	CHECK_EQ(lighting.ambient.r, 1.0f);
	CHECK(EditorSelectedActor(&editor) == first);
	CHECK_FALSE(editor.b_dirty);
	PressCtrlKey(InputKey_Y);
	CHECK_EQ(lighting.ambient.r, 0.25f);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the camera the level starts with: its zoom typed with nothing selected, within the settings, saved in the level")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	Step();
	u64 column = UIKeyFromString(TestsEditorPanelKey("Inspector"), "level_camera");
	TypeInto(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(column, "view_height")), "12.5");
	CHECK_EQ(camera.view_height, 12.5f);
	CHECK(editor.b_dirty);
	TypeInto(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(UIKeyFromString(column, "target"), "x")), "3");
	CHECK_EQ(camera.target.x, 3.0f);
	TypeInto(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(column, "view_height")), "5000");
	CHECK_EQ(camera.view_height, CAMERA_VIEW_HEIGHT_MAX);

	static level_desc_t *captured = TestsNewLevel();
	REQUIRE(LevelCapture(&actor_manager, &camera, &lighting, NAME_NONE, captured));
	CHECK_EQ(captured->camera.view_height, CAMERA_VIEW_HEIGHT_MAX);
	CHECK_EQ(captured->camera.target.x, 3.0f);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "the level's game mode: its asset, chosen with nothing selected, undone, kept by Play / Stop")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	string_table = TestsLevelStrings();
	asset_registry = TestsAssets({ { AssetType_Mesh, "../data/crate.obj" }, { AssetType_GameMode, "../data/game_modes/explore.asset" },
	                               { AssetType_GameMode, "../data/game_modes/battle.asset" } });
	Step();
	Step();
	u64 dropdown_key = UIKeyFromString(TestsEditorPanelKey("Inspector"), "level_game_mode");
	ui_box_t *dropdown = TestsEditorFindUIKey(&editor.ui, dropdown_key);
	REQUIRE(dropdown);
	CHECK(TestsText(dropdown->text, dropdown->text_length) == "Default (Explore)"); // the real game's (engine_tests uses its types)
	Click((s32)dropdown->rect.x0 + 10, (s32)dropdown->rect.y0 + 5);
	Step();
	u64 popup_key = UIKeyFromString(UIKeyFromString(0, "###ui_popup_root"), "###ui_popup_box");
	REQUIRE(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(popup_key, "###../data/game_modes/explore.asset")));
	CHECK(!TestsEditorFindUIKey(&editor.ui, UIKeyFromString(popup_key, "###../data/crate.obj"))); // only game modes
	ui_box_t *battle = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(popup_key, "###../data/game_modes/battle.asset"));
	REQUIRE(battle);
	Click((s32)battle->rect.x0 + 5, (s32)battle->rect.y0 + 3);
	REQUIRE(!NameIsNone(game_mode));
	CHECK(TestsText(NameText(game_mode)) == "../data/game_modes/battle.asset");
	CHECK(editor.b_dirty);
	Step();
	CHECK_EQ(editor.history.count, 1u);

	static level_desc_t *captured = TestsNewLevel();
	REQUIRE(LevelCapture(&actor_manager, &camera, &lighting, game_mode, captured));
	CHECK(NameEquals(captured->game_mode, game_mode));

	PressCtrlKey(InputKey_Z);
	CHECK(NameIsNone(game_mode));
	CHECK_FALSE(editor.b_dirty);
	PressCtrlKey(InputKey_Y);
	REQUIRE(!NameIsNone(game_mode));
	CHECK(TestsText(NameText(game_mode)) == "../data/game_modes/battle.asset");

	// Play takes it in its copy, Stop puts it back.
	name_t chosen = game_mode;
	PressKey(InputKey_P);
	REQUIRE(editor.b_playing);
	game_mode = NAME_NONE;
	PressKey(InputKey_P);
	CHECK_FALSE(editor.b_playing);
	CHECK(NameEquals(game_mode, chosen));
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Stop with an actor the game spawned: it is not the level's, the level is put back as always")
{
	PressKey(InputKey_P);
	REQUIRE(editor.b_playing);
	transform_t moved = second->transform;
	moved.position = { 9.0f, 2.0f, -3.0f };
	ActorManagerActorSetTransform(&actor_manager, ActorHandleOf(second), &moved);
	transform_t place = TransformIdentity();
	actor_handle_t spawned = ActorManagerCreateActor(&actor_manager, &place); // as ActorManagerSpawnActor leaves it
	REQUIRE(ActorManagerActorAddFlags(&actor_manager, spawned, ActorFlag_Spawned));

	PressKey(InputKey_P);
	CHECK_FALSE(editor.b_playing);
	CHECK_FALSE(frame.b_restore_level_request); // not the whole level again: one actor more is not a change of the level
	CHECK_VEC3(second->transform.position, 3.0f, 0.0f, 1.0f);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Stop puts the level's ambient light back")
{
	lighting.ambient = { 0.1f, 0.2f, 0.3f };
	PressKey(InputKey_P);
	REQUIRE(editor.b_playing);
	lighting.ambient = { 1.0f, 0.0f, 0.0f };
	PressKey(InputKey_P);
	CHECK_EQ(lighting.ambient.r, 0.1f);
	CHECK_EQ(lighting.ambient.g, 0.2f);
	CHECK_EQ(lighting.ambient.b, 0.3f);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "a light's shadows: a checkbox in the Inspector, undone like the rest")
{
	tests_mailbox_fixture_t mailbox_fixture; // own mailbox: the change sends a renderer command
	reserver_t *previous_reserver = g_engine_reserver;
	reserver_t reserver = {};
	reserver.id = -1;
	g_engine_reserver = &reserver;
	light_component_t light = LightComponent();
	ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(second), &light, sizeof(light), ComponentType_Light, TestsEditorNoAttach);
	light_component_t *attached = (light_component_t*)second->components[second->components_num - 1].component;

	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	EditorSelect(&editor, second);
	Step();
	Step();
	ui_box_t *box = TestsEditorFindUIBox(&editor.ui, "shadows", true);
	REQUIRE(box);
	REQUIRE(RenderMailBoxAsignReserver(&reserver));
	Click((s32)((box->rect.x0 + box->rect.x1) * 0.5f), (s32)((box->rect.y0 + box->rect.y1) * 0.5f));
	Step();
	CHECK(attached->light.b_shadows);
	CHECK(editor.b_dirty);
	PressCtrlKey(InputKey_Z);
	CHECK_FALSE(attached->light.b_shadows);
	CHECK_FALSE(editor.b_dirty);
	RenderMailBoxReturnReserver(&reserver);
	g_engine_reserver = previous_reserver;
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Player start: a new actor with a PlayerStart where the camera looks, selected, one undo; its mark selects it; nothing in Play")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	string_table = TestsLevelStrings();
	camera.target = { 2.0f, 0.0f, -1.0f };
	Step();
	ui_box_t *button = TestsEditorFindUIBox(&editor.ui, "Player start", true);
	REQUIRE(button);
	Click((s32)button->rect.x0 + 5, (s32)button->rect.y0 + 5);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 4u);
	actor_t *actor = TestsAliveActor(&actor_manager, 3);
	CHECK(EditorSelectedActor(&editor) == actor);
	player_start_component_t *player_start = ACTOR_FIND_COMPONENT(actor, PlayerStart);
	REQUIRE(player_start);
	CHECK(NameIsNone(player_start->actor_type)); // chosen in the Inspector
	CHECK_VEC3(actor->transform.position, 2.0f, 0.0f, -1.0f);
	CHECK(editor.b_dirty);

	// Nothing selected: only its mark is drawn, and every piece of it selects its actor.
	EditorSelect(&editor, 0);
	Step();
	u32 mark_vertices = frame.debug_draw->vertex_count;
	REQUIRE_GT(mark_vertices, 0u);
	for(u32 idx = 0;
		idx < mark_vertices;
		++idx)
	{
		CHECK_EQ(frame.debug_draw->vertices[idx].pick_id, ActorEntityId(actor));
	}

	PressCtrlKey(InputKey_Z);
	CHECK_EQ(ActorManagerLiveCount(&actor_manager), 3u);
	PressCtrlKey(InputKey_Y);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 4u);
	CHECK(ACTOR_FIND_COMPONENT(TestsAliveActor(&actor_manager, 3), PlayerStart) != nullptr); // redone with its component

	EditorSelect(&editor, 0);
	PressKey(InputKey_P);
	Step();
	CHECK_EQ(frame.debug_draw->vertex_count, 0u); // in the game it is not there to see
	PressKey(InputKey_P);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Camera: a new actor with a Camera where the view is, its mark selects it, and the selected one shows what it sees; nothing in Play")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	string_table = TestsLevelStrings();
	camera.target = { 2.0f, 0.0f, -1.0f };
	Step();
	ui_box_t *button = TestsEditorFindUIBox(&editor.ui, "Camera", true);
	REQUIRE(button);
	Click((s32)button->rect.x0 + 5, (s32)button->rect.y0 + 5);
	REQUIRE_EQ(ActorManagerLiveCount(&actor_manager), 4u);
	actor_t *actor = TestsAliveActor(&actor_manager, 3);
	CHECK(EditorSelectedActor(&editor) == actor);
	camera_component_t *component = ACTOR_FIND_COMPONENT(actor, Camera);
	REQUIRE(component);
	CHECK_EQ((u32)component->mode, (u32)CameraMode_Fixed);
	CHECK_VEC3(actor->transform.position, 2.0f, 0.0f, -1.0f);

	// The mark: a rectangle and its diagonals, from corner to corner. Its second side is the right one, all of it on that side.
	EditorSelect(&editor, 0);
	Step();
	u32 mark_vertices = frame.debug_draw->vertex_count;
	REQUIRE_EQ(mark_vertices, 6u * 6u);
	vec3_t right;
	vec3_t forward;
	CameraGroundAxes(&camera, &right, &forward);
	for(u32 idx = 0;
		idx < mark_vertices;
		++idx)
	{
		debug_vertex_t *vertex = &frame.debug_draw->vertices[idx];
		CHECK_EQ(vertex->pick_id, ActorEntityId(actor));
		if((idx >= 6) && (idx < 12))
		{
			CHECK_GT((vertex->x - 2.0f) * right.x + (vertex->z + 1.0f) * right.z, 0.5f);
		}
	}
	PressKey(InputKey_P);
	Step();
	CHECK_EQ(frame.debug_draw->vertex_count, 0u);
	PressKey(InputKey_P);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "a light has a mark that selects its actor, and the selected one shows its reach; not in Play")
{
	light_component_t light = LightComponent();
	ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(second), &light, sizeof(light), ComponentType_Light, TestsEditorNoAttach);
	Step();
	u32 marker_vertices = frame.debug_draw->vertex_count;
	REQUIRE_GT(marker_vertices, 0u); // nothing is selected: no gizmo, only the mark
	for(u32 idx = 0;
		idx < marker_vertices;
		++idx)
	{
		CHECK_EQ(frame.debug_draw->vertices[idx].pick_id, ActorEntityId(second));
	}

	// Another one selected: the mark and the gizmo. The light's actor: its reach too.
	EditorSelect(&editor, first);
	Step();
	u32 with_gizmo = frame.debug_draw->vertex_count;
	EditorSelect(&editor, second);
	Step();
	CHECK_GT(frame.debug_draw->vertex_count, with_gizmo);
	CHECK_FALSE(frame.debug_draw->b_full);

	// The first isolated: the other's mark is not there.
	EditorSelect(&editor, first);
	PressKey(InputKey_I);
	Step();
	CHECK_EQ(frame.debug_draw->vertex_count, with_gizmo - marker_vertices);
	PressKey(InputKey_I);

	PressKey(InputKey_P);
	Step();
	CHECK_EQ(frame.debug_draw->vertex_count, 0u);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "new game code while playing is a Stop; while editing it changes nothing")
{
	SelectFirst();
	b_game_reloaded = true;
	Step();
	CHECK_FALSE(editor.b_playing);
	CHECK_FALSE(frame.b_run_game);
	b_game_reloaded = false;

	PressKey(InputKey_P);
	REQUIRE(editor.b_playing);
	transform_t moved = second->transform;
	moved.position = { 9.0f, 2.0f, -3.0f };
	ActorManagerActorSetTransform(&actor_manager, ActorHandleOf(second), &moved);

	b_game_reloaded = true;
	Step();
	CHECK_FALSE(editor.b_playing);
	CHECK_FALSE(frame.b_run_game);
	CHECK_VEC3(second->transform.position, 3.0f, 0.0f, 1.0f);
	b_game_reloaded = false;

	// P in that same frame: one Stop, not a Stop and a Play.
	PressKey(InputKey_P);
	REQUIRE(editor.b_playing);
	b_game_reloaded = true;
	BeginFrame();
	SetKeyState(InputKey_P, true);
	Update();
	CHECK_FALSE(editor.b_playing);
	b_game_reloaded = false;
	BeginFrame();
	SetKeyState(InputKey_P, false);
	Update();
	CHECK_FALSE(editor.b_playing);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Play while dragging: the drag is dropped, Stop puts the actor back")
{
	SelectFirst();
	s32 x = 0;
	s32 y = 0;
	TestsEditorPixelOf(&camera, { 0.5f, 0.0f, 0.0f }, &x, &y);
	Answer(EDITOR_PICK_ID_GIZMO_X, frame_number);
	BeginFrame();
	SetMousePosition(x, y);
	Update();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	REQUIRE_EQ(editor.select.drag_axis, (u32)GizmoAxis_X);
	TestsEditorPixelOf(&camera, { 2.0f, 0.0f, 0.0f }, &x, &y);
	BeginFrame();
	SetMousePosition(x, y);
	Update();
	f32 dragged_x = first->transform.position.x;
	REQUIRE(dragged_x > 1.0f);

	PressKey(InputKey_P);
	CHECK_EQ(editor.select.drag_axis, (u32)GizmoAxis_None);
	PressKey(InputKey_P);
	CHECK_EQ(first->transform.position.x, dragged_x); // Stop restores the level as it was at Play, drag included
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	Update();
	CHECK_EQ(first->transform.position.x, dragged_x);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "notices: undo and redo say what they did")
{
	SelectFirst();
	PressCtrlKey(InputKey_Z);
	CHECK(TestsText(editor.notice.text) == "Nothing to undo");
	CHECK_EQ(editor.notice.verbosity, (u32)LogVerbosity_Log);
	PressCtrlKey(InputKey_Y);
	CHECK(TestsText(editor.notice.text) == "Nothing to redo");

	// One edit of each kind, as the Inspector or the gizmo leave it.
	first->name = NameFromText(TestsLevelStrings(), (char*)"crate");
	editor.b_changed = true;
	Step();
	PressCtrlKey(InputKey_Z);
	CHECK(TestsText(editor.notice.text) == "Undo: Rename crate");
	PressCtrlKey(InputKey_Y);
	CHECK(TestsText(editor.notice.text) == "Redo: Rename crate");

	transform_t transform = first->transform;
	transform.position.x += 1.0f;
	ActorManagerActorSetTransform(&actor_manager, ActorHandleOf(first), &transform);
	editor.b_changed = true;
	Step();
	PressCtrlKey(InputKey_Z);
	CHECK(TestsText(editor.notice.text) == "Undo: Move crate");

	transform = first->transform;
	transform.rotation.y += 1.0f;
	ActorManagerActorSetTransform(&actor_manager, ActorHandleOf(first), &transform);
	editor.b_changed = true;
	Step();
	PressCtrlKey(InputKey_Z);
	CHECK(TestsText(editor.notice.text) == "Undo: Rotate crate");

	transform = first->transform;
	transform.scale.y = 3.0f;
	transform.position.z = 3.0f;
	ActorManagerActorSetTransform(&actor_manager, ActorHandleOf(first), &transform);
	editor.b_changed = true;
	Step();
	PressCtrlKey(InputKey_Z);
	CHECK(TestsText(editor.notice.text) == "Undo: Edit crate"); // more than one thing

	PressKey(InputKey_Backspace);
	PressCtrlKey(InputKey_Z);
	CHECK(TestsText(editor.notice.text) == "Undo: Delete crate");

	// A group: one notice, with how many more.
	EditorSelect(&editor, second);
	EditorHistoryGroupBegin(&editor);
	EditorHistoryPushActor(&editor, EditorCommand_ActorCreate, third);
	EditorHistoryPushActor(&editor, EditorCommand_ActorCreate, second);
	EditorHistoryGroupEnd(&editor);
	PressCtrlKey(InputKey_Z);
	CHECK(TestsText(editor.notice.text) == "Undo: Create actor (+1)");
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "notices: drawn for a while, errors longer, and never take the mouse")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	Step();
	u32 without = ui.draw->vertex_count;

	EditorNotify(&editor, LogVerbosity_Log, "Saved %s", "a.level");
	Step();
	CHECK(ui.draw->vertex_count > without);

	// On it (the bottom, in the middle of what the panels leave): the click is the world's.
	BeginFrame();
	f32 left = EDITOR_UI_MARGIN + EDITOR_UI_LIST_WIDTH;
	f32 right = TESTS_EDITOR_WIDTH - EDITOR_UI_PANEL_WIDTH - EDITOR_UI_MARGIN;
	SetMousePosition((s32)((left + right) * 0.5f), TESTS_EDITOR_HEIGHT - (s32)EDITOR_UI_MARGIN - 6);
	Update();
	CHECK_FALSE(frame.b_ui_wants_mouse);
	CHECK(frame.b_pick_request);

	// 120 frames per second.
	for(u32 idx = 0;
		idx < 3 * 120;
		++idx)
	{
		Step();
	}
	CHECK(editor.notice.seconds_left <= 0.0f);
	CHECK_EQ(ui.draw->vertex_count, without);

	EditorNotify(&editor, LogVerbosity_Error, "NOT saved: the file could not be written");
	for(u32 idx = 0;
		idx < 3 * 120;
		++idx)
	{
		Step();
	}
	CHECK(ui.draw->vertex_count > without);

	// Longer than the window: still drawn, from its start.
	EditorNotify(&editor, LogVerbosity_Warning, "%s", TestsRepeat('w', 400).to_cstr());
	CHECK_EQ(cstr_size(editor.notice.text), (u32)(EDITOR_NOTICE_MAX - 1));
	Step();
	CHECK(ui.draw->vertex_count > without);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "quitting without saving: the second Esc only counts while its notice is on screen")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	CHECK_FALSE(EditorUpdateQuitWarning(&editor, false));

	REQUIRE(EditorUpdateQuitWarning(&editor, true));
	CHECK(TestsContains(editor.notice.text, "Esc again quits"));
	Step();
	CHECK(EditorUpdateQuitWarning(&editor, true));

	// It goes away with time.
	for(u32 idx = 0;
		idx < 6 * 120;
		++idx)
	{
		Step();
	}
	CHECK_FALSE(EditorUpdateQuitWarning(&editor, true));

	// And when something else is done meanwhile. After that, it warns again.
	REQUIRE(EditorUpdateQuitWarning(&editor, true));
	PressCtrlKey(InputKey_Z);
	CHECK_FALSE(EditorUpdateQuitWarning(&editor, true));
	CHECK(TestsText(editor.notice.text) == "Nothing to undo");
	CHECK(EditorUpdateQuitWarning(&editor, true));
	CHECK(TestsContains(editor.notice.text, "Esc again quits"));
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "notices: a new one leaves the others over it; the same one again does not, nor one that asked to press again")
{
	EditorNotify(&editor, LogVerbosity_Log, "one");
	EditorNotify(&editor, LogVerbosity_Error, "two");
	EditorNotify(&editor, LogVerbosity_Error, "two");
	CHECK(TestsText(editor.notice.text) == "two");
	CHECK(TestsText(editor.notice.before[0].text) == "one");
	CHECK_EQ(editor.notice.before[0].verbosity, (u32)LogVerbosity_Log);
	CHECK(editor.notice.before[1].seconds_left <= 0.0f);

	REQUIRE(EditorUpdateQuitWarning(&editor, true));
	CHECK(TestsText(editor.notice.before[0].text) == "two");
	EditorNotify(&editor, LogVerbosity_Log, "three");
	CHECK(TestsText(editor.notice.before[0].text) == "two"); // not "Esc again quits": it does not any more
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Log panel: select lines and copy them")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	editor.log_first_line = LogLinesWritten(); // the other tests' lines
	PressKey(InputKey_F1);
	u32 first_number = LogLinesWritten();
	for(u32 idx = 0; idx < 5; ++idx)
	{
		LogWrite(LogActor, (idx == 2) ? LogVerbosity_Error : LogVerbosity_Log, "line %u", idx);
	}
	Step();
	Step();
	s32 x = 0;
	s32 y[EDITOR_LOG_ROWS] = {};
	for(u32 row = 0; row < EDITOR_LOG_ROWS; ++row)
	{
		char key[32];
		text_format(key, sizeof(key), "###log_row_%u", row);
		ui_box_t *box = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(TestsEditorPanelKey((char*)"Log"), key));
		REQUIRE(box);
		x = (s32)box->rect.x0 + 20;
		y[row] = (s32)((box->rect.y0 + box->rect.y1) * 0.5f);
	}

	// Ctrl+C with nothing selected: nothing.
	auto copy = [&]()
	{
		BeginFrame();
		SetKeyState(InputKey_Ctrl, true);
		SetKeyState(InputKey_C, true);
		Update();
		string_t text = TestsText(frame.log_copy, frame.log_copy_length);
		BeginFrame();
		SetKeyState(InputKey_C, false);
		SetKeyState(InputKey_Ctrl, false);
		Update();
		return text;
	};
	CHECK(copy() == "");

	Click(x, y[1]);
	CHECK(copy() == "[LogActor] line 1");

	// Shift+click: up to there. Upwards too.
	SetKeyState(InputKey_Shift, true);
	Click(x, y[3]);
	SetKeyState(InputKey_Shift, false);
	CHECK(copy() == "[LogActor] line 1" PLATFORM_LINE_END "[LogActor] Error: line 2" PLATFORM_LINE_END "[LogActor] line 3");
	SetKeyState(InputKey_Shift, true);
	Click(x, y[0]);
	SetKeyState(InputKey_Shift, false);
	CHECK(copy() == "[LogActor] line 0" PLATFORM_LINE_END "[LogActor] line 1");

	// Dragging, past the last line: up to the last one. A new line does not change it, nor is the world touched.
	BeginFrame();
	SetMousePosition(x, y[3]);
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	BeginFrame();
	SetMousePosition(x, TESTS_EDITOR_HEIGHT - 1);
	Update();
	CHECK_FALSE(frame.b_pick_request);
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	Update();
	LOG(LogActor, Log, "later");
	Step();
	CHECK_EQ(editor.log_select_from, first_number + 3);
	CHECK_EQ(editor.log_select_to, first_number + 4);
	CHECK(copy() == "[LogActor] line 3" PLATFORM_LINE_END "[LogActor] line 4");

	// Copy all: what passes the filters.
	editor.log_verbosity = LogVerbosity_Error;
	Step();
	ui_box_t *all = TestsEditorFindUIBox(&editor.ui, (char*)"Copy all", true);
	REQUIRE(all);
	s32 all_x = (s32)all->rect.x0 + 5;
	s32 all_y = (s32)all->rect.y0 + 5;
	BeginFrame();
	SetMousePosition(all_x, all_y);
	SetMouseButtonState(MouseButton_Left, true);
	Update();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	Update();
	REQUIRE_EQ(frame.log_copy_lines, 1u);
	CHECK(TestsText(frame.log_copy, frame.log_copy_length) == "[LogActor] Error: line 2");
	editor.log_verbosity = LogVerbosity_Verbose;

	// An empty row: nothing selected.
	Step();
	Click(x, y[EDITOR_LOG_ROWS - 1]);
	CHECK_FALSE(editor.b_log_selected);
}

/////////////
/// The brush

#define TESTS_BRUSH_FOLDER "engine_tests_brush.tmp"

/** A floor of 8 x 8 (the first actor), its top at y = 0, and an engine that makes the shape files that are asked for. */
struct tests_brush_fixture_t : tests_editor_fixture_t
{
	tests_addon_shapes_t shapes;
	tests_mailbox_fixture_t mailbox_fixture; // attaching an addon sends renderer commands
	reserver_t *previous_reserver;
	reserver_t reserver;
	name_t files[8]; // made by the test: deleted at the end
	u32 file_count;

	tests_brush_fixture_t()
	{
		previous_reserver = g_engine_reserver;
		reserver.id = -1;
		g_engine_reserver = &reserver;
		REQUIRE(RenderMailBoxAsignReserver(&reserver));
		file_count = 0;
		string_table = TestsLevelStrings();
		asset_registry = TestsAssets({ { AssetType_Level, "../data/levels/one.level" } });

		transform_t transform = TransformIdentity();
		transform.position = { 0.0f, -0.1f, 0.0f };
		transform.scale = { 4.0f, 0.1f, 4.0f };
		first->transform = transform;
		AttachCube(first);
		SelectFirst();
		PressKey(InputKey_B);
		REQUIRE(editor.mode == EditorMode_Brush);
	}

	~tests_brush_fixture_t()
	{
		for(u32 idx = 0;
			idx < file_count;
			++idx)
		{
			PlatformDeleteFile((char*)NameText(files[idx]));
		}
		TestsRemoveDirectory((char*)TESTS_BRUSH_FOLDER);
		g_engine_reserver = previous_reserver;
	}

	void AttachCube(actor_t *actor)
	{
		mesh_component_t mesh = {};
		mesh.min = { -1.0f, -1.0f, -1.0f };
		mesh.max = { 1.0f, 1.0f, 1.0f };
		REQUIRE(ActorManagerActorAttachComponent(&actor_manager, ActorHandleOf(actor), &mesh, sizeof(mesh), ComponentType_Mesh, TestsEditorNoAttach));
	}

	// The pixel where this point of the world is seen.
	void MouseAt(vec3_t point)
	{
		ray_t corner = CameraScreenRay(&camera, 0, 0, TESTS_EDITOR_WIDTH, TESTS_EDITOR_HEIGHT);
		vec3_t right = Vec3Sub(CameraScreenRay(&camera, 1000, 0, TESTS_EDITOR_WIDTH, TESTS_EDITOR_HEIGHT).origin, corner.origin);
		vec3_t down = Vec3Sub(CameraScreenRay(&camera, 0, 1000, TESTS_EDITOR_WIDTH, TESTS_EDITOR_HEIGHT).origin, corner.origin);
		vec3_t to_point = Vec3Sub(point, corner.origin);
		SetMousePosition((s32)(Vec3Dot(to_point, right) / Vec3Dot(right, right) * 1000.0f + 0.5f),
		                 (s32)(Vec3Dot(to_point, down) / Vec3Dot(down, down) * 1000.0f + 0.5f));
	}

	// A frame, and what EditorRunFrame does after it.
	void UpdateWithEngine()
	{
		Update();
		if(frame.new_shape_request != EditorNewShape_None)
		{
			char name[64];
			addon_shape_t *copy_from = EditorBrushNewShape(&editor, frame.new_shape_request, name, sizeof(name));
			name_t file = AddonShapesNew(&shapes.addon_shapes, (char*)TESTS_BRUSH_FOLDER, name, copy_from);
			REQUIRE(!NameIsNone(file));
			files[file_count++] = file;
			asset_t *asset = &asset_registry->assets[asset_registry->count++]; // the scan
			*asset = {};
			asset->type = AssetType_AddonShape;
			asset->path = file;
			asset->name = EditorFileName(NameText(file));
			EditorBrushShapeReady(&editor, frame.new_shape_request, file);
		}
	}

	void Stroke(vec3_t from, vec3_t to)
	{
		BeginFrame();
		MouseAt(from);
		SetMouseButtonState(MouseButton_Left, true);
		UpdateWithEngine();
		for(u32 step = 1;
			step <= 10;
			++step)
		{
			f32 at = (f32)step / 10.0f;
			BeginFrame();
			MouseAt({ from.x + (to.x - from.x) * at, from.y, from.z + (to.z - from.z) * at });
			UpdateWithEngine();
		}
		BeginFrame();
		SetMouseButtonState(MouseButton_Left, false);
		UpdateWithEngine();
		Step();
	}

	addon_component_t *Addon(actor_t *actor)
	{
		for(u32 idx = 0;
			idx < actor->components_num;
			++idx)
		{
			if(actor->components[idx].type == ComponentType_Addon)
			{
				return (addon_component_t*)actor->components[idx].component;
			}
		}
		return 0;
	}

	f32 Water(f32 x, f32 z)
	{
		return AddonAt(&shapes.addon_shapes, &actor_manager, { x, 0.0f, z }, AddonEffect_Water);
	}
};

TEST_CASE_FIXTURE(tests_brush_fixture_t, "brush: the first stroke makes the addon and its file; it is one undo, and the next one another")
{
	first->name = NameFromText(string_table, (char*)"floor");
	LevelActorCapture(first, &editor.selected_before);
	transform_t before = first->transform;
	Stroke({ 0.0f, 0.0f, 0.0f }, { 2.0f, 0.0f, 0.0f });
	REQUIRE(Addon(first) != nullptr);
	CHECK(TestsText(NameText(Addon(first)->shape)) == TESTS_BRUSH_FOLDER "/floor_Water.asset");
	CHECK_EQ(Water(1.0f, 0.0f), 1.0f);
	CHECK_EQ(Water(1.0f, 2.0f), 0.0f);
	CHECK(bytes_compare(&before, &first->transform, sizeof(before))); // painting moves nothing
	CHECK(EditorSelectedActor(&editor) == first);
	CHECK_EQ(editor.history.count, 2u); // the component and the stroke...
	CHECK(editor.b_dirty);

	Stroke({ 0.0f, 0.0f, 3.0f }, { 1.0f, 0.0f, 3.0f });
	CHECK_EQ(file_count, 1u); // the same shape
	CHECK_EQ(Water(0.5f, 3.0f), 1.0f);

	PressCtrlKey(InputKey_Z);
	CHECK_EQ(Water(0.5f, 3.0f), 0.0f);
	CHECK_EQ(Water(1.0f, 0.0f), 1.0f);
	PressCtrlKey(InputKey_Z); // ... go together
	CHECK(Addon(first) == nullptr);
	CHECK_EQ(editor.history.position, 0u);
	CHECK_FALSE(editor.b_dirty);

	PressCtrlKey(InputKey_Y);
	REQUIRE(Addon(first) != nullptr);
	CHECK_EQ(Water(1.0f, 0.0f), 1.0f);
	CHECK_EQ(Water(0.5f, 3.0f), 0.0f);
	PressCtrlKey(InputKey_Y);
	CHECK_EQ(Water(0.5f, 3.0f), 1.0f);
}

TEST_CASE_FIXTURE(tests_brush_fixture_t, "brush: it paints where the mouse is, also on an actor that is turned around and on top of a crate")
{
	transform_t transform = first->transform;
	transform.position = { 1.0f, 0.5f, -1.0f };
	transform.rotation = { 0.0f, 0.7f, 0.0f };
	transform.scale = { 2.0f, 0.5f, 3.0f };
	first->transform = transform;
	editor.brush.brush.radius = 0.3f;
	Stroke({ 1.5f, 1.0f, -1.5f }, { 1.6f, 1.0f, -1.5f });
	CHECK_EQ(AddonAt(&shapes.addon_shapes, &actor_manager, { 1.55f, 1.0f, -1.5f }, AddonEffect_Water), 1.0f);
	CHECK_EQ(AddonAt(&shapes.addon_shapes, &actor_manager, { 1.0f, 1.0f, -1.0f }, AddonEffect_Water), 0.0f);
}

TEST_CASE_FIXTURE(tests_brush_fixture_t, "brush: off the actor a click selects; nothing is painted in Play, nor erased where there is nothing")
{
	u32 commands = editor.history.count;
	Stroke({ 8.0f, 0.0f, 0.0f }, { 2.0f, 0.0f, 0.0f });
	CHECK(Addon(first) == nullptr);
	CHECK_NE(editor.pending_click_frame, 0u); // waits for what is there
	Answer(ENTITY_ID_NONE, frame_number);
	Step();
	CHECK(EditorSelectedActor(&editor) == nullptr);
	CHECK_EQ(editor.mode, (u32)EditorMode_Brush);
	b_answer = false;

	SelectFirst();
	editor.brush.brush.b_erase = true;
	Stroke({ 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f });
	CHECK_EQ(file_count, 0u);
	CHECK(TestsContains(editor.notice.text, (char*)"Nothing to erase"));

	editor.brush.brush.b_erase = false;
	PressKey(InputKey_P);
	REQUIRE(editor.b_playing);
	Stroke({ 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f });
	PressKey(InputKey_P);
	CHECK(Addon(first) == nullptr);
	CHECK_EQ(editor.history.count, commands);

	PressKey(InputKey_B);
	CHECK_EQ(editor.mode, (u32)EditorMode_Select);
	Stroke({ 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f });
	CHECK(Addon(first) == nullptr);
}

TEST_CASE_FIXTURE(tests_brush_fixture_t, "brush: erasing, and Ctrl + wheel for its size without moving the camera")
{
	Stroke({ -2.0f, 0.0f, 0.0f }, { 2.0f, 0.0f, 0.0f });
	editor.brush.brush.b_erase = true;
	editor.brush.brush.hardness = 1.0f;
	Stroke({ 0.0f, 0.0f, 0.0f }, { 0.1f, 0.0f, 0.0f });
	CHECK_EQ(Water(0.0f, 0.0f), 0.0f);
	CHECK_EQ(Water(-2.0f, 0.0f), 1.0f);
	PressCtrlKey(InputKey_Z);
	CHECK_EQ(Water(0.0f, 0.0f), 1.0f);

	f32 radius = editor.brush.brush.radius;
	f32 view_height = camera.view_height;
	BeginFrame();
	SetKeyState(InputKey_Ctrl, true);
	AddMouseWheel(2.0f);
	Update();
	BeginFrame();
	SetKeyState(InputKey_Ctrl, false);
	Update();
	CHECK(editor.brush.brush.radius == doctest::Approx(radius * 1.2f));
	CHECK_EQ(camera.view_height, view_height);
}

TEST_CASE_FIXTURE(tests_brush_fixture_t, "brush: a duplicate shares the shape until it is made unique")
{
	Stroke({ 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f });
	PressCtrlKey(InputKey_D);
	actor_t *copy = EditorSelectedActor(&editor);
	REQUIRE(copy != first);
	REQUIRE(Addon(copy) != nullptr);
	CHECK(NameEquals(Addon(copy)->shape, Addon(first)->shape));
	// The test's mesh is not a file: the copy does not get its box from the importer.
	((mesh_component_t*)copy->components[0].component)->min = { -1.0f, -1.0f, -1.0f };
	((mesh_component_t*)copy->components[0].component)->max = { 1.0f, 1.0f, 1.0f };

	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	Step();
	u64 brush_key = UIKeyFromString(TestsEditorPanelKey("Inspector"), "###brush");
	ui_box_t *unique = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(brush_key, "###brush_unique"));
	REQUIRE(unique != nullptr);
	BeginFrame();
	SetMousePosition((s32)unique->rect.x0 + 3, (s32)unique->rect.y0 + 3);
	SetMouseButtonState(MouseButton_Left, true);
	UpdateWithEngine();
	BeginFrame();
	SetMouseButtonState(MouseButton_Left, false);
	UpdateWithEngine();
	Step();
	editor_ui = 0;
	REQUIRE(!NameEquals(Addon(copy)->shape, Addon(first)->shape));

	addon_shape_t *original = AddonShapesShapeOf(&shapes.addon_shapes, Addon(first)->shape_handle);
	addon_shape_t *own = AddonShapesShapeOf(&shapes.addon_shapes, Addon(copy)->shape_handle);
	REQUIRE(own != nullptr);
	CHECK_EQ(own->stroke_count, 1u); // with what it had
	Stroke({ 0.0f, 0.0f, 2.0f }, { 1.0f, 0.0f, 2.0f });
	CHECK_EQ(own->stroke_count, 2u);
	CHECK_EQ(original->stroke_count, 1u);

	PressCtrlKey(InputKey_Z);
	PressCtrlKey(InputKey_Z);
	CHECK(NameEquals(Addon(copy)->shape, Addon(first)->shape));
}

TEST_CASE_FIXTURE(tests_brush_fixture_t, "brush: opening another level loses what was painted and not saved")
{
	Stroke({ 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f });
	name_t file = Addon(first)->shape;
	REQUIRE(AddonShapesSave(&shapes.addon_shapes));
	Stroke({ 0.0f, 0.0f, 2.0f }, { 1.0f, 0.0f, 2.0f });
	EditorForgetLevel(&editor);
	addon_shape_t *shape = AddonShapesShapeOf(&shapes.addon_shapes, AddonShapesGet(&shapes.addon_shapes, file));
	REQUIRE(shape != nullptr);
	CHECK_EQ(shape->stroke_count, 1u);
}

TEST_CASE_FIXTURE(tests_brush_fixture_t, "an addon's effect is picked from a list in the Inspector")
{
	Stroke({ 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f });
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	Step();
	Step();
	string_t actor_key_text = TestsFormat("###actor_%u", first->id);
	u64 actor_key = UIKeyFromString(TestsEditorPanelKey("Inspector"), (char*)actor_key_text.to_cstr());
	u64 component_key = UIKeyFromString(actor_key, "###component_1");
	ui_box_t *effect = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(component_key, "effect"));
	REQUIRE(effect != nullptr);
	CHECK(TestsText(effect->text, effect->text_length) == "Water");
	Click((s32)effect->rect.x0 + 3, (s32)effect->rect.y0 + 3);
	Step();
	u64 list_key = UIKeyFromString(UIKeyFromString(0, "###ui_popup_root"), "###ui_popup_box");
	ui_box_t *blood = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(list_key, "Blood"));
	REQUIRE(blood != nullptr);
	CHECK(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(list_key, "Num")) == nullptr);
	Click((s32)blood->rect.x0 + 3, (s32)blood->rect.y0 + 3);
	Step();
	CHECK_EQ((u32)Addon(first)->effect, (u32)AddonEffect_Blood);
	CHECK(editor.b_dirty);
}

TEST_CASE_FIXTURE(tests_editor_fixture_t, "Settings: the configuration in the Inspector's place; saved, a Live field is used at once and a Restart one waits")
{
	tests_editor_ui_t ui(&editor);
	editor_ui = &ui;
	config_t *config = g_tests_engine->config;
	config_category_t *engine = &config->categories[ConfigCategory_Engine];
	// The tests' config has no file: one for this test, and everything as it was at the end.
	static engine_config_t running_before;
	static engine_config_t file_before;
	running_before = config->engine;
	file_before = config->engine_file;
	char path_before[PLATFORM_MAX_PATH];
	bytes_copy(path_before, engine->path, sizeof(path_before));
	text_format(engine->path, sizeof(engine->path), (char*)"engine_tests_settings.tmp");

	OpenSettings();
	REQUIRE(editor.b_settings_open);
	Step();
	u64 column = UIKeyFromString(TestsEditorPanelKey("Inspector"), "###settings_0");
	ui_box_t *fps = TestsEditorFindUIKey(&editor.ui, UIKeyFromString(UIKeyFromString(column, "frame"), "target_fps"));
	REQUIRE(fps != nullptr);
	TypeInto(fps, "90");
	CHECK_EQ(config->engine_file.frame.target_fps, 90u);
	CHECK_EQ(config->engine.frame.target_fps, 60u); // not saved yet
	CHECK(editor.b_settings_dirty[ConfigCategory_Engine]);
	TypeInto(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(UIKeyFromString(column, "frame"), "target_fps")), "5");
	CHECK_EQ(config->engine_file.frame.target_fps, 15u); // its least
	TypeInto(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(UIKeyFromString(column, "frame"), "target_fps")), "90");
	TypeInto(TestsEditorFindUIKey(&editor.ui, UIKeyFromString(UIKeyFromString(column, "window"), "width")), "800");
	Step();
	u32 pending = 0;
	u32 keyed = 0;
	TestsEditorCountTreeText(editor.ui.root, (char*)"window.width: at the next start", &pending, &keyed); // keyless: only in the tree
	CHECK_EQ(pending, 1u);

	// Another tab and back: still not saved.
	editor.settings_category = ConfigCategory_Game;
	Step();
	CHECK_FALSE(editor.b_settings_dirty[ConfigCategory_Game]);
	editor.settings_category = ConfigCategory_Engine;
	Step();
	CHECK(editor.b_settings_dirty[ConfigCategory_Engine]);

	ClickText("Save");
	CHECK_FALSE(editor.b_settings_dirty[ConfigCategory_Engine]);
	CHECK_EQ(config->engine.frame.target_fps, 90u);    // Live: at once
	CHECK_EQ(config->engine.window.width, 0u); // Restart: the next start
	SCRATCH_ARENA(&g_memory.transient);
	buffer_t file = {};
	REQUIRE(PlatformReadFile(temp_arena, (char*)"engine_tests_settings.tmp", &file));
	string_t saved = TestsText(file);
	CHECK(TestsContains(saved.to_cstr(), "target_fps 90"));
	CHECK(TestsContains(saved.to_cstr(), "width 800"));

	OpenSettings(); // again: closes it
	CHECK_FALSE(editor.b_settings_open);

	PlatformDeleteFile((char*)"engine_tests_settings.tmp");
	bytes_copy(engine->path, path_before, sizeof(path_before));
	config->engine = running_before;
	config->engine_file = file_before;
}

/////////////
/// Arrays in the properties (EditorDrawEditableProperties): a list, filled through the empty one after the used ones

/* EditorDrawEditableProperties alone in a panel, over a tests_arrays_t (weights[4], lines[3], names[2]). */
struct tests_editable_arrays_t
{
	tests_ui_t window;
	tests_arrays_types_scope_t arrays_types;
	u32 arrays_type;
	tests_arrays_t data;
	b32 b_changed;     // in any frame since it was cleared
	b32 b_skip_arrays; // as the Data Asset Inspector draws its own fields

	tests_editable_arrays_t()
	{
		arrays_type = TestsArraysMetaType((char*)"tests_arrays_t");
		data = {};
		data.weights[0] = 1.0f;
		data.weights[1] = 2.0f;
		data.weights[2] = 3.0f;
		b_changed = false;
		b_skip_arrays = false;
		Frame();
	}

	void Frame()
	{
		window.Begin();
		ui_rect_t rect = { 8.0f, 8.0f, 790.0f, 8.0f };
		UIPanelBegin(&window.ui, "Properties", rect);
		editor_property_context_t context = {};
		context.string_table = TestsLevelStrings();
		context.b_skip_arrays = b_skip_arrays;
		if(EditorDrawEditableProperties(&window.ui, arrays_type, &data, &context))
		{
			b_changed = true;
		}
		UIPanelEnd(&window.ui);
		window.End();
	}

	/** The n-th box (from the top) showing this text: the buttons of the rows of an array have the same text. */
	ui_box_t *Nth(char *text, u32 n)
	{
		ui_box_t *found[16] = {};
		u32 count = 0;
		for(u32 idx = 0;
			(idx < UI_MAX_BOXES) && (count < ArrayCount(found));
			++idx)
		{
			ui_box_t *box = &window.ui.boxes[idx];
			if(box->b_in_use && (box->flags & UIBoxFlag_Clickable) && (TestsText(box->text, box->text_length) == text))
			{
				// In order from the top.
				u32 at = count++;
				while((at > 0) && (found[at - 1]->rect.y0 > box->rect.y0))
				{
					found[at] = found[at - 1];
					--at;
				}
				found[at] = box;
			}
		}
		return (n < count) ? found[n] : 0;
	}

	void Click(ui_box_t *box)
	{
		REQUIRE(box);
		window.MoveMouse(box->rect.x0 + 3.0f, box->rect.y0 + 3.0f);
		window.Press();
		Frame();
		window.Release();
		Frame();
		Frame(); // what the click did is acted on after drawing: seen in the next frame
	}
};

TEST_CASE_FIXTURE(tests_editable_arrays_t, "an array in the properties: how full it is, its used elements and the empty one to fill in")
{
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"weights (3/4)", false) != nullptr);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"lines (0/3)", false) != nullptr);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"1 (new)", false) != nullptr); // lines: the empty one to fill in
	CHECK(Nth((char*)"Delete", 2) != nullptr);  // one per used weight...
	CHECK(Nth((char*)"Delete", 3) == nullptr);  // ... none for the empty one, nor for the empty arrays
	CHECK(Nth((char*)"Up", 0) != nullptr);      // the second and the third
	CHECK(Nth((char*)"Up", 2) == nullptr);
	CHECK_FALSE(b_changed);
}

TEST_CASE_FIXTURE(tests_editable_arrays_t, "an array in the properties: up, down, delete (the ones after move up, the last one empty)")
{
	Click(Nth((char*)"Up", 1)); // the third
	CHECK(b_changed);
	CHECK(data.weights[1] == 3.0f);
	CHECK(data.weights[2] == 2.0f);

	Click(Nth((char*)"Down", 0)); // the first
	CHECK(data.weights[0] == 3.0f);
	CHECK(data.weights[1] == 1.0f);

	Click(Nth((char*)"Delete", 0));
	CHECK(data.weights[0] == 1.0f);
	CHECK(data.weights[1] == 2.0f);
	CHECK(data.weights[2] == 0.0f);
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"weights (2/4)", false) != nullptr);

	// Full: no empty one to fill in.
	data.weights[2] = 1.0f;
	data.weights[3] = 1.0f;
	Frame();
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"weights (4/4)", false) != nullptr);
	CHECK(Nth((char*)"Delete", 3) != nullptr); // the four used ones...
	CHECK(Nth((char*)"Delete", 4) == nullptr); // ... and no empty one after them
}

TEST_CASE_FIXTURE(tests_editable_arrays_t, "the Data Asset Inspector's own fields leave the arrays out: they are its lists")
{
	b_skip_arrays = true;
	Frame();
	Frame(); // the boxes of the frame before are gone
	CHECK(TestsEditorFindUIBox(&window.ui, (char*)"weights (3/4)", false) == nullptr);
	CHECK(Nth((char*)"Delete", 0) == nullptr);
}

TEST_SUITE_END();

#endif // WITH_EDITOR
