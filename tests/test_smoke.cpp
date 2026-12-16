/* Sanity check of the test harness itself. */

TEST_SUITE_BEGIN("smoke");

TEST_CASE("arena push_size returns consecutive memory")
{
	u8 storage[64];
	arena_t arena = {};
	arena.data = storage;
	arena.size = sizeof(storage);
	
	u8 *a = (u8*)push_size(&arena, 16);
	u8 *b = (u8*)push_size(&arena, 16);
	
	CHECK_EQ(a, storage);
	CHECK_EQ(b, storage + 16);
	CHECK_EQ(arena.used, 32);
}

TEST_SUITE_END();
