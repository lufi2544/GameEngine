
/* Test alley for 0.2: a floor of 8x8 tiles, two walls in an L at the back and a few crates.
 * Units: 1 world unit = 1 tile. The floor top is at y = 0 and the tiles go from -4 to 4 in x and z.
 * The camera looks from +x +z, so the walls are on the far sides (-x, -z) and never hide the floor. */
struct scene_object_desc_t
{
	const char *mesh;
	const char *texture;
	vec3_t position;  // centre of the object
	vec3_t half_size; // the cube mesh goes from -1 to 1, so its scale is half the size of the object
};

#define SCENE_CUBE "../data/cube_simple_uv.obj"

static const scene_object_desc_t k_test_alley[] =
{
	// floor slab, its top face at y = 0
	{ SCENE_CUBE, "../data/floor_tiles.png", {  0.0f,  -0.1f,  0.0f  }, { 4.0f,  0.1f,  4.0f  } },
	
	// back walls (3 units tall)
	{ SCENE_CUBE, "../data/wall_bricks.png", {  0.0f,   1.5f, -4.25f }, { 4.0f,  1.5f,  0.25f } },
	{ SCENE_CUBE, "../data/wall_bricks.png", { -4.25f,  1.5f,  0.0f  }, { 0.25f, 1.5f,  4.0f  } },
	
	// crates, each one on a tile centre (tiles are centred at .5)
	{ SCENE_CUBE, "../data/crate.png",       { -2.5f,   0.45f, -2.5f }, { 0.45f, 0.45f, 0.45f } },
	{ SCENE_CUBE, "../data/crate.png",       {  1.5f,   0.45f, -0.5f }, { 0.45f, 0.45f, 0.45f } },
	{ SCENE_CUBE, "../data/crate.png",       {  1.5f,   0.45f,  0.5f }, { 0.45f, 0.45f, 0.45f } },
	{ SCENE_CUBE, "../data/crate.png",       { -0.5f,   0.45f,  2.5f }, { 0.45f, 0.45f, 0.45f } },
	{ SCENE_CUBE, "../data/crate.png",       { -0.5f,   1.35f,  2.5f }, { 0.45f, 0.45f, 0.45f } }, // stacked
};
static_assert(ArrayCount(k_test_alley) <= MAX_ACTORS, "The test alley needs more actors than MAX_ACTORS");

#define TEST_ALLEY_VIEW_HEIGHT 14.0f // zoom that frames the 8x8 alley

global_f void
ApplicationInit(engine_shared_data_t *engine_data)
{
	// Isometric camera looking at the centre of the alley.
	CameraIsometricInit(g_engine_camera, { 0.0f, 0.0f, 0.0f });
	g_engine_camera->view_height = TEST_ALLEY_VIEW_HEIGHT;
	
	for(u32 idx = 0;
		idx < ArrayCount(k_test_alley);
		++idx)
	{
		const scene_object_desc_t *desc = &k_test_alley[idx];
		
		transform_t transform = TransformIdentity();
		transform.position = desc->position;
		transform.scale = desc->half_size;
		
		actor_t *actor = ActorManagerCreateActor(&g_engine->managers.actor_manager, &transform, 5);
		if(!actor)
		{
			MAYORANA_LOG("ApplicationInit: out of actors at scene object %u", idx);
			break;
		}
		
		mesh_component_t mesh_component = MeshComponent();
		mesh_component.file_name = StringTableRequestString(&engine_data->string_table, desc->mesh);
		mesh_component.texture_name = StringTableRequestString(&engine_data->string_table, desc->texture);
		ATTACH_COMPONENT(actor, mesh_component_t, mesh_component, ComponentType_Mesh);
	}
}

#define CAMERA_PAN_SPEED  0.6f // screen heights per second, so panning feels the same at every zoom
#define CAMERA_ZOOM_SPEED 1.5f // relative zoom change per second (compounded: about x4.5 per second when held)

/** WASD / arrows move the camera over the map, Q / E zoom out / in. */
internal_f void
ApplicationUpdateCamera(camera_t *camera, f32 dt)
{
	f32 right = 0.0f;
	f32 forward = 0.0f;
	
	if(IsKeyPressed(InputKey_D) || IsKeyPressed(InputKey_Right))
	{
		right += 1.0f;
	}
	if(IsKeyPressed(InputKey_A) || IsKeyPressed(InputKey_Left))
	{
		right -= 1.0f;
	}
	if(IsKeyPressed(InputKey_W) || IsKeyPressed(InputKey_Up))
	{
		forward += 1.0f;
	}
	if(IsKeyPressed(InputKey_S) || IsKeyPressed(InputKey_Down))
	{
		forward -= 1.0f;
	}
	
	f32 pan = CAMERA_PAN_SPEED * camera->view_height * dt;
	CameraPan(camera, right * pan, forward * pan);
	
	if(IsKeyPressed(InputKey_Q))
	{
		CameraZoom(camera, 1.0f + CAMERA_ZOOM_SPEED * dt);
	}
	if(IsKeyPressed(InputKey_E))
	{
		CameraZoom(camera, 1.0f / (1.0f + CAMERA_ZOOM_SPEED * dt));
	}
}

global_f void
ApplicationUpdate(engine_shared_data_t *engine_data, f32 dt)
{
	ApplicationUpdateCamera(g_engine_camera, dt);
}

global_f void
ApplicationShutDown(engine_shared_data_t *engine_data)
{
	
}