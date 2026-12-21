/* date = December 21st 2026 */

/* The block of an asset of one of the game's classes (asset_types.h, game_types.h), read and written with the game's reflection:
 *
 *     asset Dialog
 *     {
 *         widget "../data/widgets/dialog_widget.asset"
 *         speaker { name "Kira" }
 *         line { speaker "Kira" text "You are late." }
 *         line { speaker "Jax" text "Traffic." }
 *     }
 *
 * Its members by name, as any reflected struct; each of its lists (a buffer_t member) as one block per element, with the word of its
 * elements (game_asset_list_desc_t), in order. The lists' elements are asked from an arena, exactly as many as the file has: the text
 * is read twice, once to count them. A member the struct does not have is skipped with a warning, as in every file. */

struct game_asset_type_t;

#define GAME_ASSET_FILE_MAX_SIZE Kilobyte(256) // the text of the biggest one written

/** The asset's block (from its '{') into data, its struct, which keeps what the file does not say; its lists' elements from arena.
 * False (the reader says why) if the text is wrong or the lists do not fit in arena. */
global_f b32
GameAssetRead(serializer_reader_t *reader, game_asset_type_t *type, void *data, arena_t *arena);

/** Its block: the members of its struct that are not lists, then each list's elements. */
global_f void
GameAssetWriteBlock(serializer_writer_t *writer, game_asset_type_t *type, void *data);
