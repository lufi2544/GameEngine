/* date = December 20th 2026 */

/* The game's input, as events (subsystem InputManager): one event per device (event_manager.h), broadcast once for each thing
 * that happened to it this frame, with an input_event_t:
 *
 *     Space goes down -> broadcast of the Keyboard event, { Keyboard, Space, bool, pressed }
 *     next frames     -> { Keyboard, Space, bool, held }, every frame
 *     it goes up      -> { Keyboard, Space, bool, released }
 *     the mouse moves -> broadcast of the Mouse event, { Mouse, MoveX, float, axis, 12 }
 *
 * Whoever wants a device listens to its event (InputManagerDeviceEvent) and looks at the payload: the action manager does
 * (action_manager.h). It reads the frame's input_t: the editor, the camera and the engine's keys go on reading g_input.
 *
 * A new device (a gamepad) = its InputDevice_ and its codes (input_types.h) + its row in k_input_devices + the platform
 * writing its state. Types the game sees: input_types.h. */

struct input_manager_t
{
	u32 device_events[InputDevice_Num]; // the event of each device; 0 for InputDevice_None
	s32 last_mouse_x;                   // where the mouse was last frame: it moved by the difference
	s32 last_mouse_y;
	b32 b_mouse_known;                  // false until the first frame: no difference to give
	b32 b_mouse_captured;               // this frame's (InputManagerUpdate)
	b32 b_button_taken[MouseButton_Num]; // pressed while the mouse was a UI's: says nothing until it is released
};

/** Makes an event per device: the EventManager starts first. False (logged) without it or without room. */
global_f b32
InputManagerInit(input_manager_t *input_manager, arena_t *memory, engine_shared_data_t *shared_data);

/** The event a device's things are broadcast on, 0 if it has none. */
global_f u32
InputManagerDeviceEvent(input_manager_t *input_manager, u32 device);

/** Once per frame, before the game: every key, button and axis that did something this frame, broadcast on its device's
 * event. b_keyboard_captured: somebody is typing (the editor's UI), the keyboard says nothing. b_mouse_captured: the mouse is over
 * a UI (the game's or the editor's): a button pressed now says nothing until it is released (a click on a button of the UI is not
 * a shot in the world), and the wheel neither; a button pressed before goes on as always. */
global_f void
InputManagerUpdate(input_manager_t *input_manager, event_manager_t *event_manager, input_t *input, b32 b_keyboard_captured,
                   b32 b_mouse_captured);
