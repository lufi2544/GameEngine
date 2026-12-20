/* date = December 20th 2026 */

/* The component types by number: only the enum, so game.dll names them too (ActorManagerActorAddComponent). Their structs and
 * their table are the engine's (application_components.h, component.cpp). A new type goes at the end: the numbers are written in
 * nothing, but game.dll knows them. */

enum enum_game_components
{
	ComponentType_None,
	ComponentType_Mesh,
	ComponentType_Sprite,
	ComponentType_Light,
	ComponentType_Addon,
	ComponentType_Animation,
	ComponentType_Controllable,
	ComponentType_PlayerStart,
	
	ComponentType_Num
};

/* The game's own components (GameTypes, game_api.h) take the numbers from here: the engine's stay below, whatever they grow
 * to, and the game names its own in its enum without asking the engine. A component's number is a u8 in an actor. */
#define GAME_COMPONENT_TYPE_FIRST 64
#define GAME_COMPONENT_TYPES_MAX  32
static_assert(ComponentType_Num <= GAME_COMPONENT_TYPE_FIRST, "The engine's components reach the game's numbers");
static_assert(GAME_COMPONENT_TYPE_FIRST + GAME_COMPONENT_TYPES_MAX <= 256, "A component's number is a u8");
