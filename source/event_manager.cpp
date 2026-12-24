/* date = December 20th 2026 */

/* event_manager.h. An event's number is its slot + 1 in the low 16 bits and its version above; a handle is the event's slot + 1
 * (12 bits), the listener's slot (4 bits) and the listener's version (16 bits). */

static_assert(EVENT_MANAGER_MAX_EVENTS < (1 << 12), "An event's slot goes in 12 bits of a handle");
static_assert(EVENT_MAX_LISTENERS <= (1 << 4), "A listener's slot goes in 4 bits of a handle");
static_assert(EVENT_MAX_LISTENERS <= 32, "Broadcast keeps the slots it calls in a u32");

global_f b32
EventManagerInit(event_manager_t *event_manager, arena_t *memory, engine_shared_data_t *shared_data)
{
	// The struct is all its state, zero: nothing to take from its sandbox.
	return true;
}

/** The event of this number, 0 if it names none (never made, destroyed, or out of range). */
internal_f event_t*
EventManagerFindEvent(event_manager_t *event_manager, u32 event)
{
	u32 slot = (event & 0xFFFF);
	if(!event_manager || (slot == 0) || (slot > EVENT_MANAGER_MAX_EVENTS))
	{
		return 0;
	}
	event_t *found = &event_manager->events[slot - 1];
	if(!found->b_in_use || (found->version != (event >> 16)))
	{
		return 0;
	}
	return found;
}

global_f u32
EventManagerCreateEvent(event_manager_t *event_manager, char *name, u32 owner)
{
	if(!event_manager)
	{
		return 0;
	}
	for(u32 idx = 0;
		idx < EVENT_MANAGER_MAX_EVENTS;
		++idx)
	{
		event_t *event = &event_manager->events[idx];
		if(event->b_in_use)
		{
			continue;
		}
		event->b_in_use = true;
		event->owner = owner;
		text_format(event->name, sizeof(event->name), "%s", name);
		return ((event->version & 0xFFFF) << 16) | (idx + 1);
	}
	LOG(LogEvent, Error, "No room for the event %s (EVENT_MANAGER_MAX_EVENTS is %u)", name, EVENT_MANAGER_MAX_EVENTS);
	return 0;
}

internal_f void
EventManagerFreeListener(event_listener_t *listener)
{
	listener->callback = 0;
	listener->context = 0;
	listener->version = (listener->version + 1) & 0xFFFF;
}

global_f void
EventManagerDestroyEvent(event_manager_t *event_manager, u32 event)
{
	event_t *found = EventManagerFindEvent(event_manager, event);
	if(!found)
	{
		return;
	}
	for(u32 idx = 0;
		idx < EVENT_MAX_LISTENERS;
		++idx)
	{
		if(found->listeners[idx].callback)
		{
			EventManagerFreeListener(&found->listeners[idx]);
		}
	}
	found->b_in_use = false;
	found->version = (found->version + 1) & 0xFFFF;
}

global_f event_handle_t
EventManagerBind(event_manager_t *event_manager, u32 event, event_callback_t *callback, void *context, u32 owner)
{
	event_t *found = EventManagerFindEvent(event_manager, event);
	if(!event_manager)
	{
		return EVENT_HANDLE_NONE; // no manager: nobody to tell
	}
	if(!found || !callback)
	{
		LOG(LogEvent, Error, "EventManagerBind: event %u does not exist (or no function to call)", event);
		return EVENT_HANDLE_NONE;
	}
	for(u32 idx = 0;
		idx < EVENT_MAX_LISTENERS;
		++idx)
	{
		event_listener_t *listener = &found->listeners[idx];
		if(listener->callback)
		{
			continue;
		}
		listener->callback = callback;
		listener->context = context;
		listener->owner = owner;
		event_handle_t handle;
		handle.value = (((event & 0xFFFF)) << 20) | (idx << 16) | listener->version;
		return handle;
	}
	LOG(LogEvent, Error, "The event %s has no room for another listener (EVENT_MAX_LISTENERS is %u)", found->name,
	    EVENT_MAX_LISTENERS);
	return EVENT_HANDLE_NONE;
}

global_f b32
EventManagerUnbind(event_manager_t *event_manager, event_handle_t handle)
{
	u32 event_slot = handle.value >> 20;
	u32 listener_slot = (handle.value >> 16) & 0xF;
	u32 version = handle.value & 0xFFFF;
	if(!event_manager || (event_slot == 0) || (event_slot > EVENT_MANAGER_MAX_EVENTS))
	{
		return false;
	}
	event_t *event = &event_manager->events[event_slot - 1];
	event_listener_t *listener = &event->listeners[listener_slot];
	if(!event->b_in_use || !listener->callback || (listener->version != version))
	{
		return false;
	}
	EventManagerFreeListener(listener);
	return true;
}

global_f u32
EventManagerUnbindOwner(event_manager_t *event_manager, u32 owner)
{
	u32 count = 0;
	for(u32 event_idx = 0;
		event_manager && (event_idx < EVENT_MANAGER_MAX_EVENTS);
		++event_idx)
	{
		event_t *event = &event_manager->events[event_idx];
		for(u32 idx = 0;
			event->b_in_use && (idx < EVENT_MAX_LISTENERS);
			++idx)
		{
			event_listener_t *listener = &event->listeners[idx];
			if(listener->callback && (listener->owner == owner))
			{
				EventManagerFreeListener(listener);
				++count;
			}
		}
	}
	return count;
}

global_f u32
EventManagerDestroyOwner(event_manager_t *event_manager, u32 owner)
{
	u32 count = 0;
	for(u32 idx = 0;
		event_manager && (idx < EVENT_MANAGER_MAX_EVENTS);
		++idx)
	{
		event_t *event = &event_manager->events[idx];
		if(event->b_in_use && (event->owner == owner))
		{
			EventManagerDestroyEvent(event_manager, ((event->version & 0xFFFF) << 16) | (idx + 1));
			++count;
		}
	}
	return count;
}

global_f void
EventManagerBroadcast(event_manager_t *event_manager, u32 event, void *payload)
{
	event_t *found = EventManagerFindEvent(event_manager, event);
	if(!found)
	{
		return;
	}
	// The ones there now, with the version they have now: one unbound meanwhile is not called, one bound meanwhile (in its
	// slot, even with the same version) waits for the next broadcast.
	u32 bound = 0;
	u32 versions[EVENT_MAX_LISTENERS];
	for(u32 idx = 0;
		idx < EVENT_MAX_LISTENERS;
		++idx)
	{
		versions[idx] = found->listeners[idx].version;
		if(found->listeners[idx].callback)
		{
			bound |= (1u << idx);
		}
	}
	for(u32 idx = 0;
		idx < EVENT_MAX_LISTENERS;
		++idx)
	{
		event_listener_t *listener = &found->listeners[idx];
		if(!(bound & (1u << idx)) || !found->b_in_use || !listener->callback || (listener->version != versions[idx]))
		{
			continue;
		}
		listener->callback(listener->context, payload);
	}
}

global_f u32
EventManagerListenerCount(event_manager_t *event_manager, u32 event)
{
	event_t *found = EventManagerFindEvent(event_manager, event);
	u32 count = 0;
	for(u32 idx = 0;
		found && (idx < EVENT_MAX_LISTENERS);
		++idx)
	{
		count += found->listeners[idx].callback ? 1 : 0;
	}
	return count;
}
