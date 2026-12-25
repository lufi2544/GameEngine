/* date = December 24th 2026 */
#pragma once

/* What the game lends its blueprints (blueprint_types.h): each one is a box, with its parameters. The engine knows them by their rows
 * (GameModuleData) and calls them while the game plays (BlueprintManagerRegister, GameInit), with the game's state as context.
 * What a fight lends them: battle/battle_blueprint.h. */

/* The player uses the actor: the interact action next to an Interactable. who: the player's actor. */
MY_FUNCTION(Event, Class=Interactable)
internal_f u32
OnInteract(engine_shared_data_t *shared_data, actor_t *actor, actor_handle_t who);

/* A step of the quest is done: which one, from 1. In the blueprint of a Quest. */
MY_FUNCTION(Event, Class=Quest)
internal_f u32
OnQuestStep(engine_shared_data_t *shared_data, actor_t *actor, quest_asset_t *quest, s32 step);

/* The last step of the quest is done (after its OnQuestStep). In the blueprint of a Quest. */
MY_FUNCTION(Event, Class=Quest)
internal_f u32
OnQuestFinished(engine_shared_data_t *shared_data, actor_t *actor, quest_asset_t *quest);

/////////////////////////////
/// TALKING

/* Says this dialog, and waits until it is over. */
MY_FUNCTION(Wait, Assets=(dialog=Dialog))
internal_f b32
DialogSay(blueprint_call_t *call, game_state_t *state, soft_asset_t dialog);

/////////////////////////////
/// THE STORY

/* Whether this has happened. */
MY_FUNCTION()
internal_f b32
StoryHasHappened(game_state_t *state, enum_story story);

/* This has happened, from now on. */
MY_FUNCTION()
internal_f void
StorySetHappened(game_state_t *state, enum_story story);

/* Whether this mark was set (FlagSet): any name, "found_key". */
MY_FUNCTION()
internal_f b32
FlagHas(game_state_t *state, name_t flag);

/* Sets a mark, for the rest of the game: any name, "found_key". */
MY_FUNCTION()
internal_f void
FlagSet(game_state_t *state, name_t flag);

/* Whether the player is in this step of a quest: which one, from 1. */
MY_FUNCTION(Assets=(quest=Quest))
internal_f b32
QuestIsAt(game_state_t *state, soft_asset_t quest, s32 step);

/* Whether a quest is finished. */
MY_FUNCTION(Assets=(quest=Quest))
internal_f b32
QuestIsFinished(game_state_t *state, soft_asset_t quest);

/* The step of a quest the player is in, from 1. 0 if it is finished. */
MY_FUNCTION(Assets=(quest=Quest))
internal_f s32
QuestStep(game_state_t *state, soft_asset_t quest);

/////////////////////////////
/// WHAT THE PLAYER HAS

/* Whether the player has this many credits, or more. */
MY_FUNCTION()
internal_f b32
CreditsHas(game_state_t *state, s32 amount);

/* Gives credits to the player. */
MY_FUNCTION()
internal_f void
CreditsGive(game_state_t *state, s32 amount);

/* Takes credits from the player: all there are, if there are fewer. */
MY_FUNCTION()
internal_f void
CreditsTake(game_state_t *state, s32 amount);

/* How many credits the player has. */
MY_FUNCTION()
internal_f s32
CreditsCount(game_state_t *state);

/* How many cards the player has, in the deck or not. */
MY_FUNCTION()
internal_f s32
DeckCount(game_state_t *state);

/* Gives a card to the player. With the deck full, it waits until there is room. */
MY_FUNCTION()
internal_f void
CardGive(game_state_t *state, enum_card card);

/////////////////////////////
/// WHAT COMES NEXT

/* The battle of this level begins. */
MY_FUNCTION()
internal_f void
BattleStart(engine_shared_data_t *shared_data);

/* Opens the card shop. */
MY_FUNCTION()
internal_f void
ShopOpen(game_state_t *state);

/* Whether the door is open: what it needs has happened. */
MY_FUNCTION()
internal_f b32
DoorIsOpen(game_state_t *state, door_component_t *door);

/* The player goes through the door, open or not. */
MY_FUNCTION()
internal_f void
DoorGoThrough(engine_shared_data_t *shared_data, game_state_t *state, door_component_t *door);
