/* date = May 14th 2026 6:44 pm */




#include "component_types.h" // enum_component_type and component_<Name>_t: generated, game.dll names the types too

/* ActorFindComponent / ActorFindComponents with the type already cast: the enum and the struct come from the same name, so a
 * Light can not be taken for an Addon.
 *     animation_component_t *animation = ACTOR_FIND_COMPONENT(actor, Animation);
 *     u32 count = 0;
 *     addon_component_t **addons = ACTOR_FIND_COMPONENTS(temp_arena, actor, Addon, &count); */
#define ACTOR_FIND_COMPONENT(actor, Type) \
	((component_##Type##_t*)ActorFindComponent((actor), ComponentType_##Type))
#define ACTOR_FIND_COMPONENTS(arena, actor, Type, out_count) \
	((component_##Type##_t**)ActorFindComponents((arena), (actor), ComponentType_##Type, (out_count)))
