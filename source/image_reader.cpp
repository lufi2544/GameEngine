/* date = December 18th 2026 */

/* PNG reader, no libraries. The writer is image_writer.cpp, which explains how a PNG file is laid out.
 *
 * Reads 8 bits per channel, RGBA or RGB, not interlaced. Anything else is an error that says so, never a wrong image.
 * Three steps:
 * 1. The chunks: IHDR (size and format), IDAT (the compressed pixels, in one or many pieces), IEND. Each has its CRC.
 * 2. Inflate: IDAT is a zlib stream compressed with deflate, which does two things: what was already written is said
 *    again as "copy N bytes from D bytes back", and the most usual values take fewer bits (Huffman codes).
 * 3. The filters: each row holds differences with the pixel on its left, above, or both (they compress better).
 *
 * The file can be cut or broken anywhere: nothing is read past its end or written past the pixels, it is an error. */

/////////////
/// Bits

/** Deflate reads bits from the lowest of each byte. Past the end it gives zeros, and ImageBitsPastEnd says so. */
struct image_bits_t
{
	u8 *at;
	u8 *end;
	u64 bits;         // the next ones, the first in the lowest
	u32 count;        // how many there are in bits
	u32 made_up;      // of them, zeros that are not in the file
};

/** At least `count` (<= 32) bits ready. */
internal_f void
ImageBitsNeed(image_bits_t *in, u32 count)
{
	while(in->count < count)
	{
		if(in->at < in->end)
		{
			in->bits |= (u64)*in->at++ << in->count;
		}
		else
		{
			in->made_up += 8;
		}
		in->count += 8;
	}
}

internal_f void
ImageBitsSkip(image_bits_t *in, u32 count)
{
	in->bits >>= count;
	in->count -= count;
}

internal_f u32
ImageBitsRead(image_bits_t *in, u32 count)
{
	ImageBitsNeed(in, count);
	u32 result = (u32)(in->bits & (((u64)1 << count) - 1));
	ImageBitsSkip(in, count);
	return result;
}

/** Some bit already used was not in the file (the made up ones are always the last). */
internal_f b32
ImageBitsPastEnd(image_bits_t *in)
{
	return in->count < in->made_up;
}

/////////////
/// Huffman codes

#define IMAGE_HUFFMAN_MAX_BITS    15
#define IMAGE_HUFFMAN_FAST_BITS   10  // codes up to here are found with one look at a table; the rare longer ones, bit by bit
#define IMAGE_HUFFMAN_MAX_SYMBOLS 288

/** The codes of a set of symbols. A file only gives how many bits each symbol takes: the codes follow from that (same
 * length in order of symbol, and shorter ones first). */
struct image_huffman_t
{
	u16 fast[1 << IMAGE_HUFFMAN_FAST_BITS];      // by the next bits: (symbol << 4) | length, 0 = longer code or no code
	u16 counts[IMAGE_HUFFMAN_MAX_BITS + 1];      // codes of each length
	u16 symbols[IMAGE_HUFFMAN_MAX_SYMBOLS];      // in order of code
};

/** False if the lengths are impossible (more codes than fit in those bits). */
internal_f b32
ImageHuffmanBuild(image_huffman_t *huffman, u8 *lengths, u32 symbol_count)
{
	bytes_set(huffman, 0, sizeof(*huffman));
	for(u32 symbol = 0;
		symbol < symbol_count;
		++symbol)
	{
		++huffman->counts[lengths[symbol]];
	}
	huffman->counts[0] = 0; // length 0 = the symbol is not used

	u32 next_code[IMAGE_HUFFMAN_MAX_BITS + 1] = {};
	u32 next_index[IMAGE_HUFFMAN_MAX_BITS + 1] = {};
	u32 code = 0;
	u32 index = 0;
	for(u32 length = 1;
		length <= IMAGE_HUFFMAN_MAX_BITS;
		++length)
	{
		code <<= 1;
		next_code[length] = code;
		next_index[length] = index;
		code += huffman->counts[length];
		index += huffman->counts[length];
		if(code > (1u << length))
		{
			return false;
		}
	}

	for(u32 symbol = 0;
		symbol < symbol_count;
		++symbol)
	{
		u32 length = lengths[symbol];
		if(length == 0)
		{
			continue;
		}
		huffman->symbols[next_index[length]++] = (u16)symbol;
		u32 symbol_code = next_code[length]++;
		if(length > IMAGE_HUFFMAN_FAST_BITS)
		{
			continue;
		}

		// Codes come with their highest bit first, and the reader has the first bit in the lowest: turned around. Then
		// every entry that starts with it, whatever the bits after it.
		u32 reversed = 0;
		for(u32 bit = 0;
			bit < length;
			++bit)
		{
			reversed |= ((symbol_code >> bit) & 1) << (length - 1 - bit);
		}
		for(u32 entry = reversed;
			entry < (1u << IMAGE_HUFFMAN_FAST_BITS);
			entry += 1u << length)
		{
			huffman->fast[entry] = (u16)((symbol << 4) | length);
		}
	}
	return true;
}

#define IMAGE_HUFFMAN_NO_SYMBOL 0xFFFFFFFF

internal_f u32
ImageHuffmanRead(image_huffman_t *huffman, image_bits_t *in)
{
	ImageBitsNeed(in, IMAGE_HUFFMAN_MAX_BITS);
	u32 entry = huffman->fast[in->bits & ((1 << IMAGE_HUFFMAN_FAST_BITS) - 1)];
	if(entry != 0)
	{
		ImageBitsSkip(in, entry & 15);
		return entry >> 4;
	}

	// Bit by bit: for each length, is the code so far one of its codes (they go from first to first + count)?
	u32 code = 0;
	u32 first = 0;
	u32 index = 0;
	for(u32 length = 1;
		length <= IMAGE_HUFFMAN_MAX_BITS;
		++length)
	{
		code |= (u32)(in->bits >> (length - 1)) & 1;
		u32 count = huffman->counts[length];
		if(code < first + count)
		{
			ImageBitsSkip(in, length);
			return huffman->symbols[index + (code - first)];
		}
		index += count;
		first = (first + count) << 1;
		code <<= 1;
	}
	return IMAGE_HUFFMAN_NO_SYMBOL;
}

/////////////
/// Inflate

struct image_inflate_range_t
{
	u16 base;
	u16 extra_bits; // read after the symbol and added to base
};

// Symbols 257.. of a block: how many bytes to copy.
static const image_inflate_range_t k_image_inflate_lengths[] =
{
	{ 3, 0 }, { 4, 0 }, { 5, 0 }, { 6, 0 }, { 7, 0 }, { 8, 0 }, { 9, 0 }, { 10, 0 }, { 11, 1 }, { 13, 1 }, { 15, 1 },
	{ 17, 1 }, { 19, 2 }, { 23, 2 }, { 27, 2 }, { 31, 2 }, { 35, 3 }, { 43, 3 }, { 51, 3 }, { 59, 3 }, { 67, 4 },
	{ 83, 4 }, { 99, 4 }, { 115, 4 }, { 131, 5 }, { 163, 5 }, { 195, 5 }, { 227, 5 }, { 258, 0 },
};
static_assert((ArrayCount(k_image_inflate_lengths)) == 29, "Deflate has 29 length symbols");

// And from how far back.
static const image_inflate_range_t k_image_inflate_distances[] =
{
	{ 1, 0 }, { 2, 0 }, { 3, 0 }, { 4, 0 }, { 5, 1 }, { 7, 1 }, { 9, 2 }, { 13, 2 }, { 17, 3 }, { 25, 3 }, { 33, 4 },
	{ 49, 4 }, { 65, 5 }, { 97, 5 }, { 129, 6 }, { 193, 6 }, { 257, 7 }, { 385, 7 }, { 513, 8 }, { 769, 8 },
	{ 1025, 9 }, { 1537, 9 }, { 2049, 10 }, { 3073, 10 }, { 4097, 11 }, { 6145, 11 }, { 8193, 12 }, { 12289, 12 },
	{ 16385, 13 }, { 24577, 13 },
};
static_assert((ArrayCount(k_image_inflate_distances)) == 30, "Deflate has 30 distance symbols");

// The order in which a block gives the lengths of the codes that its lengths are written with.
static const u8 k_image_inflate_length_order[] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
static_assert((ArrayCount(k_image_inflate_length_order)) == 19, "Deflate has 19 code length symbols");

/** Where the bytes go: exactly `size`, known from the image. */
struct image_inflate_out_t
{
	u8 *data;
	u64 size;
	u64 at;
};

/** A block without compression: its length, the same inverted, and the bytes, from a whole byte on. */
internal_f char*
ImageInflateStored(image_bits_t *in, image_inflate_out_t *out)
{
	ImageBitsSkip(in, in->count & 7);
	u32 length = ImageBitsRead(in, 16);
	u32 inverted = ImageBitsRead(in, 16);
	if(ImageBitsPastEnd(in) || (length != (inverted ^ 0xFFFF)))
	{
		return "broken stored block";
	}

	// The bytes that are already in the bit reader go back to the file.
	in->at -= (in->count - in->made_up) / 8;
	in->bits = 0;
	in->count = 0;
	in->made_up = 0;
	if((u64)(in->end - in->at) < length)
	{
		return "the data is cut";
	}
	if(out->size - out->at < length)
	{
		return "more pixels than the image has";
	}
	bytes_copy(out->data + out->at, in->at, length);
	in->at += length;
	out->at += length;
	return 0;
}

/** A compressed block, until its end symbol. */
internal_f char*
ImageInflateCodes(image_bits_t *in, image_inflate_out_t *out, image_huffman_t *literals, image_huffman_t *distances)
{
	for(;;)
	{
		u32 symbol = ImageHuffmanRead(literals, in);
		if(ImageBitsPastEnd(in))
		{
			return "the data is cut";
		}
		if(symbol < 256)
		{
			if(out->at == out->size)
			{
				return "more pixels than the image has";
			}
			out->data[out->at++] = (u8)symbol;
			continue;
		}
		if(symbol == 256)
		{
			return 0;
		}

		u32 length_idx = symbol - 257;
		if(length_idx >= (ArrayCount(k_image_inflate_lengths)))
		{
			return "unknown code";
		}
		u32 length = k_image_inflate_lengths[length_idx].base + ImageBitsRead(in, k_image_inflate_lengths[length_idx].extra_bits);

		u32 distance_idx = ImageHuffmanRead(distances, in);
		if(distance_idx >= (ArrayCount(k_image_inflate_distances)))
		{
			return "unknown code";
		}
		u32 distance = k_image_inflate_distances[distance_idx].base +
			ImageBitsRead(in, k_image_inflate_distances[distance_idx].extra_bits);

		if(ImageBitsPastEnd(in))
		{
			return "the data is cut";
		}
		if(distance > out->at)
		{
			return "copy from before the start";
		}
		if(out->size - out->at < length)
		{
			return "more pixels than the image has";
		}
		// Byte by byte: with a distance shorter than the length it copies what it is writing (a repeated pattern).
		u8 *to = out->data + out->at;
		u8 *from = to - distance;
		for(u32 idx = 0;
			idx < length;
			++idx)
		{
			to[idx] = from[idx];
		}
		out->at += length;
	}
}

/** The codes deflate already knows, for small blocks. */
internal_f void
ImageInflateFixedCodes(image_huffman_t *literals, image_huffman_t *distances)
{
	u8 lengths[IMAGE_HUFFMAN_MAX_SYMBOLS];
	bytes_set(lengths, 8, 144);
	bytes_set(lengths + 144, 9, 112);
	bytes_set(lengths + 256, 7, 24);
	bytes_set(lengths + 280, 8, 8);
	ImageHuffmanBuild(literals, lengths, 288);
	bytes_set(lengths, 5, 30);
	ImageHuffmanBuild(distances, lengths, 30);
}

/** The codes of a block that brings its own: their lengths, which are themselves written with Huffman codes. */
internal_f char*
ImageInflateReadCodes(image_bits_t *in, image_huffman_t *literals, image_huffman_t *distances)
{
	u32 literal_count = ImageBitsRead(in, 5) + 257;
	u32 distance_count = ImageBitsRead(in, 5) + 1;
	u32 order_count = ImageBitsRead(in, 4) + 4;
	if((literal_count > 286) || (distance_count > 30))
	{
		return "broken codes";
	}

	u8 lengths[286 + 30] = {};
	for(u32 idx = 0;
		idx < order_count;
		++idx)
	{
		lengths[k_image_inflate_length_order[idx]] = (u8)ImageBitsRead(in, 3);
	}
	if(!ImageHuffmanBuild(literals, lengths, 19)) // only to read the lengths, then it is built again
	{
		return "broken codes";
	}

	u32 total = literal_count + distance_count;
	u32 count = 0;
	while(count < total)
	{
		u32 symbol = ImageHuffmanRead(literals, in);
		if(ImageBitsPastEnd(in))
		{
			return "the data is cut";
		}
		u8 value = 0;
		u32 repeat = 1;
		if(symbol < 16)
		{
			value = (u8)symbol;
		}
		else if((symbol == 16) && (count > 0)) // the last one again
		{
			value = lengths[count - 1];
			repeat = 3 + ImageBitsRead(in, 2);
		}
		else if(symbol == 17) // zeros
		{
			repeat = 3 + ImageBitsRead(in, 3);
		}
		else if(symbol == 18)
		{
			repeat = 11 + ImageBitsRead(in, 7);
		}
		else
		{
			return "broken codes";
		}
		if(count + repeat > total)
		{
			return "broken codes";
		}
		bytes_set(lengths + count, value, repeat);
		count += repeat;
	}

	if((lengths[256] == 0) || !ImageHuffmanBuild(literals, lengths, literal_count) ||
	   !ImageHuffmanBuild(distances, lengths + literal_count, distance_count))
	{
		return "broken codes";
	}
	return 0;
}

/** Decompresses a zlib stream that has to give exactly dest_size bytes. Returns 0, or what is wrong with it. */
global_f char*
ImageInflate(u8 *data, u64 size, u8 *dest, u64 dest_size)
{
	// Two bytes of header and an Adler32 of the result at the end.
	if(size < 6)
	{
		return "the data is cut";
	}
	if(((data[0] & 0x0F) != 8) || ((data[0] >> 4) > 7) || ((((u32)data[0] << 8) | data[1]) % 31 != 0) || (data[1] & 0x20))
	{
		return "not a zlib stream";
	}

	image_bits_t in = {};
	in.at = data + 2;
	in.end = data + size;
	image_inflate_out_t out = { dest, dest_size, 0 };
	image_huffman_t literals;
	image_huffman_t distances;

	b32 b_last = false;
	while(!b_last)
	{
		b_last = ImageBitsRead(&in, 1) != 0;
		u32 type = ImageBitsRead(&in, 2);
		char *error = 0;
		if(ImageBitsPastEnd(&in))
		{
			error = "the data is cut";
		}
		else if(type == 0)
		{
			error = ImageInflateStored(&in, &out);
		}
		else if(type == 3)
		{
			error = "unknown block type";
		}
		else
		{
			if(type == 1)
			{
				ImageInflateFixedCodes(&literals, &distances);
			}
			else
			{
				error = ImageInflateReadCodes(&in, &literals, &distances);
			}
			if(!error)
			{
				error = ImageInflateCodes(&in, &out, &literals, &distances);
			}
		}
		if(error)
		{
			return error;
		}
	}

	if(out.at != out.size)
	{
		return "fewer pixels than the image has";
	}
	ImageBitsSkip(&in, in.count & 7);
	u32 adler = 0;
	for(u32 idx = 0;
		idx < 4;
		++idx)
	{
		adler = (adler << 8) | ImageBitsRead(&in, 8);
	}
	if(ImageBitsPastEnd(&in) || (adler != ImageAdler32(dest, dest_size)))
	{
		return "the pixels do not match their checksum";
	}
	return 0;
}

/////////////
/// Filters

/** Undoes the filter of a row, in place. above: the row before, already undone (zeros for the first one). */
internal_f b32
ImageUnfilterRow(u8 filter, u8 *row, u8 *above, u32 row_size, u32 pixel_size)
{
	if(filter > 4)
	{
		return false;
	}
	if(filter == 0)
	{
		return true;
	}
	for(u32 idx = 0;
		idx < row_size;
		++idx)
	{
		s32 left = (idx >= pixel_size) ? row[idx - pixel_size] : 0;
		s32 up = above[idx];
		s32 up_left = (idx >= pixel_size) ? above[idx - pixel_size] : 0;
		s32 guess = 0;
		if(filter == 1)
		{
			guess = left;
		}
		else if(filter == 2)
		{
			guess = up;
		}
		else if(filter == 3)
		{
			guess = (left + up) / 2;
		}
		else
		{
			// Paeth: of the three, the closest to left + up - up_left.
			s32 to_left = up - up_left;
			s32 to_up = left - up_left;
			s32 to_up_left = to_left + to_up;
			to_left = (to_left < 0) ? -to_left : to_left;
			to_up = (to_up < 0) ? -to_up : to_up;
			to_up_left = (to_up_left < 0) ? -to_up_left : to_up_left;
			if((to_left <= to_up) && (to_left <= to_up_left))
			{
				guess = left;
			}
			else
			{
				guess = (to_up <= to_up_left) ? up : up_left;
			}
		}
		row[idx] = (u8)(row[idx] + guess);
	}
	return true;
}

/////////////
/// The file

#define IMAGE_PNG_MAX_SIDE 16384 // what a D3D11 texture can measure

struct image_png_chunk_t
{
	u8 *type; // 4 letters
	u8 *data;
	u32 size;
};

internal_f u32
ImageReadU32BigEndian(u8 *at)
{
	return ((u32)at[0] << 24) | ((u32)at[1] << 16) | ((u32)at[2] << 8) | (u32)at[3];
}

internal_f b32
ImagePNGChunkIs(image_png_chunk_t *chunk, char *type)
{
	return bytes_compare(chunk->type, type, 4);
}

/** The chunk at *at, which goes to the next one. False if it is cut or does not match its CRC. */
internal_f b32
ImageReadPNGChunk(u8 *file, u64 file_size, u64 *at, image_png_chunk_t *chunk)
{
	if(file_size - *at < 12)
	{
		return false;
	}
	chunk->size = ImageReadU32BigEndian(file + *at);
	if(file_size - *at - 12 < chunk->size)
	{
		return false;
	}
	chunk->type = file + *at + 4;
	chunk->data = file + *at + 8;
	*at += 12 + (u64)chunk->size;
	return ImageCRC32(0, chunk->type, 4 + (u64)chunk->size) == ImageReadU32BigEndian(chunk->data + chunk->size);
}

/** The header: the size and what its pixels are. Returns 0, or what is wrong. at: after it. */
internal_f char*
ImageReadPNGHeader(u8 *file, u64 file_size, u64 *at, u32 *width, u32 *height, u8 *color_type)
{
	u8 signature[8] = { 137, 'P', 'N', 'G', '\r', '\n', 26, '\n' };
	if((file_size < 8) || !bytes_compare(file, signature, 8))
	{
		return "not a PNG";
	}

	*at = 8;
	image_png_chunk_t chunk = {};
	if(!ImageReadPNGChunk(file, file_size, at, &chunk) || !ImagePNGChunkIs(&chunk, "IHDR") || (chunk.size != 13))
	{
		return "broken header";
	}
	*width = ImageReadU32BigEndian(chunk.data);
	*height = ImageReadU32BigEndian(chunk.data + 4);
	u8 depth = chunk.data[8];
	*color_type = chunk.data[9]; // 2 = RGB, 6 = RGBA
	if((*width == 0) || (*height == 0) || (*width > IMAGE_PNG_MAX_SIDE) || (*height > IMAGE_PNG_MAX_SIDE))
	{
		return "too big or empty (at most 16384 x 16384)";
	}
	if((depth != 8) || ((*color_type != 2) && (*color_type != 6)))
	{
		return "only RGB and RGBA of 8 bits per channel are supported";
	}
	if((chunk.data[10] != 0) || (chunk.data[11] != 0) || (chunk.data[12] != 0))
	{
		return "interlaced PNGs are not supported";
	}
	return 0;
}

/** What decoding a PNG asks its arena for: its pixels, its rows as they are in the file, one more row, and its pieces joined. */
internal_f u64
ImagePNGDecodeMemory(u32 width, u32 height, u32 pixel_size, u64 joined_size)
{
	u64 row_size = (u64)width * pixel_size;
	return (u64)width * height * 4 + (u64)height * (1 + row_size) + joined_size + row_size;
}

/** ImageDecodePNG without giving the memory back when it fails. */
internal_f char*
ImageDecodePNGKeepMemory(arena_t *arena, u8 *file, u64 file_size, image_t *out)
{
	u64 at = 0;
	u32 width = 0;
	u32 height = 0;
	u8 color_type = 0;
	char *header_error = ImageReadPNGHeader(file, file_size, &at, &width, &height, &color_type);
	if(header_error)
	{
		return header_error;
	}
	image_png_chunk_t chunk = {};

	// All the chunks once: where the pixels are, how many pieces, and that the file is whole.
	u64 chunks_start = at;
	u8 *compressed = 0;
	u64 compressed_size = 0;
	u32 pieces = 0;
	do
	{
		if(!ImageReadPNGChunk(file, file_size, &at, &chunk))
		{
			return "the file is cut or broken";
		}
		if(ImagePNGChunkIs(&chunk, "IDAT"))
		{
			compressed = (pieces == 0) ? chunk.data : compressed;
			compressed_size += chunk.size;
			++pieces;
		}
		else if(ImagePNGChunkIs(&chunk, "tRNS"))
		{
			return "RGB with a transparent colour is not supported, save it as RGBA";
		}
		// Others say things we do not need (gamma, comments...).
	} while(!ImagePNGChunkIs(&chunk, "IEND"));

	// push_size asserts when the arena is full, so the space is checked first to fail softly.
	u32 pixel_size = (color_type == 6) ? 4 : 3;
	u32 row_size = width * pixel_size;
	u64 pixels_size = (u64)width * height * 4;
	u64 rows_size = (u64)height * (1 + (u64)row_size); // each one with its filter before
	u64 joined_size = (pieces > 1) ? compressed_size : 0;
	if(ImagePNGDecodeMemory(width, height, pixel_size, joined_size) > arena->size - arena->used)
	{
		return "not enough memory in the arena";
	}
	out->width = width;
	out->height = height;
	out->pixels = (u8*)push_size(arena, pixels_size);

	SCRATCH_ARENA(arena);
	if(pieces > 1)
	{
		compressed = (u8*)push_size(temp_arena, joined_size);
		u64 joined = 0;
		at = chunks_start;
		while(joined < joined_size)
		{
			ImageReadPNGChunk(file, file_size, &at, &chunk);
			if(ImagePNGChunkIs(&chunk, "IDAT"))
			{
				bytes_copy(compressed + joined, chunk.data, chunk.size);
				joined += chunk.size;
			}
		}
	}

	u8 *rows = (u8*)push_size(temp_arena, rows_size);
	char *error = ImageInflate(compressed, compressed_size, rows, rows_size);
	if(error)
	{
		return error;
	}

	u8 *above = (u8*)push_size_zeroed(temp_arena, row_size);
	u8 *pixel = out->pixels;
	for(u32 y = 0;
		y < height;
		++y)
	{
		u8 *row = rows + y * (1 + (u64)row_size) + 1;
		if(!ImageUnfilterRow(row[-1], row, above, row_size, pixel_size))
		{
			return "unknown filter";
		}
		above = row;
		if(pixel_size == 4)
		{
			bytes_copy(pixel, row, row_size);
			pixel += row_size;
			continue;
		}
		for(u32 x = 0;
			x < width;
			++x)
		{
			pixel[0] = row[x * 3 + 0];
			pixel[1] = row[x * 3 + 1];
			pixel[2] = row[x * 3 + 2];
			pixel[3] = 255;
			pixel += 4;
		}
	}
	return 0;
}

/** The PNG file in memory to RGBA pixels, pushed on the arena (which also needs room for about as much again, given back
 * at the end). Returns 0, or what is wrong: then out is empty and the arena as it was. */
global_f char*
ImageDecodePNG(arena_t *arena, u8 *file, u64 file_size, image_t *out)
{
	u64 used_before = arena->used;
	*out = {};
	char *error = ImageDecodePNGKeepMemory(arena, file, file_size, out);
	if(error)
	{
		arena->used = used_before;
		*out = {};
	}
	return error;
}

/** ImageDecodePNG of a file on disk, which stays in the arena too: give it a scratch one. */
global_f char*
ImageReadPNG(arena_t *arena, char *path, image_t *out)
{
	*out = {};
	buffer_t file = {};
	if(!ContentRead(arena, path, &file))
	{
		return "the file could not be read";
	}
	TRACE_BANDWIDTH(ImageDecodePNG, file.size);
	return ImageDecodePNG(arena, file.data, file.size, out);
}

/** How much a PNG measures, without its pixels. Returns 0, or what is wrong. */
global_f char*
ImagePNGSize(arena_t *scratch_arena, char *path, u32 *width, u32 *height)
{
	SCRATCH_ARENA(scratch_arena);
	buffer_t file = {};
	if(!ContentRead(temp_arena, path, &file))
	{
		return "the file could not be read";
	}
	u64 at = 0;
	u8 color_type = 0;
	return ImageReadPNGHeader(file.data, file.size, &at, width, height, &color_type);
}

/** How much a PNG measures and the memory that reading it asks for (ImageReadPNG: the file and what decoding it takes, at most). Returns 0,
 * or what is wrong. */
global_f char*
ImagePNGMemory(arena_t *scratch_arena, char *path, u32 *width, u32 *height, u64 *needed)
{
	SCRATCH_ARENA(scratch_arena);
	buffer_t file = {};
	if(!ContentRead(temp_arena, path, &file))
	{
		return "the file could not be read";
	}
	u64 at = 0;
	u8 color_type = 0;
	char *error = ImageReadPNGHeader(file.data, file.size, &at, width, height, &color_type);
	*needed = error ? 0 : (file.size + ImagePNGDecodeMemory(*width, *height, (color_type == 6) ? 4 : 3, file.size));
	return error;
}
