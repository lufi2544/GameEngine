/* date = December 20th 2026 */

/* What an event's listener is, and the handle that names one: only types, so game.dll includes it too (event_manager.h is the
 * engine's side).
 *
 * A listener is a function and a context: what a lambda would capture goes in the context (the action manager, the game's
 * state...), and the payload is what happened, valid only during the call:
 *
 *     internal_f void
 *     GameOnJump(void *context, void *payload)
 *     {
 *         game_state_t *state = (game_state_t*)context;
 *         action_value_t *value = (action_value_t*)payload;
 *         ...
 *     }
 */

typedef void event_callback_t(void *context, void *payload);

/* Who bound a listener: the engine takes every one of the game's away when the game stops (its functions are in the DLL, gone
 * after a reload). */
enum enum_event_owner
{
	EventOwner_Engine,
	EventOwner_Game,

	EventOwner_Num
};

/* One listener of one event: its event, its slot and the slot's version (it goes up when the listener goes). An old handle
 * names nobody: unbinding it does nothing, never another listener. 0 = none. */
struct event_handle_t
{
	u32 value;
};

#define EVENT_HANDLE_NONE event_handle_t{ 0 }
