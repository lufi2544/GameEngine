/* date = December 25th 2026 */
#if WITH_EDITOR

/* Data Assets made from a text that a person writes (a dialog: data/dialogs/bar.txt). Which classes and where their texts are, the class says
 * (asset_type_desc_t::text_extension, text_folder); what a text means, only the game knows (GameModuleImportText). Here are the files:
 *   - a text is read whole, and all of it is written or nothing: one thing wrong and no asset is touched;
 *   - each asset says the text it comes from (its source). One made by hand, or from another text, is never written over;
 *   - only what changes is written: importing again a text that is the same touches no file;
 *   - an asset whose text no longer names it stays (somebody may use it), and it is said.
 * Import (the browser) reads every text. By itself, once a second: a text that was imported before and has changed. */

#define EDITOR_TEXT_IMPORT_FILES_MAX 64   // texts whose date is remembered; more are only read with Import
#define EDITOR_TEXT_IMPORT_SECONDS   1.0f

/* A text, as it was the last time it was looked at. */
struct editor_text_file_t
{
	name_t path;
	u64 write_time;
};

struct editor_text_import_t
{
	editor_text_file_t files[EDITOR_TEXT_IMPORT_FILES_MAX];
	u32 file_count;
	f32 wait; // seconds until they are looked at again
};

/* What an import did. */
struct editor_text_import_result_t
{
	u32 text_count;    // the texts read
	u32 asset_count;   // what they say
	u32 written_count; // the ones that were new or had changed
	u32 failed_count;  // the texts with something wrong
	char error[TEXT_IMPORT_MESSAGE_MAX + 128];   // the first: "bar.txt, line 5: ..."
	char warning[TEXT_IMPORT_MESSAGE_MAX + 128]; // the same, of what is imported anyway
};

/** Who reads a text: the game (GameModuleImportText). */
typedef b32 editor_text_read_t(engine_shared_data_t *shared_data, text_import_t *import);

/** The texts of every class that has them, in its folders ("dialogs", wherever in root: AssetsDir()) and the ones inside them. b_changed_only: just the ones that were imported before and have
 * changed since they were last looked at. If something was written, the registry has to be scanned again (who calls does it). */
global_f void
EditorTextImport(editor_text_import_t *text_import, engine_shared_data_t *shared_data, char *root, editor_text_read_t *read, b32 b_changed_only,
                 editor_text_import_result_t *result);

#endif // WITH_EDITOR
