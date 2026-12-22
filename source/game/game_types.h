/* date = December 21st 2026 */

/* The game's own types, by number: what it declares in GameModuleData (game.cpp, k_game_types; game_api.h), its components (data in an
 * actor) and its classes of asset (data in their own file) alike. One enum and one range, from GAME_TYPE_FIRST (engine_limits.h): the
 * engine's own components and classes of asset stay below.
 *
 * A new one: its number here (at the end: an actor in memory keeps a component's number) + its struct (MY_STRUCT, MY_PROPERTY on what is
 * saved; a list is MY_PROPERTY(count=...)) + its row in k_game_types (game.cpp). No default values: a new one is all zero, and what is
 * not set in the editor the game's code sets when it makes one. */

enum enum_game_type
{
	// Components (game_components.h).
	GameType_Health = GAME_TYPE_FIRST,
	GameType_Unit,
	GameType_BattleGrid,
	GameType_Obstacle,
	GameType_DialogTrigger,

	// Data assets (game_assets.h).
	GameType_Dialog,

	GameType_End
};
static_assert(GameType_End - GAME_TYPE_FIRST <= GAME_TYPES_MAX, "Too many game types");
