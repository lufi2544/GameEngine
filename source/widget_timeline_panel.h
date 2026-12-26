/* date = December 26th 2026 */

/* The timelines of a widget (widget_asset.h), under its drawing in the widget tool:
 *
 *     [ open v ] [+ New] [Play] [+ Track v]  0.30 / 0.60 s  [Fold]
 *                       0       0.2      0.4      0.6
 *     panel  opacity    <>----------<>    |
 *     title  y               <>-----------|----------<>
 *
 *   - Play, or dragging over the seconds, shows the widget as it is then, in its drawing: nothing of it is written to its elements. A click on the
 *     drawing goes back to the widget as it is;
 *   - a line is a track: one number of one element. A double click on it makes a key there, with what it says there already; dragging a key moves it in
 *     time (Ctrl: in steps of WIDGET_TIMELINE_SNAP); Backspace deletes the key picked or, without one, the track;
 *   - what is picked here has its values on the right, in place of the element's: only one of the two is picked at a time.
 *
 * It is a piece of the widget tool (its undo, its save), in a file of its own. */

#if WITH_EDITOR

#define WIDGET_TIMELINE_TOP          32.0f  // its buttons
#define WIDGET_TIMELINE_RULER        18.0f  // the seconds
#define WIDGET_TIMELINE_ROW          22.0f  // a track
#define WIDGET_TIMELINE_NAMES_WIDTH  170.0f
#define WIDGET_TIMELINE_SIDE         18.0f  // pixels before the first second and after the last one
#define WIDGET_TIMELINE_KEY          6.0f   // half of a key
#define WIDGET_TIMELINE_STEPS        100.0f // a second in this many: where a key can be
#define WIDGET_TIMELINE_SNAP_STEPS   20.0f  // ... with Ctrl
#define WIDGET_TIMELINE_NEW_SECONDS  0.6f

enum enum_widget_timeline_drag
{
	WidgetTimelineDrag_None,
	WidgetTimelineDrag_Second,
	WidgetTimelineDrag_Key,
};

struct widget_timeline_panel_t
{
	u32 timeline;   // the one that is shown, WIDGET_TIMELINES_MAX = none
	b32 b_picked;   // it, its track or its key are what is picked, not an element
	u32 track;      // of the asset, WIDGET_TRACKS_MAX = none
	u32 key;        // of that track, WIDGET_KEYS_MAX = none
	b32 b_folded;

	b32 b_seen;     // the drawing is as it is at this second
	b32 b_playing;
	f32 second;

	u32 drag;       // enum_widget_timeline_drag
	ui_rect_t lanes; // the seconds and the lines, in the window
	u32 first_row;  // of the lines, when they do not fit
};

struct widget_tool_t;

/** Nothing picked, the first timeline shown if there is one: another widget was opened. */
global_f void
WidgetTimelinePanelReset(widget_tool_t *tool);

/** After any change of the widget (undo too): what was picked and is not there any more is not. */
global_f void
WidgetTimelinePanelCheck(widget_tool_t *tool);

/** The widget is seen as it is, and nothing of the timelines is picked: an element is. */
global_f void
WidgetTimelinePanelLetGo(widget_tool_t *tool);

/** The pixels it takes under the drawing, in a window of this height. */
global_f f32
WidgetTimelinePanelHeight(widget_tool_t *tool, f32 window_height);

global_f void
WidgetTimelinePanelBuild(widget_tool_t *tool, ui_state_t *ui, ui_input_t *input, ui_rect_t rect, f32 dt);

/** Its values, on the right: of the timeline, of the track and of the key that are picked. */
global_f void
WidgetTimelinePanelBuildProperties(widget_tool_t *tool, ui_state_t *ui);

/** The key picked goes or, without one, its track. */
global_f void
WidgetTimelinePanelDeletePicked(widget_tool_t *tool);

/** A new timeline, with a free name and no tracks: it is shown. WIDGET_TIMELINES_MAX, with a notice, if there is no room. */
global_f u32
WidgetTimelineAdd(widget_tool_t *tool);

/** With its tracks. */
global_f void
WidgetTimelineDelete(widget_tool_t *tool, u32 timeline);

/** Its tracks follow, and its blueprint when the widget is saved. False, with a notice, if the name is empty or of another one. */
global_f b32
WidgetTimelineRename(widget_tool_t *tool, u32 timeline, char *name, u32 length);

/** Not less than its last key, with a notice. */
global_f void
WidgetTimelineSetSeconds(widget_tool_t *tool, u32 timeline, f32 seconds);

/** A track of the timeline shown that moves this element (WIDGET_ELEMENTS_MAX: the whole widget): the first thing of it that none moves yet, with a key at
 * each end that says what it is now. It is picked. WIDGET_TRACKS_MAX, with a notice, if there is no room or nothing left to move. */
global_f u32
WidgetTimelineAddTrack(widget_tool_t *tool, u32 element);

global_f void
WidgetTimelineDeleteTrack(widget_tool_t *tool, u32 track);

/** It moves another thing of its element, its keys as they are. False, with a notice, if another track does. */
global_f b32
WidgetTimelineSetWhat(widget_tool_t *tool, u32 track, u32 what);

/** A key at this second, that says what the track said there: picked. If there is one there already, that one is picked. False, with a notice, without room. */
global_f b32
WidgetTimelineAddKey(widget_tool_t *tool, u32 track, f32 second);

/** The last key of a track goes with it. */
global_f void
WidgetTimelineDeleteKey(widget_tool_t *tool, u32 track, u32 key);

/** As near of this second as the keys around it and the ends let it be. */
global_f void
WidgetTimelineMoveKey(widget_tool_t *tool, u32 track, u32 key, f32 second);

/** An element is called another way (to), or is not there any more (to: none): its tracks follow, or go. */
global_f void
WidgetTimelineFollowElement(widget_tool_t *tool, name_t from, name_t to);

#endif // WITH_EDITOR
