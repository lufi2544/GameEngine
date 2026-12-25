/* date = December 24th 2026 */
#pragma once

/* What the game lends its blueprints (blueprint_types.h): each one is a box, with its parameters. The engine knows them by their rows
 * (GameModuleData) and calls them while the game plays (BlueprintManagerRegister, GameInit), with the game's state as context.
 * What a fight lends them: battle/battle_function_library.h. */

/* The player uses the actor: the interact action next to an Interactable. who: the player's actor. */
MY_FUNCTION(Event, Component=Interactable, Category=Actor, Title="When the player uses it")
internal_f u32
OnInteract(engine_shared_data_t *shared_data, actor_t *actor, actor_handle_t who);

/* A step of the quest is done: which one, from 1. In the blueprint of a Quest. */
MY_FUNCTION(Event, DataAsset=Quest, Title="When the quest gets to a step")
internal_f u32
OnQuestStep(engine_shared_data_t *shared_data, actor_t *actor, quest_asset_t *quest, s32 step);

/* The last step of the quest is done (after its OnQuestStep). In the blueprint of a Quest. */
MY_FUNCTION(Event, DataAsset=Quest, Title="When the quest is over")
internal_f u32
OnQuestFinished(engine_shared_data_t *shared_data, actor_t *actor, quest_asset_t *quest);

/////////////////////////////
/// TALKING

/* Says this dialog, and waits until it is over: somebody talks, speaks, and the text is on the screen: a conversation. */
MY_FUNCTION(Latent, Assets=(dialog=Dialog), Category=Story, Title="Say a dialog")
internal_f b32
DialogSay(blueprint_call_t *call, game_state_t *state, soft_asset_t dialog);

/////////////////////////////
/// THE STORY

/* Whether this has happened: get or check something of the story. */
MY_FUNCTION(Category=Story, Title="If it has happened in the story")
internal_f b32
StoryHasHappened(game_state_t *state, enum_story story);

/* This has happened, from now on. */
MY_FUNCTION(Category=Story, Title="Make it happen in the story")
internal_f void
StorySetHappened(game_state_t *state, enum_story story);

/* Whether this mark was set (Set a mark): any name, "found_key". A flag, something to remember: get or check it. */
MY_FUNCTION(Category=Story, Title="If a mark is set")
internal_f b32
FlagHas(game_state_t *state, name_t flag);

/* Sets a mark, for the rest of the game: any name, "found_key". A flag, something to remember. */
MY_FUNCTION(Category=Story, Title="Set a mark")
internal_f void
FlagSet(game_state_t *state, name_t flag);

/* Whether the player is in this step of a quest: which one, from 1. */
MY_FUNCTION(Assets=(quest=Quest), Category=Quest, Title="If the quest is at a step")
internal_f b32
QuestIsAt(game_state_t *state, soft_asset_t quest, s32 step);

/* Whether a quest is finished. */
MY_FUNCTION(Assets=(quest=Quest), Category=Quest, Title="If the quest is over")
internal_f b32
QuestIsFinished(game_state_t *state, soft_asset_t quest);

/* The step of a quest the player is in, from 1. 0 if it is finished. Get the mission's progress. */
MY_FUNCTION(Assets=(quest=Quest), Category=Quest, Title="The step of the quest")
internal_f s32
QuestStep(game_state_t *state, soft_asset_t quest);

/////////////////////////////
/// WHAT THE PLAYER HAS

/* Whether the player has this many credits, or more: enough money. */
MY_FUNCTION(Category=Player, Title="If the player has credits", Required=(amount))
internal_f b32
CreditsHas(game_state_t *state, s32 amount);

/* Gives credits to the player: add money, a reward. */
MY_FUNCTION(Category=Player, Title="Give credits to the player", Required=(amount))
internal_f void
CreditsGive(game_state_t *state, s32 amount);

/* Takes credits from the player: remove money, charge, pay a price, a cost. All there are, if there are fewer. */
MY_FUNCTION(Category=Player, Title="Take credits from the player", Required=(amount))
internal_f void
CreditsTake(game_state_t *state, s32 amount);

/* How many credits the player has: get the money. */
MY_FUNCTION(Category=Player, Title="The player's credits")
internal_f s32
CreditsCount(game_state_t *state);

/* How many cards the player has, in the deck or not: get the count. */
MY_FUNCTION(Category=Player, Title="How many cards the player has")
internal_f s32
DeckCount(game_state_t *state);

/* The cards of the player. */
MY_STRUCT()
struct card_list_t
{
	MY_PROPERTY()
	enum_card cards[DECK_CARDS_MAX];
};

/* Every card the player has, in the deck or not: all of them, to go through them. */
MY_FUNCTION(Category=Player, Title="The player's cards")
internal_f card_list_t
DeckCards(game_state_t *state);

/* Whether a card is this one: compare two cards. */
MY_FUNCTION(Category=Player, Title="If it is this card")
internal_f b32
CardIs(enum_card card, enum_card is);

/* Gives a card to the player. With the deck full, it waits until there is room. */
MY_FUNCTION(Category=Player, Title="Give a card to the player")
internal_f void
CardGive(game_state_t *state, enum_card card);

/////////////////////////////
/// WHAT COMES NEXT

/* The battle of this level begins: a fight. */
MY_FUNCTION(Category=Battle, Title="Start the battle")
internal_f void
BattleStart(engine_shared_data_t *shared_data);

/* Opens the card shop: buy and sell. */
MY_FUNCTION(Category=Player, Title="Open the shop")
internal_f void
ShopOpen(game_state_t *state);

/* Whether the door is open: what it needs has happened. */
MY_FUNCTION(Title="If the door is open")
internal_f b32
DoorIsOpen(game_state_t *state, door_component_t *door);

/* The player goes through the door, open or not. */
MY_FUNCTION(Title="Go through the door")
internal_f void
DoorGoThrough(engine_shared_data_t *shared_data, game_state_t *state, door_component_t *door);
