/* date = January 26th 2026 4:25 pm */

#include "application_components.h"

struct engine_shared_data_t;

/** The game starts. The engine has already loaded the level (--level): actors and camera are in place. */
global_f void
ApplicationInit(engine_shared_data_t *engine_data);


global_f void
ApplicationUpdate(engine_shared_data_t *engine_data, f32 dt);



global_f void
ApplicationShutDown(engine_shared_data_t *engine_data);