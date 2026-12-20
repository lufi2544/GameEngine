/* date = December 20th 2026 */

/* Actions (subsystem ActionManager): the game registers its sets when it starts, only one is active, and each action broadcasts
 * its own event, on_action, when its bindings say so:
 *
 *     action_set_t *set = ActionManagerRegisterSet(action_manager, event_manager, &k_character_set);
 *     ActionSetBindActions(set, event_manager, k_player_actions, ArrayCount(k_player_actions), state, EventOwner_Game);
 *     ActionManagerActivateSet(action_manager, event_manager, input_manager, set);   // the player controller does it (its set)
 *
 * Only the active set listens to the input manager, and only to the devices its bindings use. A device's event comes
 * (input_manager.h) -> the actions of the active set with that (device, code) look at its phase or add its value -> after the
 * input of the frame, ActionManagerUpdate broadcasts each action that happened, with an action_value_t. Engine thread only.
 * Types the game sees: action_types.h. */

#define ACTION_MANAGER_MAX_SETS 8

struct action_manager_t
{
	action_set_t sets[ACTION_MANAGER_MAX_SETS]; // registered; a set never moves (whoever has its pointer keeps it until Clear)
	u32 set_count;
	action_set_t *active;                       // 0 = none
	event_handle_t device_listeners[InputDevice_Num]; // what the active set listens to
	string_table_t *string_table;                    // the names
};

global_f b32
ActionManagerInit(action_manager_t *action_manager, arena_t *memory, engine_shared_data_t *shared_data);

/** A copy of the set, with an on_action event per action. 0 (logged) if its name is taken, there is no room, or no events. */
global_f action_set_t*
ActionManagerRegisterSet(action_manager_t *action_manager, event_manager_t *event_manager, action_set_desc_t *desc);

/** The registered set with that name, 0 if none. */
global_f action_set_t*
ActionManagerFindSet(action_manager_t *action_manager, char *name);

/** The action of the set with that number (the game's enum), 0 if none. */
global_f action_t*
ActionSetFindAction(action_set_t *set, u32 action);

/** Each row's callback bound to its action's on_action, with this context: what the game does with each. How many were bound;
 * an action the set does not have, logged (the others go on). */
global_f u32
ActionSetBindActions(action_set_t *set, event_manager_t *event_manager, action_callback_desc_t *callbacks, u32 count, void *context,
                     u32 owner);

/** Only this set's actions happen from now on (0 = none): it listens to the devices its bindings use, and lets go of the
 * last set's. Whoever is bound to any set's actions stays bound. */
global_f void
ActionManagerActivateSet(action_manager_t *action_manager, event_manager_t *event_manager, input_manager_t *input_manager, action_set_t *set);

/** After the input manager, once per frame: broadcasts each action of the active set that happened. */
global_f void
ActionManagerUpdate(action_manager_t *action_manager, event_manager_t *event_manager);

/** No set any more, active or not, and their events gone (their listeners with them): the game registers its sets each time it
 * starts. */
global_f void
ActionManagerClear(action_manager_t *action_manager, event_manager_t *event_manager);
