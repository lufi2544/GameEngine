/* date = December 23rd 2026 */
#pragma once

/* Every header of the game, in order (each one uses the ones before). game_main.cpp includes it after the engine's types; the tests that
 * compile the game's code, too. */

#include "game/generated/game_sizes_generated.h" // the sizes of its arrays (data/game_sizes.config, MY_PROPERTY(ConfigSize))
#include "game/generated/game_types_generated.h" // its types by number and name (MY_STRUCT(Component=...), MY_STRUCT(DataAsset=...))
#include "game/game_components.h"
#include "game/game_assets.h"
#include "game/game_perf_budgets.h"
#include "game/game_config.h"
#include "game/character_facing.h"
#include "game/dialog/dialog_types.h"
#include "game/dialog/dialog_player.h"
#include "game/dialog/dialog_import.h"
#include "game/deck/deck.h"
#include "game/story/progress.h"
#include "game/story/quest_types.h"
#include "game/story/quest_manager.h"
#include "game/deck/shop.h"
#include "game/deck/card_widget.h"
#include "game/deck/cards_screen.h"
#include "game/battle/battle_mode.h"
#include "game/battle/battle_function_library.h"
#include "game/game.h"
#include "game/explore/explore_mode.h"
#include "game/menu/menu_mode.h"
#include "game/blueprint/game_function_library.h"
