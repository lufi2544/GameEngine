/* date = December 26th 2026 */
#pragma once

/* Going from a level to another, for the blueprints. What is seen meanwhile is of the player controller's one (its actor goes on from level to level): it
 * hears that a level is asked for, covers the screen, loads it and uncovers it. The level knows nothing of that: it is loaded when it is told to.
 *
 * Whoever wants to go says LevelChange (blueprint_functions.h) or, in the code, PlayerControllerGoToLevel. */

/* Somebody wants to go to another level: a door, a dialog, the end of a fight. Cover the screen here, and then "Load the level": until then the player stays in
 * this one and cannot move. In the blueprint of the player controller. */
MY_FUNCTION(Event, Component=PlayerController, Category=Level, Title="When a level is asked for")
global_f u32
OnLevelAsked(engine_shared_data_t *shared_data, actor_t *actor, name_t level);

/* The other level is there and has been drawn: uncover the screen here. If it could not be read, it is the one there was. Not for the first level, that is
 * "When it begins", nor for one that nobody was told about. In the blueprint of the player controller. */
MY_FUNCTION(Event, Component=PlayerController, Category=Level, Title="When the level is ready")
global_f u32
OnLevelReady(engine_shared_data_t *shared_data, actor_t *actor);

/* Loads the level that was asked for. When it is there, "When the level is ready". */
MY_FUNCTION(Category=Level, Title="Load the level")
global_f void
LevelLoad(engine_shared_data_t *shared_data);
