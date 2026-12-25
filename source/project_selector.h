/* date = December 25th 2026 */

/* What the editor is when it is opened without a project: the list of the ones there are (project.h), to open one, make a new one or give one
 * another name. It never deletes any.
 *
 * It is a tool (editor_tool.h), but not in the Tools list: it goes before the editor. Opening a project starts another editor with
 * --project and closes this one, because the memory is reserved once, at start, with the sizes the project's configuration says. One whose
 * code was never built here (a new one, or just downloaded) is built first: without it the editor does not start. */

#if WITH_EDITOR

#define PROJECT_SELECTOR_TOOL        "projects" // its name in k_editor_tools
#define PROJECT_SELECTOR_LIST_MEMORY (sizeof(project_t) * (PROJECTS_MAX + 1))
#define PROJECT_SELECTOR_WIDTH       640.0f     // of its panel, in the middle of the window
#define PROJECT_SELECTOR_ROW_HEIGHT  34.0f
#define PROJECT_SELECTOR_BUILD_OUTPUT "project_build.log" // in LogsDir()

/* What is being typed, under the list. */
enum enum_project_selector_ask
{
	ProjectSelectorAsk_None,
	ProjectSelectorAsk_New,
	ProjectSelectorAsk_Rename, // the picked one

	ProjectSelectorAsk_Num
};

struct project_selector_t
{
	engine_t *engine;          // 0 in the tests of its window
	arena_t *list_memory;      // of `projects`: emptied each time they are found again
	arena_t *strings_memory;   // of `string_table`: the same
	string_table_t string_table;
	project_t *projects;       // PROJECTS_MAX
	u32 count;
	u32 picked;                // of `projects`; count = none

	u32 ask;                   // enum_project_selector_ask
	b32 b_ask_new;             // it was just asked: its field takes the keyboard
	char name[PROJECT_NAME_MAX];

	char open_folder[PROJECT_FOLDER_MAX]; // the one that was asked to be opened this frame, "" = none
	platform_process_t *build;               // its code being built, before opening it; 0 = none
	char build_folder[PROJECT_FOLDER_MAX];
	editor_notice_t notice;
};

global_f void
ProjectSelectorInit(project_selector_t *project_selector, arena_t *list_memory, arena_t *strings_memory);

/** Finds the projects again; folder ends up picked ("" or one that is not there, the first one). */
global_f void
ProjectSelectorFind(project_selector_t *project_selector, char *folder);

/** A frame of its window: open_folder says if one was asked to be opened. */
global_f void
ProjectSelectorUpdate(project_selector_t *project_selector, ui_state_t *ui, ui_input_t *input, ui_draw_list_t *draw, font_t *font, f32 dt);

// As a tool: its row in k_editor_tools.
enum enum_project_selector_sandbox
{
	ProjectSelectorSandbox_List,
	ProjectSelectorSandbox_Strings,

	ProjectSelectorSandbox_Num
};

static const memory_sandbox_desc_t k_project_selector_sandboxes[] =
{
	{ ProjectSelectorSandbox_List,    PROJECT_SELECTOR_LIST_MEMORY + Kilobyte(1) },
	{ ProjectSelectorSandbox_Strings, PROJECT_STRINGS_MEMORY                     },
};
static_assert((ArrayCount(k_project_selector_sandboxes)) == ProjectSelectorSandbox_Num, "One row per sandbox, in enum order");

global_f void
ProjectSelectorToolInit(engine_t *engine, memory_manager_t *memory);

global_f void
ProjectSelectorToolUpdate(editor_tool_frame_t *frame);

#endif // WITH_EDITOR
