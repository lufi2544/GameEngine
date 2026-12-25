/* date = December 23rd 2026 */

/* The game's code but what the DLL exports (game.cpp): the tests compile it too, as it is. */

#include "game/generated/game_callbacks_generated.cpp" // what the engine calls of its components and its modes: the prototypes and the tables
#include "game/character_facing.cpp"
#include "game/dialog/dialog_player.cpp"
#include "game/dialog/dialog_import.cpp"
#include "game/deck/deck.cpp"
#include "game/story/progress.cpp"
#include "game/story/quest_manager.cpp"
#include "game/deck/shop.cpp"
#include "game/deck/card_widget.cpp"
#include "game/deck/cards_screen.cpp"
#include "game/battle/battle_mode.cpp"
#include "game/explore/explore_mode.cpp"
#include "game/blueprint/game_blueprint_functions.cpp"
