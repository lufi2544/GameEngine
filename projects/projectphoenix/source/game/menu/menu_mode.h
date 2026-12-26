/* date = December 26th 2026 */
#pragma once

/* The Menu game mode: nothing of the game goes on, and nothing of it is on the screen (no credits, nobody to walk with). What there is instead, its blueprint
 * says (data/blueprints/menu_mode.asset): the main menu, in the empty level main_menu. */

/* Its state: none. A mode is declared by its struct. */
MY_STRUCT(GameMode=Menu)
struct menu_state_t
{
	b32 b_unused;
};
