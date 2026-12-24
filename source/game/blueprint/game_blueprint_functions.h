/* date = December 24th 2026 */
#pragma once

/* What the game lends its blueprints (blueprint_types.h): each one is a box, with its parameters. The engine knows them by their rows
 * (GameModuleData) and calls them while the game plays (BlueprintManagerRegister, GameInit), with the game's state as context. */

/* The player uses the actor: the interact action next to an Interactable. */
MY_FUNCTION(Event)
internal_f u32
OnInteract(blueprint_call_t *call);

/* A step of the quest is done: which one, from 1. In the blueprint of a Quest. */
MY_FUNCTION(Event)
internal_f u32
OnQuestStep(blueprint_call_t *call, s32 step);

/* The last step of the quest is done (after its OnQuestStep). In the blueprint of a Quest. */
MY_FUNCTION(Event)
internal_f u32
OnQuestFinished(blueprint_call_t *call);

/////////////////////////////
/// TALKING

/* Says this dialog, and waits until it is over. */
MY_FUNCTION(Wait)
internal_f b32
DialogSay(blueprint_call_t *call, soft_asset_t dialog);

/////////////////////////////
/// THE STORY

/* Whether this has happened. */
MY_FUNCTION()
internal_f b32
StoryHasHappened(blueprint_call_t *call, enum_story story);

/* This has happened, from now on. */
MY_FUNCTION()
internal_f void
StorySetHappened(blueprint_call_t *call, enum_story story);

/* Whether this mark was set (FlagSet): any name, "found_key". */
MY_FUNCTION()
internal_f b32
FlagHas(blueprint_call_t *call, name_t flag);

/* Sets a mark, for the rest of the game: any name, "found_key". */
MY_FUNCTION()
internal_f void
FlagSet(blueprint_call_t *call, name_t flag);

/* Whether the player is in this step of a quest: which one, from 1. */
MY_FUNCTION()
internal_f b32
QuestIsAt(blueprint_call_t *call, soft_asset_t quest, s32 step);

/* Whether a quest is finished. */
MY_FUNCTION()
internal_f b32
QuestIsFinished(blueprint_call_t *call, soft_asset_t quest);

/* The step of a quest the player is in, from 1. 0 if it is finished. */
MY_FUNCTION()
internal_f s32
QuestStep(blueprint_call_t *call, soft_asset_t quest);

/////////////////////////////
/// WHAT THE PLAYER HAS

/* Whether the player has this many credits, or more. */
MY_FUNCTION()
internal_f b32
CreditsHas(blueprint_call_t *call, s32 amount);

/* Gives credits to the player. */
MY_FUNCTION()
internal_f void
CreditsGive(blueprint_call_t *call, s32 amount);

/* Takes credits from the player: all there are, if there are fewer. */
MY_FUNCTION()
internal_f void
CreditsTake(blueprint_call_t *call, s32 amount);

/* How many credits the player has. */
MY_FUNCTION()
internal_f s32
CreditsCount(blueprint_call_t *call);

/* How many cards the player has, in the deck or not. */
MY_FUNCTION()
internal_f s32
DeckCount(blueprint_call_t *call);

/* Gives a card to the player. With the deck full, it waits until there is room. */
MY_FUNCTION()
internal_f void
CardGive(blueprint_call_t *call, enum_card card);

/////////////////////////////
/// WHAT COMES NEXT

/* The battle of this level begins. */
MY_FUNCTION()
internal_f void
BattleStart(blueprint_call_t *call);

/* Opens the card shop. */
MY_FUNCTION()
internal_f void
ShopOpen(blueprint_call_t *call);

/* Whether the door is open: what it needs has happened. */
MY_FUNCTION()
internal_f b32
DoorIsOpen(blueprint_call_t *call, door_component_t *door);

/* The player goes through the door, open or not. */
MY_FUNCTION()
internal_f void
DoorGoThrough(blueprint_call_t *call, door_component_t *door);
