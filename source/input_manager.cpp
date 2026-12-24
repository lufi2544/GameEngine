/* date = December 20th 2026 */

/* input_manager.h. */

typedef void input_device_update_t(input_manager_t *input_manager, event_manager_t *event_manager, input_t *input, u32 event);

struct input_device_desc_t
{
	u32 device;                     // enum_input_device
	char *name;
	u32 code_count;                 // its codes go from 0 to this
	input_device_update_t *update;  // what happened to it this frame, broadcast on its event; 0 = nothing (None)
};

/** A key or a button: pressed, held or released this frame (pressed and released both, if it was that quick). */
internal_f void
InputManagerBroadcastButton(event_manager_t *event_manager, u32 event, u32 device, u32 code, b32 b_down, b32 b_pressed,
                            b32 b_released)
{
	input_event_t payload = {};
	payload.device = device;
	payload.code = code;
	payload.type = InputValue_Bool;
	if(b_pressed)
	{
		payload.phase = InputPhase_Pressed;
		payload.b_value = true;
		EventManagerBroadcast(event_manager, event, &payload);
	}
	else if(b_down)
	{
		payload.phase = InputPhase_Held;
		payload.b_value = true;
		EventManagerBroadcast(event_manager, event, &payload);
	}
	if(b_released)
	{
		payload.phase = InputPhase_Released;
		payload.b_value = false;
		EventManagerBroadcast(event_manager, event, &payload);
	}
}

internal_f void
InputManagerBroadcastAxis(event_manager_t *event_manager, u32 event, u32 device, u32 code, f32 value)
{
	if(value == 0.0f)
	{
		return;
	}
	input_event_t payload = {};
	payload.device = device;
	payload.code = code;
	payload.type = InputValue_Float;
	payload.phase = InputPhase_Axis;
	payload.f_value = value;
	EventManagerBroadcast(event_manager, event, &payload);
}

internal_f void
InputManagerUpdateKeyboard(input_manager_t *input_manager, event_manager_t *event_manager, input_t *input, u32 event)
{
	for(u32 key = InputKey_None + 1;
		key < InputKey_Num;
		++key)
	{
		InputManagerBroadcastButton(event_manager, event, InputDevice_Keyboard, key, input->keys[key],
		                            input->keys_pressed_this_frame[key], input->keys_released_this_frame[key]);
	}
}

internal_f void
InputManagerUpdateMouse(input_manager_t *input_manager, event_manager_t *event_manager, input_t *input, u32 event)
{
	input_mouse_t *mouse = &input->mouse;
	for(u32 button = 0;
		button < MouseButton_Num;
		++button)
	{
		// A press over a UI is the UI's: this button says nothing until it goes up (its release neither).
		if(mouse->buttons_pressed_this_frame[button] && input_manager->b_mouse_captured)
		{
			input_manager->b_button_taken[button] = true;
		}
		if(input_manager->b_button_taken[button])
		{
			if(!mouse->buttons[button])
			{
				input_manager->b_button_taken[button] = false;
			}
			continue;
		}
		// enum_mouse_input starts with the buttons, in enum_mouse_button's order.
		InputManagerBroadcastButton(event_manager, event, InputDevice_Mouse, MouseInput_Left + button, mouse->buttons[button],
		                            mouse->buttons_pressed_this_frame[button], mouse->buttons_released_this_frame[button]);
	}
	if(input_manager->b_mouse_known)
	{
		InputManagerBroadcastAxis(event_manager, event, InputDevice_Mouse, MouseInput_MoveX, (f32)(mouse->x - input_manager->last_mouse_x));
		InputManagerBroadcastAxis(event_manager, event, InputDevice_Mouse, MouseInput_MoveY, (f32)(mouse->y - input_manager->last_mouse_y));
	}
	if(!input_manager->b_mouse_captured)
	{
		InputManagerBroadcastAxis(event_manager, event, InputDevice_Mouse, MouseInput_Wheel, mouse->wheel);
	}
	input_manager->last_mouse_x = mouse->x;
	input_manager->last_mouse_y = mouse->y;
	input_manager->b_mouse_known = true;
}

static const input_device_desc_t k_input_devices[] =
{
	{ InputDevice_None,     "none",     0,              0                          },
	{ InputDevice_Keyboard, "keyboard", InputKey_Num,   InputManagerUpdateKeyboard },
	{ InputDevice_Mouse,    "mouse",    MouseInput_Num, InputManagerUpdateMouse    },
};
static_assert((ArrayCount(k_input_devices)) == InputDevice_Num, "Every input device needs its row, in enum order");
static_assert((u32)MouseButton_Num == (u32)MouseInput_MoveX, "The mouse's buttons come first in enum_mouse_input");

global_f b32
InputManagerInit(input_manager_t *input_manager, arena_t *memory, engine_shared_data_t *shared_data)
{
	event_manager_t *event_manager = SUBSYSTEM(shared_data, EventManager);
	if(!event_manager)
	{
		LOG(LogInput, Error, "The input manager needs the event manager: the game gets no input");
		return false;
	}
	for(u32 idx = 0;
		idx < ArrayCount(k_input_devices);
		++idx)
	{
		input_device_desc_t *desc = (input_device_desc_t*)&k_input_devices[idx]; // k_ tables are the only const
		if(!desc->update)
		{
			continue;
		}
		char name[EVENT_NAME_MAX];
		text_format(name, sizeof(name), "input %s", desc->name);
		input_manager->device_events[desc->device] = EventManagerCreateEvent(event_manager, name, EventOwner_Engine);
		if(!input_manager->device_events[desc->device])
		{
			return false; // logged
		}
	}
	return true;
}

global_f u32
InputManagerDeviceEvent(input_manager_t *input_manager, u32 device)
{
	if(!input_manager || (device >= InputDevice_Num))
	{
		return 0;
	}
	return input_manager->device_events[device];
}

global_f void
InputManagerUpdate(input_manager_t *input_manager, event_manager_t *event_manager, input_t *input, b32 b_keyboard_captured,
                   b32 b_mouse_captured)
{
	if(!input_manager || !event_manager)
	{
		return;
	}
	input_manager->b_mouse_captured = b_mouse_captured;
	TRACE(InputManagerUpdate);
	for(u32 idx = 0;
		idx < ArrayCount(k_input_devices);
		++idx)
	{
		input_device_desc_t *desc = (input_device_desc_t*)&k_input_devices[idx];
		if(!desc->update || (b_keyboard_captured && (desc->device == InputDevice_Keyboard)))
		{
			continue;
		}
		desc->update(input_manager, event_manager, input, input_manager->device_events[desc->device]);
	}
}
