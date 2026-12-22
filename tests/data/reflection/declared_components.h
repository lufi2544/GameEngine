/* Read by the reflection tests: an engine's components. */

MY_STRUCT(Component=Mesh)
struct tests_mesh_t
{
	MY_PROPERTY()
	u32 vertex_count;
};

MY_STRUCT(Component=Light)
struct tests_light_t
{
	MY_PROPERTY()
	f32 radius;
};
