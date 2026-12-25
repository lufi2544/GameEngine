/* Render tests: the real game (bin/engine) renders a level at a fixed size, and the image is compared with a golden image
 * approved by a person. On Windows with WARP (D3D11 in software: the same image on every PC); on macOS with the GPU (there is
 * no software Metal), so its goldens are of the Macs of that kind.
 *
 *   levels:  tests/data/render/levels/<name>.level
 *   goldens: tests/data/render/<platform>/<name>.png   (one set per platform: D3D11 and Metal never give the same pixels)
 *
 * When there is no golden, or the image is not like it, the test fails and leaves what the game rendered next to the golden
 * as <name>.candidate.png: look at it, and if it is right rename it to <name>.png, over the old one (that is the approval).
 * The differences go to bin/render_failures/<name>_diff.png: the golden darkened, different pixels in red. A test that
 * passes deletes its candidate: the ones there are always waiting for somebody. */

TEST_SUITE_BEGIN("render");

// TESTS_RENDER_PLATFORM (the folder of its goldens) and TESTS_RENDER_DEVICE come from each platform's tests file.
#define TESTS_RENDER_DATA          "../../../tests/data/render/"
#define TESTS_RENDER_FAILURES      "render_failures"
#define TESTS_RENDER_SCREENSHOT    "engine_tests_render.tmp"
#define TESTS_RENDER_ARGUMENTS     TESTS_RENDER_DEVICE " --width 1280 --height 720 --frames 5"

/* WARP gives the same bytes on one PC (checked by the functional tests), and Metal on one Mac. The tolerance is only for a
 * different system version rounding a little differently: tiny per channel, and very few pixels. A real bug changes far
 * more. */
#define TESTS_RENDER_CHANNEL_TOLERANCE 2       // out of 255
#define TESTS_RENDER_MAX_DIFFERENT     0.0005f // fraction of the pixels (0.05%, ~460 pixels at 720p)

struct tests_image_t
{
	u32 width;
	u32 height;
	u8 *pixels; // RGBA 8 bit, in TestsImagesArena
};

struct tests_image_compare_t
{
	b32 b_same_size;
	u32 different_pixels;   // pixels with some channel further than TESTS_RENDER_CHANNEL_TOLERANCE
	u32 max_channel_diff;
	f32 different_fraction;
};

static arena_t*
TestsRenderArena()
{
	TestsInitEngineMemory();
	static arena_t arena; // a 720p PNG decoded + its inflate buffers
	return TestsArenaReset(&arena, Megabyte(64));
}

/** The pixels of the images: reset by each test that makes some. */
static arena_t*
TestsImagesArena()
{
	static arena_t arena;
	static bool b_initialized = false;
	if(!b_initialized)
	{
		arena = push_arena(&g_memory.permanent, Megabyte(32)); // 720p: 3.5 MB each
		b_initialized = true;
	}
	return &arena;
}

static tests_image_t
TestsMakeImage(u32 width, u32 height)
{
	tests_image_t image;
	image.width = width;
	image.height = height;
	image.pixels = push_array(TestsImagesArena(), (u64)width * height * 4, u8);
	return image;
}

static tests_image_t
TestsCopyImage(tests_image_t *image)
{
	tests_image_t copy = TestsMakeImage(image->width, image->height);
	bytes_copy(copy.pixels, image->pixels, image->width * image->height * 4);
	return copy;
}

static b32
TestsLoadPNG(char *path, tests_image_t *image)
{
	arena_t *arena = TestsRenderArena();
	buffer_t file = {};
	if(!PlatformReadFile(arena, path, &file))
	{
		return false;
	}

	image_t read = {};
	if(ImageDecodePNG(arena, file.data, file.size, &read))
	{
		return false;
	}
	*image = TestsMakeImage(read.width, read.height);
	bytes_copy(image->pixels, read.pixels, read.width * read.height * 4);
	return true;
}

static b32
TestsSavePNG(char *path, tests_image_t *image)
{
	image_t out;
	out.width = image->width;
	out.height = image->height;
	out.pixels = image->pixels;
	return ImageWritePNG(TestsRenderArena(), &out, path);
}

static tests_image_compare_t
TestsCompareImages(tests_image_t *a, tests_image_t *b)
{
	tests_image_compare_t result = {};
	result.b_same_size = (a->width == b->width) && (a->height == b->height);
	if(!result.b_same_size)
	{
		return result;
	}

	u32 pixel_count = a->width * a->height;
	for(u32 pixel = 0;
		pixel < pixel_count;
		++pixel)
	{
		u32 pixel_max = 0;
		for(u32 channel = 0;
			channel < 4;
			++channel)
		{
			s32 diff = (s32)a->pixels[pixel * 4 + channel] - (s32)b->pixels[pixel * 4 + channel];
			u32 abs_diff = (u32)(diff < 0 ? -diff : diff);
			pixel_max = abs_diff > pixel_max ? abs_diff : pixel_max;
		}

		result.max_channel_diff = pixel_max > result.max_channel_diff ? pixel_max : result.max_channel_diff;
		if(pixel_max > TESTS_RENDER_CHANNEL_TOLERANCE)
		{
			result.different_pixels += 1;
		}
	}
	result.different_fraction = pixel_count ? (f32)result.different_pixels / (f32)pixel_count : 0.0f;
	return result;
}

static b32
TestsImagesMatch(tests_image_compare_t *compare)
{
	return compare->b_same_size && (compare->different_fraction <= TESTS_RENDER_MAX_DIFFERENT);
}

/** The golden darkened to a third, with the pixels that differ in red: where the change is, at a glance. */
static tests_image_t
TestsDiffImage(tests_image_t *golden, tests_image_t *actual)
{
	tests_image_t diff = TestsCopyImage(golden);
	u32 pixel_count = golden->width * golden->height;
	for(u32 pixel = 0;
		pixel < pixel_count;
		++pixel)
	{
		u8 *out = &diff.pixels[pixel * 4];
		b32 b_different = false;
		for(u32 channel = 0;
			channel < 4;
			++channel)
		{
			s32 d = (s32)golden->pixels[pixel * 4 + channel] - (s32)actual->pixels[pixel * 4 + channel];
			b_different = b_different || (d > TESTS_RENDER_CHANNEL_TOLERANCE) || (d < -TESTS_RENDER_CHANNEL_TOLERANCE);
		}

		if(b_different)
		{
			out[0] = 255;
			out[1] = 0;
			out[2] = 0;
		}
		else
		{
			out[0] = (u8)(out[0] / 3);
			out[1] = (u8)(out[1] / 3);
			out[2] = (u8)(out[2] / 3);
		}
		out[3] = 255;
	}
	return diff;
}

/** What is inside this rectangle of an image. */
static tests_image_t
TestsCropImage(tests_image_t *image, u32 x, u32 y, u32 width, u32 height)
{
	REQUIRE(((x + width <= image->width) && (y + height <= image->height)));
	tests_image_t crop = TestsMakeImage(width, height);
	for(u32 row = 0;
		row < height;
		++row)
	{
		bytes_copy(crop.pixels + (u64)row * width * 4, image->pixels + ((u64)(y + row) * image->width + x) * 4, width * 4);
	}
	return crop;
}

/** Checks an image against the golden <name>.png: if it is not like it, it is left as its candidate, with the differences. */
static void
TestsCheckGolden(char *name, tests_image_t *actual)
{
	string_t golden_path = TestsFormat(TESTS_RENDER_DATA TESTS_RENDER_PLATFORM "/%s.png", name);
	string_t candidate_path = TestsFormat(TESTS_RENDER_DATA TESTS_RENDER_PLATFORM "/%s.candidate.png", name);
	string_t diff_path = TestsFormat(TESTS_RENDER_FAILURES "/%s_diff.png", name);
	CAPTURE(name);
	PlatformDeleteFile((char*)candidate_path.to_cstr());
	PlatformDeleteFile((char*)diff_path.to_cstr());

	if(!PlatformFileExists(golden_path.to_cstr()))
	{
		PlatformCreateDirectory(TESTS_RENDER_DATA TESTS_RENDER_PLATFORM); // the first golden of a platform
		REQUIRE(TestsSavePNG(candidate_path.to_cstr(), actual));
		FAIL_CHECK("no golden yet: review " << candidate_path << " and, if it is right, rename it to " << TestsText(name) << ".png");
		return;
	}

	tests_image_t golden;
	REQUIRE_MESSAGE(TestsLoadPNG(golden_path.to_cstr(), &golden), "could not read the golden " << golden_path);

	tests_image_compare_t compare = TestsCompareImages(&golden, actual);
	if(!TestsImagesMatch(&compare))
	{
		CHECK(TestsSavePNG(candidate_path.to_cstr(), actual));
		if(compare.b_same_size)
		{
			PlatformCreateDirectory(TESTS_RENDER_FAILURES);
			tests_image_t diff = TestsDiffImage(&golden, actual);
			TestsSavePNG(diff_path.to_cstr(), &diff);
		}
	}

	CHECK_MESSAGE(compare.b_same_size, "size " << actual->width << "x" << actual->height << ", golden " << golden.width << "x" << golden.height);
	CHECK_MESSAGE(TestsImagesMatch(&compare), compare.different_pixels << " pixels differ (" << compare.different_fraction * 100.0f
		<< "%, max channel difference " << compare.max_channel_diff << "): review " << candidate_path << " (if it is right, rename it to " << TestsText(name) << ".png) and bin/" << diff_path);
}

/** Renders tests/data/render/levels/<level_name>.level with the game, with extra_arguments added to the command line,
 * and checks it against the golden <name>.png. */
static void
TestsRenderLevelWith(char *name, char *level_name, char *extra_arguments)
{
	reset_arena(TestsImagesArena());
	string_t level = TestsFormat(TESTS_RENDER_DATA "levels/%s.level", level_name);
	REQUIRE_MESSAGE(PlatformFileExists(level.to_cstr()), "missing level " << level);
	PlatformDeleteFile((char*)TESTS_RENDER_SCREENSHOT);

	s32 exit_code = TestsRunEngine(TestsFormat("--level %s " TESTS_RENDER_ARGUMENTS " --screenshot " TESTS_RENDER_SCREENSHOT
		" %s", level.to_cstr(), extra_arguments).to_cstr());
	REQUIRE(exit_code == EngineExitCode_Ok);

	tests_image_t actual;
	b32 b_actual_loaded = TestsLoadPNG(TESTS_RENDER_SCREENSHOT, &actual);
	PlatformDeleteFile((char*)TESTS_RENDER_SCREENSHOT);
	REQUIRE_MESSAGE(b_actual_loaded, "the game did not write a readable screenshot");
	TestsCheckGolden(name, &actual);
}

/** Renders tests/data/render/levels/<name>.level and checks it against the golden <name>.png. */
static void
TestsRenderLevel(char *name)
{
	TestsRenderLevelWith(name, name, "");
}

/////////////
/// Levels. Each one checks something different; the level file says what in its first line.

TEST_CASE("render: the test alley")
{
	TestsRenderLevel("alley");
}

TEST_CASE("render: a single crate")
{
	TestsRenderLevel("single_crate");
}

TEST_CASE("render: crates at different positions, heights and rotations")
{
	TestsRenderLevel("scattered_crates");
}

TEST_CASE("render: the camera of the level (target and zoom)")
{
	TestsRenderLevel("camera_moved");
}

TEST_CASE("render: sprites stand on their actors, with their height and texture")
{
	TestsRenderLevel("sprites");
}

TEST_CASE("render: the ID view of the alley (picking ID buffer: a flat colour per entity, sprites cut by alpha)")
{
	TestsRenderLevelWith("alley_ids", "alley", "--view ids");
}

TEST_CASE("render: animated characters, each in its state, cut from their sheet (and one that is not animated)")
{
	// The game puts the first one to walk; with a fixed time step, the same drawing in the same frame every time.
	TestsRenderLevelWith("animation", "animation", "--game " TESTS_LIBRARY("test_game_animate") " --time-step 90");
}

TEST_CASE("render: characters as they are drawn, each next to itself mirrored, on a floor that reflects them")
{
	TestsRenderLevelWith("mirror", "mirror", "--game " TESTS_LIBRARY("test_game_mirror"));
}

TEST_CASE("render: a board painted on the world overlay, behind the crate and the character that stand on it")
{
	// The game paints its tiles every frame (test_game_overlay): with the scene's depth, not on top of everything.
	TestsRenderLevelWith("overlay", "overlay", "--game " TESTS_LIBRARY("test_game_overlay"));
}

TEST_CASE("render: the game's widgets, a child in its parent's element and a bar over a character, under nothing else")
{
	// Made by the game when it starts (test_game_widgets), through the engine_api.
	TestsRenderLevelWith("widgets", "widgets", "--game " TESTS_LIBRARY("test_game_widgets"));
}

TEST_CASE("render: a blueprint that turns a character round and takes a crate away, with functions of the engine and of the game")
{
	TestsRenderLevel("blueprint");
}

TEST_CASE("render: an empty level")
{
	TestsRenderLevel("empty");
}

/////////////
/// The comparison itself, on small made up images.

static tests_image_t
TestsSolidImage(u32 width, u32 height, u8 value)
{
	tests_image_t image = TestsMakeImage(width, height);
	bytes_set(image.pixels, value, width * height * 4);
	return image;
}

TEST_CASE("compare: identical images match")
{
	tests_image_t a = TestsSolidImage(100, 100, 80);
	tests_image_t b = TestsCopyImage(&a);
	tests_image_compare_t compare = TestsCompareImages(&a, &b);
	CHECK(compare.b_same_size);
	CHECK(compare.different_pixels == 0);
	CHECK(TestsImagesMatch(&compare));
}

TEST_CASE("compare: tiny differences in every pixel are within tolerance")
{
	tests_image_t a = TestsSolidImage(100, 100, 80);
	tests_image_t b = TestsSolidImage(100, 100, 80 + TESTS_RENDER_CHANNEL_TOLERANCE);
	tests_image_compare_t compare = TestsCompareImages(&a, &b);
	CHECK(compare.different_pixels == 0);
	CHECK(compare.max_channel_diff == TESTS_RENDER_CHANNEL_TOLERANCE);
	CHECK(TestsImagesMatch(&compare));
}

TEST_CASE("compare: a few different pixels pass, a visible change fails")
{
	tests_image_t golden = TestsSolidImage(100, 100, 80); // 10000 pixels: the limit is 5
	tests_image_t actual = TestsCopyImage(&golden);
	for(u32 pixel = 0;
		pixel < 5;
		++pixel)
	{
		actual.pixels[pixel * 4] = 200;
	}
	tests_image_compare_t compare = TestsCompareImages(&golden, &actual);
	CHECK(compare.different_pixels == 5);
	CHECK(TestsImagesMatch(&compare));

	// A 10x10 square somewhere else: a moved or missing object.
	for(u32 y = 40;
		y < 50;
		++y)
	{
		for(u32 x = 40;
			x < 50;
			++x)
		{
			actual.pixels[(y * 100 + x) * 4 + 1] = 0;
		}
	}
	compare = TestsCompareImages(&golden, &actual);
	CHECK(compare.different_pixels == 105);
	CHECK_FALSE(TestsImagesMatch(&compare));

	tests_image_t diff = TestsDiffImage(&golden, &actual);
	CHECK(diff.pixels[(45 * 100 + 45) * 4 + 0] == 255); // red where it changed
	CHECK(diff.pixels[(45 * 100 + 45) * 4 + 1] == 0);
	CHECK(diff.pixels[(90 * 100 + 90) * 4 + 0] == 80 / 3); // the golden darkened elsewhere
}

TEST_CASE("compare: a different size never matches")
{
	tests_image_t a = TestsSolidImage(100, 100, 80);
	tests_image_t b = TestsSolidImage(100, 99, 80);
	tests_image_compare_t compare = TestsCompareImages(&a, &b);
	CHECK_FALSE(compare.b_same_size);
	CHECK_FALSE(TestsImagesMatch(&compare));
}

TEST_CASE("compare: an image survives our PNG writer and reader exactly")
{
	tests_image_t image = TestsSolidImage(37, 23, 0);
	for(u32 idx = 0;
		idx < image.width * image.height * 4;
		++idx)
	{
		image.pixels[idx] = (u8)(idx * 7 + 3);
	}
	REQUIRE(TestsSavePNG("engine_tests_render_png.tmp", &image));
	tests_image_t read;
	b32 b_loaded = TestsLoadPNG("engine_tests_render_png.tmp", &read);
	PlatformDeleteFile((char*)"engine_tests_render_png.tmp");
	REQUIRE(b_loaded);
	CHECK(read.width == 37);
	CHECK(read.height == 23);
	CHECK(bytes_compare(read.pixels, image.pixels, image.width * image.height * 4));
}

TEST_CASE("golden: city (ambient light, lights on the world and on characters, neons and their glow)")
{
	TestsRenderLevel("city");
}

TEST_CASE("golden: addons (painted water and blood, on the floor and on top of crates)")
{
	TestsRenderLevel("addons");
}

TEST_SUITE_END();
