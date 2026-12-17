/* date = December 17th 2026 */

/* Moves a serializer buffer (serializer.h) to and from disk. The serializer never knows where its bytes go: this is
 * the disk destination. Another destination (network) would take the same buffer and send it through a socket. */

/** Writes the buffer as the whole file (created or overwritten). */
global_f b32
SerializerDiskWrite(char *path, buffer_t buffer);

/** Reads the whole file into the arena (with a 0 after it, see PlatformReadFile), ready for SerializerReaderBegin. */
global_f b32
SerializerDiskRead(arena_t *arena, char *path, buffer_t *out);
