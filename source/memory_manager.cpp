/* date = December 19th 2026 */

/* memory_manager.h. Included from core.cpp. */

global_f u64
MemoryManagerSizeFor(memory_sandbox_desc_t *table, u32 count)
{
	u64 size = 1; // push_arena asks for used + size < size: the last byte of the parent is never given
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		size += table[idx].size;
	}
	return size;
}

global_f b32
MemoryManagerInit(memory_manager_t *manager, arena_t *parent, memory_sandbox_desc_t *table, u32 count)
{
	*manager = {};
	if(count > MEMORY_MANAGER_MAX_SANDBOXES)
	{
		LOG(LogMemory, Error, "%u sandboxes: MEMORY_MANAGER_MAX_SANDBOXES is %u", count, MEMORY_MANAGER_MAX_SANDBOXES);
		return false;
	}
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		if(table[idx].type != idx)
		{
			LOG(LogMemory, Error, "Row %u of the sandbox table has id %u: the rows go in id order", idx, table[idx].type);
			return false;
		}
	}
	u64 needed = MemoryManagerSizeFor(table, count);
	u64 available = parent->size - parent->used;
	if(needed > available)
	{
		LOG(LogMemory, Error, "The sandboxes need %llu bytes and there are %llu", needed, available);
		return false;
	}

	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		manager->table[idx] = table[idx];
		manager->sandboxes[idx] = push_arena(parent, table[idx].size);
	}
	manager->count = count;
	return true;
}

global_f arena_t*
MemoryManagerRequest(memory_manager_t *manager, u32 type)
{
	if(type >= manager->count)
	{
		return 0;
	}
	return &manager->sandboxes[type];
}

global_f u64
MemoryManagerTaken(memory_manager_t *manager, u32 type)
{
	if(type >= manager->count)
	{
		return 0;
	}
	arena_t *memory = &manager->sandboxes[type];
	return (u64)manager->table[type].size - ((u64)memory->size - (u64)memory->used);
}

global_f b32
EngineMemoryInit(arena_t *memory, memory_sandbox_desc_t *table)
{
	return MemoryManagerInit(&g_engine_memory, memory, table, enum_memory_sandbox_num);
}

global_f arena_t*
EngineRequestMemory(u32 type)
{
	return MemoryManagerRequest(&g_engine_memory, type);
}

global_f u64
EngineMemoryTaken(u32 type)
{
	return MemoryManagerTaken(&g_engine_memory, type);
}
