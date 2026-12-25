/* date = December 24th 2026 */
#pragma once

/* A quest: steps, each one waits for something that happens in the game, so many times (asset Quest, data/quests/). Made with the Data Asset
 * Inspector, without code: who it is about is the name of an actor (all with that name count) or, for Entered, of a level. What happens at each
 * step is said by its blueprint, which hears OnQuestStep and OnQuestFinished (blueprint/game_blueprint_functions.h). */

/* What can happen: said to everybody by whoever does it (QuestManagerHappened). */
MY_ENUM()
enum enum_happened : u32
{
	Happened_None,
	Happened_Talked,   // to somebody, by their name
	Happened_Used,     // an Interactable, by its actor's name
	Happened_Defeated, // somebody, in a battle that was won: once for each
	Happened_Entered,  // a level, by its name, through a door or after a battle

	Happened_Num
};

MY_STRUCT()
struct quest_step_t
{
	MY_PROPERTY(Required)
	name_t text;        // what the player reads: what to do

	MY_PROPERTY()
	enum_happened when;

	MY_PROPERTY()
	name_t who;

	MY_PROPERTY()
	u32 count;          // how many times; 0 is once
};

MY_STRUCT(DataAsset=Quest)
struct quest_asset_t
{
	MY_PROPERTY(Required)
	name_t title;

	MY_PROPERTY()
	soft_asset_t needs;     // another Quest that has to be finished before; none: from the start of the game

	MY_PROPERTY()
	soft_asset_t blueprint; // a Blueprint: what happens at each step; none: nothing

	MY_PROPERTY(ConfigSize, Required)
	quest_step_t steps[QUEST_STEPS_MAX]; // data/game_sizes.config; up to the last one that waits for something
};

/** How many steps it has: up to the last one that waits for something. */
inline u32
QuestStepCount(quest_asset_t *quest)
{
	u32 count = ArrayCount(quest->steps);
	while((count > 0) && (quest->steps[count - 1].when == Happened_None))
	{
		--count;
	}
	return count;
}
