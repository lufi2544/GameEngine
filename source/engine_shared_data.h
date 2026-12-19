/* date = January 26th 2026 0:08 pm */

/* What the engine shares: with the render thread (only mesh_import_data) and with the game (game.dll gets it on every call,
 * game_api.h): the subsystems. Not the engine's memory: the engine uses g_memory, the game does not know about it.
 * Only types and inline functions on data: game.dll includes it. */

#include "subsystem.h"

struct mesh_t;


// TODO Find a better place for this.
struct mesh_import_data_t
{
	volatile s32 pending_importing_meshes; // ++ engine thread, -- render thread: atomics only
};

struct engine_shared_data_t
{
	mesh_import_data_t mesh_import_data; // the render thread reads this, nothing else
	subsystem_collection_t subsystems;   // engine thread only: SUBSYSTEM(shared_data, X) (subsystem.h)
};

/** SUBSYSTEM's: the subsystem of this type, 0 if shared_data is 0 or it was not started. */
global_f void*
SubsystemGet(engine_shared_data_t *shared_data, u32 type)
{
	if(!shared_data || (type >= Subsystem_Num))
	{
		return 0;
	}
	return shared_data->subsystems.subsystems[type];
}
