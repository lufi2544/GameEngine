/* date = December 17th 2026 */

global_f b32
SerializerDiskWrite(char *path, buffer_t buffer)
{
	return PlatformWriteFile(path, buffer.data, buffer.size);
}

global_f b32
SerializerDiskRead(arena_t *arena, char *path, buffer_t *out)
{
	return PlatformReadFile(arena, path, out);
}
