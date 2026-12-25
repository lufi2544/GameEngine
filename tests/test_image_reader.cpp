/* image_reader.cpp: PNGs made by another encoder (tests/data/png, Python's zlib), broken files, and the game's textures. */

TEST_SUITE_BEGIN("image_reader");

#define TESTS_PNG "../../../tests/data/png/"

static buffer_t
TestsReadPNGFile(arena_t *arena, char *path)
{
	buffer_t file = {};
	CAPTURE(TestsText(path));
	REQUIRE(PlatformReadFile(arena, path, &file));
	return file;
}

TEST_CASE("every way of writing a PNG gives the same pixels")
{
	struct { const char *file; u32 width; u32 height; b32 b_alpha; } cases[] =
	{
		{ "rgba_stored.png",    61,  40,  true  }, // blocks without compression
		{ "rgba_fixed.png",     61,  40,  true  }, // deflate's own codes
		{ "rgba_dynamic.png",   61,  40,  true  }, // the block's own codes
		{ "rgba_many_idat.png", 61,  40,  true  }, // the pixels in many chunks
		{ "rgba_big.png",       300, 220, true  },
		{ "rgb.png",            61,  40,  false }, // opaque
	};
	for(auto &item : cases)
	{
		CAPTURE(item.file);
		arena_t *arena = TestsImageArena();
		image_t image = {};
		char *error = ImageReadPNG(arena, TestsFormat(TESTS_PNG "%s", item.file).to_cstr(), &image);
		REQUIRE(TestsText(error ? error : (char*)"") == "");
		REQUIRE_EQ(image.width, item.width);
		REQUIRE_EQ(image.height, item.height);

		image_t expected = image;
		expected.pixels = (u8*)push_size(arena, (u64)image.width * image.height * 4);
		TestsFillPattern(&expected);
		if(!item.b_alpha)
		{
			for(u32 idx = 0;
				idx < image.width * image.height;
				++idx)
			{
				expected.pixels[idx * 4 + 3] = 255;
			}
		}
		CHECK(bytes_compare(image.pixels, expected.pixels, image.width * image.height * 4));
	}
}

TEST_CASE("what is not supported is an error with its reason")
{
	struct { const char *file; const char *error; } cases[] =
	{
		{ "bad_16_bits.png",         "only RGB and RGBA of 8 bits per channel are supported" },
		{ "bad_grey.png",            "only RGB and RGBA of 8 bits per channel are supported" },
		{ "bad_palette.png",         "only RGB and RGBA of 8 bits per channel are supported" },
		{ "bad_interlaced.png",      "interlaced PNGs are not supported" },
		{ "bad_rgb_transparent.png", "RGB with a transparent colour is not supported, save it as RGBA" },
		{ "bad_short_data.png",      "fewer pixels than the image has" },
		{ "bad_long_data.png",       "more pixels than the image has" },
		{ "no_such_file.png",        "the file could not be read" },
	};
	for(auto &item : cases)
	{
		CAPTURE(item.file);
		image_t image = {};
		char *error = ImageReadPNG(TestsImageArena(), TestsFormat(TESTS_PNG "%s", item.file).to_cstr(), &image);
		REQUIRE_NE(error, nullptr);
		CHECK(TestsText(error) == item.error);
		CHECK_EQ(image.pixels, nullptr);
	}
}

TEST_CASE("a file cut at any byte is an error and leaves the arena as it was")
{
	arena_t *arena = TestsImageArena();
	buffer_t file = TestsReadPNGFile(arena, (char*)TESTS_PNG "rgba_dynamic.png");
	u64 used = arena->used;
	u32 accepted = 0;
	for(u64 size = 0;
		size < file.size;
		++size)
	{
		image_t image = {};
		accepted += ImageDecodePNG(arena, file.data, size, &image) ? 0 : 1;
	}
	CHECK_EQ(accepted, 0u);
	CHECK_EQ(arena->used, used);
}

TEST_CASE("a file with any byte changed is an error")
{
	arena_t *arena = TestsImageArena();
	buffer_t file = TestsReadPNGFile(arena, (char*)TESTS_PNG "rgba_dynamic.png");
	u32 accepted = 0;
	for(u64 at = 0;
		at < file.size;
		++at)
	{
		file.data[at] ^= 0x55;
		image_t image = {};
		accepted += ImageDecodePNG(arena, file.data, file.size, &image) ? 0 : 1;
		file.data[at] ^= 0x55;
	}
	CHECK_EQ(accepted, 0u);
}

TEST_CASE("broken compressed data never writes past the pixels")
{
	// Straight to inflate: in a whole file the CRC would stop it before.
	const char *files[] = { "rgba_dynamic.png", "rgba_fixed.png", "rgba_stored.png" };
	for(auto *name : files)
	{
		CAPTURE(name);
		arena_t *arena = TestsImageArena();
		buffer_t file = TestsReadPNGFile(arena, TestsFormat(TESTS_PNG "%s", name).to_cstr());
		u64 at = 8;
		image_png_chunk_t chunk = {};
		do
		{
			REQUIRE(ImageReadPNGChunk(file.data, file.size, &at, &chunk));
		} while(!ImagePNGChunkIs(&chunk, "IDAT"));

		u64 size = 40 * (1 + 61 * 4);
		u8 *rows = (u8*)push_size(arena, size + 16);
		bytes_set(rows + size, 0xAB, 16);
		REQUIRE_EQ(ImageInflate(chunk.data, chunk.size, rows, size), nullptr);

		// A copy that ends exactly at its arena's end would not show a read past it: the checksum does, for what is used.
		u32 random = 1234;
		u32 accepted = 0;
		for(u32 idx = 0;
			idx < 5000;
			++idx)
		{
			random ^= random << 13;
			random ^= random >> 17;
			random ^= random << 5;
			u32 where = random % chunk.size;
			u8 change = (u8)(1 + (random >> 16) % 255);
			chunk.data[where] ^= change;
			u32 cut = (idx & 1) ? chunk.size : (random >> 8) % chunk.size;
			accepted += ImageInflate(chunk.data, cut, rows, size) ? 0 : 1;
			chunk.data[where] ^= change;
		}
		CHECK(accepted < 50); // a change in the unused bits of the end or in the header is not an error
		for(u32 idx = 0;
			idx < 16;
			++idx)
		{
			CHECK_EQ(rows[size + idx], 0xAB);
		}
	}
}

TEST_CASE("without memory it is an error, not an assert")
{
	arena_t *arena = TestsImageArena();
	buffer_t file = TestsReadPNGFile(arena, (char*)TESTS_PNG "rgba_dynamic.png");
	arena_t tiny = push_arena(arena, 12000); // the pixels fit, the rest does not
	image_t image = {};
	char *error = ImageDecodePNG(&tiny, file.data, file.size, &image);
	REQUIRE_NE(error, nullptr);
	CHECK(TestsText(error) == "not enough memory in the arena");
	CHECK_EQ(tiny.used, 0u);
	CHECK_EQ(image.pixels, nullptr);
}

TEST_CASE("the memory that reading a PNG asks for is said before: with it, it is read; it is never short")
{
	arena_t *arena = TestsImageArena();
	platform_directory_list_t list = {};
	REQUIRE(PlatformListDirectory(arena, (char*)TESTS_PNG, &list));
	u64 used = arena->used;
	u32 count = 0;
	for(u32 idx = 0;
		idx < list.count;
		++idx)
	{
		char *name = list.entries[idx].name;
		CAPTURE(TestsText(name));
		string_t path = TestsFormat(TESTS_PNG "%s", name);
		image_t image = {};
		u32 width = 0;
		u32 height = 0;
		u64 needed = 0;
		if(!ImageReadPNG(arena, path.to_cstr(), &image))
		{
			arena->used = used;
			REQUIRE(ImagePNGMemory(arena, path.to_cstr(), &width, &height, &needed) == nullptr);
			CHECK_EQ(width, image.width);
			CHECK_EQ(height, image.height);
			arena_t just = push_arena(arena, needed + 64); // 64: what the arena aligns
			CHECK(ImageReadPNG(&just, path.to_cstr(), &image) == nullptr);
			++count;
		}
		arena->used = used;
	}
	CHECK(count > 0);
}

TEST_CASE("every texture of the game can be read")
{
	arena_t *arena = TestsImageArena();
	platform_directory_list_t list = {};
	REQUIRE(PlatformListDirectory(arena, (char*)"../data/textures", &list));
	u64 used = arena->used;
	u32 count = 0;
	for(u32 idx = 0;
		idx < list.count;
		++idx)
	{
		char *name = list.entries[idx].name;
		u32 length = cstr_size(name);
		if((length < 4) || !cstr_compare(name + length - 4, ".png"))
		{
			continue;
		}
		CAPTURE(TestsText(name));
		string_t path = TestsFormat("../data/textures/%s", name);
		image_t image = {};
		char *error = ImageReadPNG(arena, path.to_cstr(), &image);
		CHECK(TestsText(error ? error : (char*)"") == "");
		arena->used = used;
		++count;
	}
	CHECK(count > 0);
}

TEST_SUITE_END();
