/* date = January 21st 2026 3:56 pm */

#include "mayorana.h"
#include "windows_names.h" // near and far: windows.h takes them as macros
#include "array.h" // ARRAY_AT: a fixed array indexed with its size checked

/// REFLECTION
// Runtime side of the reflection system (type_definition, member_definition...), shared with the tool: first, game_api.h measures
// member_definition. Its debug printers (and the generated ones) say printf: here it is ours, no CRT. Goes away when the tool is cleaned.
#define printf console_print
#include "reflection_includes.h"

#include "globals.h"

/// PLATFORM
#include "platform.h"

#include "window.h"
#include "window_manager.h"
#include "math_lib.h"
#include "name.h" // name_t: the texts the engine keeps (before everything that has one)
#include "class_desc.h"  // class_desc_t: a component or an asset by its name, the engine's and the game's
#include "asset_types.h" // soft_asset_t and the game's classes of asset: the game sees them too
#include "camera_effect.h" // asset CameraEffect: the game sees it
#include "widget_animation.h" // asset WidgetAnimation: the game sees it
#include "text.h"
#include "log.h"
#include "paths.h"
#include "content.h" // what is read of data/: from its folders, or from game.pack
#include "trace.h"
#include "trace_file.h"
#include "command_line.h"
#include "reflection_table.h" // the reflected types, the engine's and the added ones: one table
#include "serializer.h"
#include "serializer_disk.h"
#include "project.h" // the game that is open: its folder in projects/
#include "widget_types.h"  // widgets: what the game names and gets (handles, ids, events)
#include "widget_asset.h"  // asset Widget: its elements (asset_file.h reads it)
#include "asset_file.h"
#include "addon_shape.h"
#include "addon_effects.h"
#include "animation.h"
#include "input.h" // input_t: before engine.h, game_api.h passes it to GameUpdate
#include "event_types.h" // a listener and its handle: the game binds too
#include "input_types.h" // devices, their codes and what happened to them: the game names them in its actions
#include "action_types.h" // action sets, actions and bindings: the game declares its own
#include "input_asset.h" // the same as Data Assets: what the editor edits and the action manager reads
#include "game_mode_types.h" // game modes: the game declares them (GameModuleData) and registers what each one does
#include "perf_budget_types.h" // performance budgets: the game declares them (GamePerfBudgets)
#include "perf_budget.h" // ... checked and copied in the loaded code (game_module.h)

#include "light.h"  // lighting_t goes in the frame and in the level, light_t in the renderer's scene
#include "addon.h"  // addon_proxy_t goes in the renderer's scene
#include "controllable.h" // component Controllable: in application_components.h's typedefs
#include "player_start.h" // component PlayerStart: the same
#include "gameplay_tags.h" // component Tags: the same, and the list of the ones there are
#include "game_module_data.h" // what game.dll declares, copied by the GameModule (game_module_t has it)
#include "engine.h"
#include "camera_component.h" // component Camera: it has a handle, so after actor_types.h
#include "ui_widgets.h"

#include "application_components.h"
#include "game_mode.h"
#include "engine_context.h"    // what the engine calls of the game's components
#include "component_manager.h" // ... and who does it
#include "widget_manager.h"
#include "object_manager.h"      // a Data Asset with values of its own, while the game plays
#include "blueprint.h"           // the asset, the component and who runs them
#include "cook_settings.h" // what goes in the cooked game
#include "cook.h"
#include "asset_references.h" // which asset uses which
#include "asset_files.h" // renaming and duplicating assets
#include "editor_tool.h"
#include "editor_text_import.h" // Data Assets from a text a person writes
#include "editor.h"
#include "telemetry.h"
#include "project_selector.h"
#include "animation_tool.h"
#include "widget_timeline_panel.h" // the timelines of a widget: a piece of its tool
#include "widget_tool.h"
#include "data_asset_inspector.h"
#include "blueprint_editor.h"
#include "editor_references.h"
#include "editor_tags.h"
#include "editor_menu.h"
#include "editor_tab.h"
#include "editor_script.h"
#include "blueprint_functions.h" // the engine's ones (MY_FUNCTION)
#include "player_function_library.h" // ... of going to another level
#include "camera_function_library.h" // ... of the camera
#include "widget_function_library.h" // ... of a widget, for its own blueprint

/// REFLECTION
// Generated on every build by generate_reflection.bat from every MY_STRUCT / MY_ENUM.
// Must stay the LAST include: it uses sizeof and OFFSET_OF of the reflected types, so they all have to be declared.
#include "generated/reflection_generated.h"
#undef printf
