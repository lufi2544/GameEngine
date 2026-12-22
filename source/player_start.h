/* date = December 20th 2026 */

/* "PlayerStart" (in the levels: component PlayerStart): where the player is born and what. An actor that only the editor shows
 * (a mark to select and move it, editor.cpp): in the game there is nothing to see. When the game starts, and when a level has
 * loaded, the engine spawns actor_type at the first player start (its position and rotation) and the player controller possesses
 * it (game_module.cpp): before GameInit / GameLevelLoaded the spawn, so the game sees the actor; after, the possession, so it is
 * already listening. Like Unreal's; one day a GameMode says the class, and the player start only where (ROADMAP). */

MY_STRUCT(Component=PlayerStart)
struct player_start_component_t
{
	MY_PROPERTY()
	name_t actor_type; // an actor asset ("../data/actors/kira.asset"): what is born here; none = nothing
};

global_f void
PlayerStartComponentInit(void *component);

global_f void
player_start_component_t_OnAttached(engine_shared_data_t *shared_data, actor_t *actor, void *component);

global_f void
player_start_component_t_OnChanged(engine_shared_data_t *shared_data, actor_t *actor, void *component);

/** Spawns the actor_type of the first live player start (creation order) at its place. ACTOR_HANDLE_NONE if there is none, it
 * has no actor_type, or the spawn fails (logged). */
global_f actor_handle_t
ActorManagerSpawnAtPlayerStart(actor_manager_t *actor_manager, string_table_t *string_table);
