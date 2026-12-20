/* date = December 18th 2026 */
#pragma once

/* 2D animation: what a character's drawings are and when each one is shown. An asset (asset_file.h, "asset Animation", in
 * data/animations/) with its states: idle, walk, shoot... Each state is a run of drawings of a sheet (a picture divided in
 * equal cells, counted from the top left, row by row), with its speed.
 *
 * Who goes from one state to another is the game (ActorSetAnimationState, engine_api.h), but for one thing: a state that
 * does not loop can say which one comes after it.
 *
 * States are known by their number (id): the game has it in an enum, and it is what the file keeps. The name is for
 * people, and can change without breaking anything.
 *
 * An actor plays one with the Animation component; its Sprite draws it. */

struct string_table_t;
struct asset_registry_t;
struct actor_t;
struct actor_manager_t;
struct actor_handle_t;
struct engine_shared_data_t;

#define ANIMATIONS_MAX        64 // in use at once. Handles 1..64: 0 is "none"
#define ANIMATION_MAX_STATES  32
#define ANIMATION_MAX_FPS     240.0f
#define ANIMATION_DEFAULT_FPS 8.0f

MY_ENUM()
enum enum_animation_type : u32
{
	AnimationType_2D, // drawings of a sheet

	AnimationType_Num
};

/** Where the state is in the tool's graph. The game does not look at it. */
MY_STRUCT()
struct animation_node_t
{
	MY_PROPERTY()
	f32 x;

	MY_PROPERTY()
	f32 y;
};

MY_STRUCT()
struct animation_state_t
{
	MY_PROPERTY()
	u32 id; // from 1, each state its own

	MY_PROPERTY()
	string_t *name;

	MY_PROPERTY()
	string_t *texture; // the sheet, a Texture asset. 0 = no drawings yet: the Sprite's own is seen

	MY_PROPERTY()
	u32 cell_width; // of a drawing, in pixels

	MY_PROPERTY()
	u32 cell_height;

	MY_PROPERTY()
	u32 first_cell; // the drawings are this cell and the ones after it

	MY_PROPERTY()
	u32 frame_count;

	MY_PROPERTY()
	f32 fps; // drawings per second

	MY_PROPERTY()
	u32 directions; // 1. Here so that files do not change when characters have a drawing per direction

	MY_PROPERTY()
	bool b_loop;

	MY_PROPERTY()
	u32 next; // the state after the last drawing, 0 = it stays in it. Only if it does not loop

	MY_PROPERTY()
	animation_node_t node;

	// Not in the file: from the picture (AnimationFindSheets).
	u32 columns;      // cells in a row of the sheet, 0 = nothing to draw
	string_t *source; // the .png
};

struct animation_t
{
	string_t *file; // "../data/animations/kira.asset", interned; 0 = a free entry
	u64 write_time; // of the file when it was read (AnimationsManagerReload)
	u32 type;       // enum_animation_type
	u32 initial;    // the id of the state it starts in
	animation_state_t states[ANIMATION_MAX_STATES];
	u32 state_count;
	u32 ref_count;  // components that took it (AnimationsManagerGet) and hold it: while > 0 it holds its states' textures
};

/** A piece of a picture, in pixels. width 0 = all of it. */
struct animation_cell_t
{
	u32 x;
	u32 y;
	u32 width;
	u32 height;
};

/** Where somebody is in an animation. */
struct animation_player_t
{
	u32 state;      // id, 0 = none (an animation without states)
	u32 frame;      // of the state
	f32 time;       // seconds in the state
	b32 b_finished; // it does not loop, has nothing after it and showed its last drawing for its time
};

/* Every animation in use, one copy of each. Engine thread only. */
struct animations_manager_t
{
	animation_t *animations; // ANIMATIONS_MAX + 1, indexed by handle. Entry 0 is never used
	arena_t *scratch;        // only while a file is read
	string_table_t *string_table;
	engine_shared_data_t *shared_data; // from its init: the asset manager its animations take their drawings from
};

struct engine_shared_data_t;

/** A subsystem (subsystem.h). memory: what it all takes, at once; its file names go in the engine's string table. False
 * (logged) if there is not enough. */
global_f b32
AnimationsManagerInit(animations_manager_t *animations_manager, arena_t *memory, engine_shared_data_t *shared_data);

/** Takes the animation in this asset file, read the first time: its handle. While somebody holds it, it holds the textures of
 * its states. Let go with AssetManagerRelease (AssetType_Animation). 0, with a log, if it cannot be read, its drawings are not in
 * their sheets, or there is no room for more: nothing taken. */
global_f u32
AnimationsManagerGet(animations_manager_t *animations_manager, asset_registry_t *asset_registry, string_t *file);

/** 0 if there is none. */
global_f animation_t*
AnimationsManagerAnimationOf(animations_manager_t *animations_manager, u32 handle);

/////////////////////////////
/// ONE ANIMATION

/** If what a file would keep of them is the same. */
global_f b32
AnimationEqual(animation_t *a, animation_t *b);

/** A new state, with the values it has before anybody touches it. */
global_f animation_state_t
AnimationStateDefault();

/** 0 if it has no state with this id. */
global_f animation_state_t*
AnimationFindState(animation_t *animation, u32 id);

/** If it can be played: ids that repeat, a "next" that is not there... False: error (SERIALIZER_ERROR_MAX chars) says what,
 * and bad_state (optional) which one is wrong. The pictures are not looked at: AnimationFindSheets. */
global_f b32
AnimationCheck(animation_t *animation, char *error, u32 *bad_state = 0);

/** If its drawings are in this picture. True: the state is ready to be drawn (columns, source). False: error says why. */
global_f b32
AnimationStateFit(animation_state_t *state, string_t *source, u32 width, u32 height, char *error);

/** Finds the picture of each state and checks that its drawings are in it. False, with error, if they are not. */
global_f b32
AnimationFindSheets(animation_t *animation, asset_registry_t *asset_registry, arena_t *scratch_arena, char *error);

/** The piece of the sheet to draw. width 0 if the state has no drawings. */
global_f animation_cell_t
AnimationCell(animation_state_t *state, u32 frame);

/** The block of the asset. */
global_f b32
AnimationRead(serializer_reader_t *reader, animation_t *animation);

global_f void
AnimationWriteMembers(serializer_writer_t *writer, animation_t *animation);

/////////////////////////////
/// PLAYING IT

/** To the first drawing of the state. False if there is no such state: nothing changes. */
global_f b32
AnimationPlayerSet(animation_t *animation, animation_player_t *player, u32 state);

/** To the initial state. */
global_f void
AnimationPlayerReset(animation_t *animation, animation_player_t *player);

/** dt seconds more. True if what is seen changes (the state or the drawing). */
global_f b32
AnimationPlayerAdvance(animation_t *animation, animation_player_t *player, f32 dt);

/////////////////////////////
/// THE COMPONENT

/* An actor plays this animation: its Sprite shows the drawing of each moment, with the Sprite's height. Only the MY_PROPERTY
 * members are saved in level files: an actor always starts in the initial state. */
MY_STRUCT()
struct animation_component_t
{
	MY_PROPERTY()
	string_t *animation; // an Animation asset

	u32 handle; // of animations_manager_t, 0 = it is not there or cannot be played
	animation_player_t player;
};

/** The component by default, for the component table (component.cpp). */
global_f void
AnimationComponentInit(void *component);

/** What the actor's Sprite has to show. False if its animation says nothing (there is none, or its state has no drawings):
 * the Sprite shows its own texture. */
global_f b32
AnimationsManagerActorDrawing(animations_manager_t *animations_manager, actor_t *actor, string_t **out_source, animation_cell_t *out_cell);

/** Engine thread, while it owns the mailbox: to this state, from its first drawing. One that is already in it goes on as it
 * was. False if the handle names nobody (logged), the actor plays nothing or there is no such state. The engine and the game
 * use this one. */
global_f b32
AnimationsManagerActorSetState(animations_manager_t *animations_manager, actor_manager_t *actor_manager, actor_handle_t handle, u32 state);

/** The state the actor is in (which may be the one after the last one set) and if it ended (it does not loop and nothing comes
 * after it). Either can be 0. False if it plays nothing (not logged: it is how the caller knows who has an animation). */
global_f b32
AnimationsManagerActorState(animations_manager_t *animations_manager, actor_manager_t *actor_manager, actor_handle_t handle, u32 *out_state,
                            b32 *out_finished);

/** Engine thread, while it owns the mailbox, every frame of play: dt more for every actor. */
global_f void
AnimationsManagerUpdate(animations_manager_t *animations_manager, actor_manager_t *actor_manager, f32 dt);

/** The same: every actor to the start of its animation (the editor's Stop). */
global_f void
AnimationsManagerRestart(animations_manager_t *animations_manager, actor_manager_t *actor_manager);

/** True if the file of one in use was written after it was read. A look at each file: not for every frame. */
global_f b32
AnimationsManagerChanged(animations_manager_t *animations_manager);

/** Engine thread, while it owns the mailbox: reads again the ones that changed, and the actors go on with the new one (from
 * the initial state if the one they were in is gone). One that cannot be played now (logged) leaves the one there was.
 * Returns how many were read; failed: how many were not, each one counted once per change. */
global_f u32
AnimationsManagerReload(animations_manager_t *animations_manager, asset_registry_t *asset_registry, actor_manager_t *actor_manager, u32 *failed);

// Its row of k_asset_types (assets.cpp): let go of a handle that AnimationsManagerGet gave; unload what nobody holds.
global_f void AnimationAssetRelease(engine_shared_data_t *shared_data, u32 handle);
global_f u32 AnimationAssetUnloadUnused(engine_shared_data_t *shared_data);

callback_f void
animation_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component);

callback_f void
animation_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component);

callback_f void
animation_component_t_OnDestroy(engine_shared_data_t *shared_data, actor_t *actor, void *component);
