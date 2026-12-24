/* date = December 24th 2026 */
#pragma once

/* The quests of the game while it runs (in game_state_t). Whoever talks, uses, defeats or enters says it with a broadcast
 * (QuestManagerHappened) and knows nothing of quests; the quest manager hears it and looks at the step each quest is in: if it is what it
 * waited for, it counts, and with enough of them the quest goes on and its blueprint is told (OnQuestStep, OnQuestFinished).
 *
 * Every quest there is (the assets of class Quest) is looked at from the start, or from when the one it needs is finished. Its first step is how
 * it begins: until it is done, the player is told nothing. */

#define QUESTS_MAX 32

/* Something that has happened: the payload of the broadcast. */
struct happened_t
{
	engine_shared_data_t *shared_data;
	u32 what;              // enum_happened
	name_t who;            // the actor's name, or the level's
	actor_handle_t actor;  // whom it happened with: the quest's blueprint is about it
	b32 b_heard;           // a quest went on with it, and its blueprint does something: whoever said it leaves it to it
};

/* How far one quest is. */
struct quest_progress_t
{
	soft_asset_t quest;
	u32 steps_done;
	u32 count;       // of the step it is in
	b32 b_finished;
};

struct quest_manager_t
{
	u32 happened_event; // the broadcast's
	quest_progress_t quests[QUESTS_MAX];
	u32 quest_count;
	u32 last_begun;     // the last one that went on, + 1: the one the player is told about; 0 = none yet
};

/** The game starts: its event, and every quest there is, none begun. */
internal_f void
QuestManagerInit(quest_manager_t *quest_manager, engine_shared_data_t *shared_data, arena_t *arena);

/** That has happened, to that actor (by its name; nobody without one counts). True if a quest went on with it and its blueprint does
 * something. */
internal_f b32
QuestManagerHappened(quest_manager_t *quest_manager, engine_shared_data_t *shared_data, u32 what, name_t who, actor_handle_t actor);

/** 0 if there is no such quest. */
internal_f quest_progress_t*
QuestManagerFind(quest_manager_t *quest_manager, soft_asset_t quest);

/** The step the player is told about, "Pixel's chip: Look for it in The Drain (1/3)". False if there is none. */
internal_f b32
QuestManagerWriteStep(quest_manager_t *quest_manager, engine_shared_data_t *shared_data, char *text, u32 size);
