/* memory_manager.h: engine sandboxes. */

TEST_SUITE_BEGIN("memory");

TEST_CASE("every sandbox gets the size of k_memory_sandboxes and its own type")
{
	TestsInitEngineMemory();
	
	for(u32 idx = 0; idx < ArrayCount(k_memory_sandboxes); ++idx)
	{
		const memory_sandbox_desc_t *desc = &k_memory_sandboxes[idx];
		arena_t *arena = EngineRequestMemory(desc->type);
		
		REQUIRE_NE(arena, nullptr);
		CHECK_NE(arena->data, nullptr);
		CHECK_EQ(arena->size, desc->size);
		CHECK_EQ(g_sandboxes[desc->type].type, desc->type);
	}
}

TEST_CASE("sandboxes live inside the arena they were carved from and do not overlap")
{
	TestsInitEngineMemory();
	
	u8 *begin = g_tests_engine_memory.data;
	u8 *end = begin + g_tests_engine_memory_original_size;
	
	for(u32 a = 0; a < enum_memory_sandbox_num; ++a)
	{
		arena_t *arena_a = EngineRequestMemory((enum_memory_sandbox)a);
		CHECK(arena_a->data >= begin);
		CHECK(arena_a->data + arena_a->size <= end);
		
		for(u32 b = a + 1; b < enum_memory_sandbox_num; ++b)
		{
			arena_t *arena_b = EngineRequestMemory((enum_memory_sandbox)b);
			bool b_overlap = arena_a->data < arena_b->data + arena_b->size && arena_b->data < arena_a->data + arena_a->size;
			CHECK_FALSE(b_overlap);
		}
	}
}

TEST_CASE("requesting the _num sandbox returns null")
{
	CHECK_EQ(EngineRequestMemory(enum_memory_sandbox_num), nullptr);
}

TEST_SUITE_END();
