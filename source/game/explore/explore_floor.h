/* date = December 23rd 2026 */
#pragma once

/* Where one can walk in Explore: the floor of the level is the board of its battles (BattleGrid, Obstacle: battle_board.h), and people
 * are not walked through. A level without a board has no walls. */

#define EXPLORE_BODY_RADIUS   0.2f  // world units: how near a wall the player's feet get
#define EXPLORE_PEOPLE_RADIUS 0.75f // ... and how near someone: over 0.71, so that two never stand on the same tile when a fight begins
#define EXPLORE_PEOPLE_MAX    32

struct explore_floor_t
{
	b32 b_board;
	battle_board_t board;
	vec3_t people[EXPLORE_PEOPLE_MAX]; // where everybody else is
	u32 people_count;
};

/** The level's floor: once, when Explore begins. */
internal_f void
ExploreFloorRead(explore_floor_t *floor, engine_shared_data_t *shared_data, arena_t *arena, actor_handle_t player);

/** One at from can go to to: not into a wall or somebody (out of one it is already in, it can). */
internal_f b32
ExploreFloorCanGo(explore_floor_t *floor, vec3_t from, vec3_t to);

/** Where a step from from ends: the whole of it, else sliding along what is in the way, else nowhere. */
internal_f vec3_t
ExploreFloorStep(explore_floor_t *floor, vec3_t from, f32 step_x, f32 step_z);
