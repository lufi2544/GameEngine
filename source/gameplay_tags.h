/* date = December 26th 2026 */

/* Gameplay tags (subsystem GameplayTags), like Unreal's: what an actor is for ("Camera.Battle", "Enemy.Boss"), said apart from its name,
 * that is for people, repeats and changes.
 *
 * - The tags there are: data/game.tags, one file per project, each one with a description if somebody wrote it. In the editor they are picked
 *   from there, never typed (editor_tags.h edits the file; written by hand it is read again by itself, GameplayTagsUpdate).
 * - They go by levels, with dots: whoever asks for "Enemy" finds an "Enemy.Boss" too. Not the other way round, and never an "EnemyBase".
 *   The list always has the ones above each tag.
 * - An actor has them in its component Tags. The code asks for them by their text: renaming one does not change the code.
 *
 * Engine thread only. */

#define GAMEPLAY_TAGS_MAX         512
#define GAMEPLAY_TAG_LENGTH_MAX   64  // of its text, with the 0
#define GAMEPLAY_TAGS_FILE        "game.tags" // in AssetsDir()
#define GAMEPLAY_TAGS_VERSION     1
#define GAMEPLAY_TAGS_FILE_SIZE   Kilobyte(256)
#define GAMEPLAY_TAGS_WATCH_SECONDS 0.5f // how often the file's date is looked at
#define GAMEPLAY_TAGS_REASON_MAX  192
#define ACTOR_TAGS_MAX            8

/* What an actor is for. */
MY_STRUCT(Component=Tags, Callbacks=(Changed))
struct tags_component_t
{
	MY_PROPERTY()
	name_t tags[ACTOR_TAGS_MAX];
};

MY_STRUCT()
struct gameplay_tag_t
{
	MY_PROPERTY()
	name_t name;        // whole: "Enemy.Boss"

	MY_PROPERTY()
	name_t description; // for people, none = nobody wrote it
};

/* What the file has. */
MY_STRUCT()
struct gameplay_tag_list_t
{
	MY_PROPERTY()
	gameplay_tag_t tags[GAMEPLAY_TAGS_MAX];
};

struct gameplay_tags_t
{
	gameplay_tag_list_t list; // in alphabetical order: each one after the one above it
	u32 count;
	string_table_t *string_table;
	char path[PLATFORM_MAX_PATH];
	u64 write_time;           // of the file when it was last read or saved
	f32 watch_seconds;        // since its date was last looked at
};

global_f b32
GameplayTagsInit(gameplay_tags_t *gameplay_tags, arena_t *memory, engine_shared_data_t *shared_data);

/** The file, read again. False (logged) if it is not there or it is wrong: then the list stays as it was. A tag that is not well written is
 * left out (logged). */
global_f b32
GameplayTagsLoad(gameplay_tags_t *gameplay_tags);

/** The list to its file. False (logged) if it could not be written. */
global_f b32
GameplayTagsSave(gameplay_tags_t *gameplay_tags);

/** Every frame of the editor: every GAMEPLAY_TAGS_WATCH_SECONDS, if the file changed it is read again. True if it was. */
global_f b32
GameplayTagsUpdate(gameplay_tags_t *gameplay_tags, f32 dt);

/** The list as the text of its file, and back. False, with error, if it cannot be; reading then changes nothing. */
global_f b32
GameplayTagsWriteText(gameplay_tags_t *gameplay_tags, serializer_writer_t *writer);
global_f b32
GameplayTagsReadText(gameplay_tags_t *gameplay_tags, buffer_t text, char *error);

/** Letters, numbers and _, with a dot between levels. Not empty, nor longer than GAMEPLAY_TAG_LENGTH_MAX. */
global_f b32
GameplayTagIsValid(char *text);

/** If tag is asked, or is under it ("Enemy.Boss" under "Enemy"). */
global_f b32
GameplayTagIsUnder(char *tag, char *asked);

/** The one of the list with this name, 0 if there is none. Good until the list changes. */
global_f gameplay_tag_t*
GameplayTagsFind(gameplay_tags_t *gameplay_tags, name_t name);

/** In the list, and the ones above it. One that is there already is not added again. None, with the reason, if it is not well written or
 * there is no room. The file is not touched. */
global_f name_t
GameplayTagsAdd(gameplay_tags_t *gameplay_tags, char *text, char *reason);

/** Out of the list. False, with the reason, if it is not there or it has others under it. The file is not touched, nor who uses it. */
global_f b32
GameplayTagsRemove(gameplay_tags_t *gameplay_tags, name_t name, char *reason);

/** This one and the ones under it with another name. False, with the reason, if it cannot be: then nothing changed. The file is not touched,
 * nor who uses it. */
global_f b32
GameplayTagsRename(gameplay_tags_t *gameplay_tags, name_t name, char *new_text, char *reason);

/** If the actor has this tag, or one under it. */
MY_GAME_API()
global_f b32
ActorHasTag(actor_t *actor, name_t tag);

/** The first live actor with this tag, or one under it, in creation order. ACTOR_HANDLE_NONE if there is none. */
MY_GAME_API()
global_f actor_handle_t
ActorManagerFindActorByTag(actor_manager_t *actor_manager, name_t tag);

/** This tag on the actor (and the component, if it had none). False (logged) if there is no actor, or no room for it. */
MY_GAME_API()
global_f b32
ActorManagerActorAddTag(actor_manager_t *actor_manager, actor_handle_t handle, name_t tag);

/** Takes this tag and the ones under it from the actor. False if it had none. */
MY_GAME_API()
global_f b32
ActorManagerActorRemoveTag(actor_manager_t *actor_manager, actor_handle_t handle, name_t tag);
