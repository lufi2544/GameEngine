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

// The game's own components take their numbers from GAME_TYPE_FIRST (engine_limits.h): the engine's stay below.
static_assert(ComponentType_Num <= GAME_TYPE_FIRST, "The engine's components reach the game's numbers");
