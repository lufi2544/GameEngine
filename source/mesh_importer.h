
/* date = May 15th 2026 4:53 pm */

struct face_t;
struct texture_uv_t;

/** What a .obj says (mesh_importer.cpp), in the geometry memory until the render thread has made the GPU's copy. */
struct mesh_importer_data_t
{
	vec3_t *verteces;
	face_t *faces;
	texture_uv_t *uv_coords;

	u32 vertex_num;
	u32 face_num;
	u32 uv_coords_num;
};
