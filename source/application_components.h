/* date = May 14th 2026 6:44 pm */




#include "component_types.h" // enum_game_components: alone, game.dll names the types too

/* The struct of each type, by the name of its enum (ComponentType_Light -> component_Light_t): what ACTOR_FIND_COMPONENT and
 * ACTOR_FIND_COMPONENTS cast to. A new component = its enum and its typedef here (a test checks the sizes against
 * k_component_types). */
typedef mesh_component_t      component_Mesh_t;
typedef sprite_component_t    component_Sprite_t;
typedef light_component_t     component_Light_t;
typedef addon_component_t     component_Addon_t;
typedef animation_component_t component_Animation_t;
typedef controllable_component_t component_Controllable_t;
typedef player_start_component_t component_PlayerStart_t;

/* ActorFindComponent / ActorFindComponents with the type already cast: the enum and the struct come from the same name, so a
 * Light can not be taken for an Addon.
 *     animation_component_t *animation = ACTOR_FIND_COMPONENT(actor, Animation);
 *     u32 count = 0;
 *     addon_component_t **addons = ACTOR_FIND_COMPONENTS(temp_arena, actor, Addon, &count); */
#define ACTOR_FIND_COMPONENT(actor, Type) \
	((component_##Type##_t*)ActorFindComponent((actor), ComponentType_##Type))
#define ACTOR_FIND_COMPONENTS(arena, actor, Type, out_count) \
	((component_##Type##_t**)ActorFindComponents((arena), (actor), ComponentType_##Type, (out_count)))
