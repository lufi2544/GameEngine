/* image_writer.cpp: PNG encoding of image_t, checked by decoding it again with upng. */

TEST_SUITE_BEGIN("image_writer");

// Scratch arena for these tests, carved once from the permanent memory.
static arena_t*
TestsImageArena()
{
	static arena_t arena;
	static bool b_initialized = false;
	if(!b_initialized)
	{
		arena = push_arena(&g_memory.permanent, Megabyte(64)); // a 1080p round trip needs ~50 MB (image, PNG, upng buffers)
		b_initialized = true;
	}

	reset_arena(&arena);
	return &arena;
}

// Every pixel different, so a swapped row, channel or byte shows up.
static void
TestsFillPattern(image_t *image)
{
	for(u32 y = 0;
		y < image->height;
		++y)
	{
		for(u32 x = 0;
			x < image->width;
			++x)
		{
			u8 *pixel = image->pixels + ((u64)y * image->width + x) * 4;
			pixel[0] = (u8)(x * 7 + y);
			pixel[1] = (u8)(y * 13 + x * 3);
			pixel[2] = (u8)(x ^ y);
			pixel[3] = (u8)(255 - x - y);
		}
	}
}

static void
TestsEncodeDecodeAndCompare(u32 width, u32 height)
{
	arena_t *arena = TestsImageArena();

	image_t image = {};
	image.width = width;
	image.height = height;
	image.pixels = (u8*)push_size(arena, (u64)width * height * 4);
	TestsFillPattern(&image);

	u64 png_size = 0;
	u8 *png = ImageEncodePNG(arena, &image, &png_size);
	REQUIRE_NE(png, nullptr);
	REQUIRE_GT(png_size, 0u);

	upng_t *decoded = upng_new_from_bytes(arena, png, (unsigned long)png_size);
	REQUIRE_NE(decoded, nullptr);
	upng_decode(arena, decoded);

	REQUIRE_EQ(upng_get_error(decoded), UPNG_EOK);
	CHECK_EQ(upng_get_width(decoded), width);
	CHECK_EQ(upng_get_height(decoded), height);
	CHECK_EQ(upng_get_format(decoded), UPNG_RGBA8);
	CHECK_EQ(memcmp(upng_get_buffer(decoded), image.pixels, (size_t)width * height * 4), 0);
}

TEST_CASE("CRC32 matches the standard check value")
{
	const char *text = "123456789";
	CHECK_EQ(ImageCRC32(0, (const u8*)text, 9), 0xCBF43926u);
}

TEST_CASE("CRC32 can be computed in pieces")
{
	const char *text = "123456789";
	u32 crc = ImageCRC32(0, (const u8*)text, 4);
	crc = ImageCRC32(crc, (const u8*)text + 4, 5);
	CHECK_EQ(crc, 0xCBF43926u);
}

TEST_CASE("Adler32 matches the known value")
{
	const char *text = "Wikipedia";
	CHECK_EQ(ImageAdler32((const u8*)text, 9), 0x11E60398u);
}

TEST_CASE("small image: encode and decode give the same pixels")
{
	TestsEncodeDecodeAndCompare(7, 5);
}

TEST_CASE("image bigger than one stored block (65535 bytes) is split correctly")
{
	// 200 x 100 x 4 + 100 filter bytes = 80100 bytes -> 2 blocks.
	TestsEncodeDecodeAndCompare(200, 100);
}

TEST_CASE("1080p screenshot size round trips")
{
	TestsEncodeDecodeAndCompare(1920, 1080);
}

TEST_CASE("encoding uses only the memory of the file itself")
{
	arena_t *arena = TestsImageArena();
	
	image_t image = {};
	image.width = 320;
	image.height = 200;
	image.pixels = (u8*)push_size(arena, 320 * 200 * 4);
	TestsFillPattern(&image);
	
	u64 used_before = arena->used;
	u64 size = 0;
	u8 *png = ImageEncodePNG(arena, &image, &size);
	REQUIRE_NE(png, nullptr);
	CHECK_EQ(arena->used - used_before, size);
}

TEST_CASE("encoding fails softly when the arena is too small")
{
	arena_t *big = TestsImageArena();
	arena_t tiny_arena = push_arena(big, 1024);

	image_t image = {};
	image.width = 64;
	image.height = 64;
	image.pixels = (u8*)push_size(big, 64 * 64 * 4);

	u64 size = 123;
	CHECK_EQ(ImageEncodePNG(&tiny_arena, &image, &size), nullptr);
	CHECK_EQ(size, 0u);
	CHECK_EQ(tiny_arena.used, 0u);
}

TEST_SUITE_END();
