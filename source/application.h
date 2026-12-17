/* date = January 26th 2026 4:25 pm */

#include "application_components.h"

struct engine_shared_data_t;

/** Loads the starting scene (--scene). Returns false if it could not be loaded: the game then runs with an empty map. */
global_f b32
ApplicationInit(engine_shared_data_t *engine_data);


global_f void
ApplicationUpdate(engine_shared_data_t *engine_data, f32 dt);



global_f void
ApplicationShutDown(engine_shared_data_t *engine_data);