/* date = December 20th 2026 */

/* Events (subsystem EventManager): something that happens, and who wants to know. An event is a number, made when its owner
 * starts (the input manager makes one per device, the action manager one per action); its listeners are a fixed array.
 *
 *     u32 jumped = EventManagerCreateEvent(event_manager, (char*)"jump", EventOwner_Engine);
 *     event_handle_t handle = EventManagerBind(event_manager, jumped, GameOnJump, state, EventOwner_Game);
 *     EventManagerBroadcast(event_manager, jumped, &value);  // GameOnJump(state, &value), now
 *     EventManagerUnbind(event_manager, handle);
 *
 * Broadcast calls them there and then, in slot order (the order they were bound in, unless one left a hole): the call stack
 * says who called whom. A listener may unbind itself or others meanwhile; one bound meanwhile is called from the next
 * broadcast. Engine thread only. Without a manager (0: a tool does not start one) every function does nothing. Types the game
 * sees: event_types.h. */

#define EVENT_MANAGER_MAX_EVENTS 512 // one per device, one per registered action...
#define EVENT_MAX_LISTENERS      16
#define EVENT_NAME_MAX           32

struct event_listener_t
{
	event_callback_t *callback; // 0 = free slot
	void *context;
	u32 owner;                  // enum_event_owner
	u32 version;                // goes up when it is unbound: its old handles name nobody
};

struct event_t
{
	b32 b_in_use;
	u32 version;                // goes up when it is destroyed: its old number names nobody
	u32 owner;                  // enum_event_owner: who made it
	char name[EVENT_NAME_MAX];  // for the log and the debugger
	event_listener_t listeners[EVENT_MAX_LISTENERS];
};

struct event_manager_t
{
	event_t events[EVENT_MANAGER_MAX_EVENTS];
};

global_f b32
EventManagerInit(event_manager_t *event_manager, arena_t *memory, engine_shared_data_t *shared_data);

/** A new event without listeners: its number, 0 (logged) if there is no room. owner: whose it is (enum_event_owner). */
MY_GAME_API()
global_f u32
EventManagerCreateEvent(event_manager_t *event_manager, char *name, u32 owner);

/** The event and its listeners go: their handles and its number name nobody. An old number does nothing. */
global_f void
EventManagerDestroyEvent(event_manager_t *event_manager, u32 event);

/** callback(context, payload) on every broadcast of the event, until it is unbound. EVENT_HANDLE_NONE (logged) if the event
 * does not exist or has no free slot. */
MY_GAME_API()
global_f event_handle_t
EventManagerBind(event_manager_t *event_manager, u32 event, event_callback_t *callback, void *context, u32 owner);

/** False if it named nobody (already unbound, or its event destroyed): nothing changes. */
MY_GAME_API()
global_f b32
EventManagerUnbind(event_manager_t *event_manager, event_handle_t handle);

/** Every listener of this owner, of every event: the game's when it stops. How many went. */
global_f u32
EventManagerUnbindOwner(event_manager_t *event_manager, u32 owner);

/** Every event this owner made goes, with whoever listens to it: the game's when it stops. How many went. */
global_f u32
EventManagerDestroyOwner(event_manager_t *event_manager, u32 owner);

/** Calls every listener of the event now, with this payload (valid during the calls). An old number does nothing. */
MY_GAME_API()
global_f void
EventManagerBroadcast(event_manager_t *event_manager, u32 event, void *payload);

/** How many listeners the event has now. */
global_f u32
EventManagerListenerCount(event_manager_t *event_manager, u32 event);
