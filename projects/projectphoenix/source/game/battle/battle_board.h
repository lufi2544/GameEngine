/* date = December 20th 2026 */
#pragma once

/* The board of a battle: its tiles (1 x 1 world units, the editor's grid), what blocks them and who stands on them, and how far a unit
 * gets walking (a breadth first search over free tiles, four directions). Only rules: no engine call, so the tests use it as it is. */

#define BATTLE_BOARD_MAX_SIDE 32
#define BATTLE_TILES_MAX      (BATTLE_BOARD_MAX_SIDE * BATTLE_BOARD_MAX_SIDE)
#define BATTLE_PATH_MAX       64
#define BATTLE_NO_OCCUPANT    0xFF

struct battle_tile_t
{
	s32 x;
	s32 z;
};

struct battle_board_t
{
	s32 origin_x;                   // the world point of tile (0, 0)'s centre
	s32 origin_z;
	u32 width;                      // tiles along x
	u32 depth;                      // ... along z
	b32 blocked[BATTLE_TILES_MAX];  // an obstacle is there
	u8 occupant[BATTLE_TILES_MAX];  // the unit standing there (battle_units.h), BATTLE_NO_OCCUPANT = nobody
};

/* How far every tile is from where a walk starts (BattleBoardReach), and where it is reached from: the way back is the path. */
struct battle_reach_t
{
	s16 steps[BATTLE_TILES_MAX];    // -1 = not reached
	s16 from[BATTLE_TILES_MAX];     // the tile before it on the way, -1 = none (the start, or not reached)
};

/** An empty board of width x depth tiles (at most BATTLE_BOARD_MAX_SIDE each), tile (0, 0) at that world point. */
global_f void
BattleBoardInit(battle_board_t *board, s32 origin_x, s32 origin_z, u32 width, u32 depth);

global_f b32
BattleBoardInside(battle_board_t *board, battle_tile_t tile);

/** Its index in the arrays. The tile has to be inside. */
global_f u32
BattleBoardIndex(battle_board_t *board, battle_tile_t tile);

/** The tile a world point is on (the nearest centre). False if it is out of the board. */
global_f b32
BattleBoardTileAt(battle_board_t *board, vec3_t point, battle_tile_t *out_tile);

/** The world point of a tile's centre, on the ground. */
global_f vec3_t
BattleBoardTileCentre(battle_board_t *board, battle_tile_t tile);

/** Inside, not blocked, and nobody on it. */
global_f b32
BattleBoardIsFree(battle_board_t *board, battle_tile_t tile);

/** Tiles to walk from a to b along the grid (no diagonals), whatever is in between. */
global_f u32
BattleTileDistance(battle_tile_t a, battle_tile_t b);

/** The board of the level: the first actor with BattleGrid, and every Obstacle blocks its tiles. False if there is none (not logged:
 * not every level has one). Calls the engine, the only one here (battle_board_level.cpp). */
global_f b32
BattleBoardReadLevel(battle_board_t *board, engine_shared_data_t *shared_data, arena_t *arena);

/** How many steps every free tile is from start, up to max_steps (the start counts as reached even if somebody is on it: the walker). */
global_f void
BattleBoardReach(battle_board_t *board, battle_tile_t start, u32 max_steps, battle_reach_t *reach);

/** Reached by that walk (a free tile within its steps, not the start). */
global_f b32
BattleReachHas(battle_board_t *board, battle_reach_t *reach, battle_tile_t tile);

/** The tiles to walk from the start to target, without the start: out_path (BATTLE_PATH_MAX), their count. 0 if it is not reached. */
global_f u32
BattleReachPath(battle_board_t *board, battle_reach_t *reach, battle_tile_t target, battle_tile_t *out_path);
