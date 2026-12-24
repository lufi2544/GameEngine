/* date = December 22nd 2026 */

/* The reflected types the engine knows, in one table: its own (all_type_definitions, generated on every build) and the ones added after
 * them (MetaType_num + n), what a module that is loaded declares. Whoever looks a type up (the serializer, the editor, the configuration)
 * does not know whose it is. Written only when something is added or removed (engine thread); read by anyone. */

/** The type of this number, its own or an added one; 0 if there is none. */
global_f type_definition*
ReflectionFindType(u32 meta_type);

/** The number of the type with this name, its own or an added one; MetaType_none if there is none. */
global_f u32
ReflectionFindTypeByName(char *name);

/** These types are the added ones from now on: right after the engine's (MetaType_num + idx), so whoever adds them numbers their members
 * that way. Not copied: whoever adds them keeps them while they are added. */
global_f void
ReflectionAddTypes(type_definition *types, u32 count);

/** No added types: only the engine's own. */
global_f void
ReflectionRemoveAddedTypes();
