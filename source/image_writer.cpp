/* date = December 17th 2026 */

/* PNG writer for image_t (RGBA, 8 bits per channel), no libraries.
 *
 * A PNG file is: an 8 byte signature + "chunks" (length, 4 letter type, data, CRC32 checksum).
 * We write 3 chunks: IHDR (size and pixel format), IDAT (the pixels) and IEND (end of file).
 *
 * The pixels inside IDAT go in a zlib stream, which normally is compressed with deflate. Deflate also has
 * "stored" blocks (raw bytes, no compression, at most 65535 bytes each), so we only write those: every PNG
 * viewer reads them, and we avoid writing a compressor. The file is ~the size of the raw pixels, which is fine
 * for debug screenshots (1920x1080 -> ~8 MB).
 */

#define PNG_STORED_BLOCK_MAX 65535

// What 4 bits do to a CRC32 (reflected polynomial 0xEDB88320): two steps per byte instead of eight.
static const u32 k_image_crc32_nibbles[] =
{
	0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
	0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C,
};
static_assert((ArrayCount(k_image_crc32_nibbles)) == 16, "One entry per value of 4 bits");

/** Standard CRC32 (the one PNG and zip use). Pass 0 as crc the first time, the result of the previous call to continue. */
global_f u32
ImageCRC32(u32 crc, u8 *data, u64 size)
{
	crc = ~crc;
	for(u64 idx = 0;
		idx < size;
		++idx)
	{
		crc ^= data[idx];
		crc = (crc >> 4) ^ k_image_crc32_nibbles[crc & 15];
		crc = (crc >> 4) ^ k_image_crc32_nibbles[crc & 15];
	}

	return ~crc;
}

/** Running Adler32 state, so the checksum can be computed while the data is written piece by piece. */
struct image_adler32_t
{
	u32 a;
	u32 b;
};

internal_f void
ImageAdler32Update(image_adler32_t *adler, u8 *data, u64 size)
{
	u32 a = adler->a;
	u32 b = adler->b;
	while(size > 0)
	{
		// The most bytes that can be added before b does not fit in 32 bits: the slow % is only done once for all of them.
		u64 count = (size < 5552) ? size : 5552;
		for(u64 idx = 0;
			idx < count;
			++idx)
		{
			a += data[idx];
			b += a;
		}
		a %= 65521;
		b %= 65521;
		data += count;
		size -= count;
	}
	adler->a = a;
	adler->b = b;
}

/** Adler32 checksum, the one at the end of every zlib stream. */
global_f u32
ImageAdler32(u8 *data, u64 size)
{
	image_adler32_t adler = { 1, 0 };
	ImageAdler32Update(&adler, data, size);
	return (adler.b << 16) | adler.a;
}

internal_f u8*
ImageWriteU32BigEndian(u8 *at, u32 value)
{
	at[0] = (u8)(value >> 24);
	at[1] = (u8)(value >> 16);
	at[2] = (u8)(value >> 8);
	at[3] = (u8)(value);
	return at + 4;
}

/** Bytes of the pixels as PNG wants them: every row starts with a "filter" byte (0 = none) followed by its pixels. */
internal_f u64
ImagePNGRawSize(image_t *image)
{
	return (u64)image->height * (1 + (u64)image->width * 4);
}

internal_f u64
ImagePNGStoredBlocks(u64 raw_size)
{
	u64 blocks = (raw_size + PNG_STORED_BLOCK_MAX - 1) / PNG_STORED_BLOCK_MAX;
	if(blocks == 0)
	{
		blocks = 1; // an empty stream still needs one (empty) final block
	}

	return blocks;
}

/** Copies `size` bytes of the PNG pixel stream, starting at `offset`, without building that stream in memory.
 * The stream is every row prefixed with its filter byte (0 = none): [0][row 0 pixels][0][row 1 pixels]... */
internal_f void
ImagePNGCopyRaw(image_t *image, u64 offset, u8 *dest, u64 size)
{
	u64 row_size = (u64)image->width * 4;
	u64 row_stride = 1 + row_size;
	
	while(size > 0)
	{
		u64 row = offset / row_stride;
		u64 column = offset % row_stride;
		
		if(column == 0)
		{
			*dest++ = 0; // filter: none
			++offset;
			--size;
			continue;
		}
		
		u64 pixel_offset = column - 1;
		u64 count = row_size - pixel_offset;
		if(count > size)
		{
			count = size;
		}
		
		bytes_copy(dest, image->pixels + row * row_size + pixel_offset, (u32)count);
		dest += count;
		offset += count;
		size -= count;
	}
}

/** Writes one chunk: length, type, data and the CRC of type + data. Returns the byte after the chunk. */
internal_f u8*
ImageWritePNGChunk(u8 *at, char *type, u8 *data, u32 data_size)
{
	at = ImageWriteU32BigEndian(at, data_size);
	
	u8 *type_and_data = at;
	bytes_copy(at, (void*)type, 4);
	at += 4;
	
	if(data_size > 0)
	{
		bytes_copy(at, (void*)data, data_size);
		at += data_size;
	}
	
	u32 crc = ImageCRC32(0, type_and_data, 4 + (u64)data_size);
	return ImageWriteU32BigEndian(at, crc);
}

/** Encodes the image as a PNG file in memory, pushed on the arena. Returns 0 if the arena is too small.
 * The pixel stream is written straight into the file buffer, so the only memory used is the file itself
 * (~ the size of the pixels). */
global_f u8*
ImageEncodePNG(arena_t *arena, image_t *image, u64 *out_size)
{
	*out_size = 0;
	
	u64 raw_size = ImagePNGRawSize(image);
	u64 blocks = ImagePNGStoredBlocks(raw_size);
	
	// zlib stream = 2 byte header + per block (1 byte header + 2 length + 2 inverted length + data) + 4 byte Adler32.
	u64 zlib_size = 2 + blocks * 5 + raw_size + 4;
	if(zlib_size > 0xFFFFFFFF)
	{
		LOG(LogEngine, Error, "ImageEncodePNG: image too big for one IDAT chunk");
		return 0;
	}
	
	// signature + IHDR chunk (12 + 13) + IDAT chunk (12 + data) + IEND chunk (12)
	u64 file_size = 8 + 25 + (12 + zlib_size) + 12;
	
	// push_size asserts when the arena is full, so the space is checked first to fail softly.
	if(arena->used + file_size > arena->size)
	{
		LOG(LogEngine, Error, "ImageEncodePNG: not enough memory in the arena");
		return 0;
	}
	
	u8 *file = (u8*)push_size(arena, file_size);
	u8 *at = file;
	
	u8 signature[8] = { 137, 'P', 'N', 'G', '\r', '\n', 26, '\n' };
	bytes_copy(at, (void*)signature, 8);
	at += 8;
	
	u8 header[13];
	ImageWriteU32BigEndian(header + 0, image->width);
	ImageWriteU32BigEndian(header + 4, image->height);
	header[8] = 8;   // bits per channel
	header[9] = 6;   // colour type 6 = RGBA
	header[10] = 0;  // compression: deflate (the only one)
	header[11] = 0;  // filter method: the standard one
	header[12] = 0;  // no interlace
	at = ImageWritePNGChunk(at, "IHDR", header, 13);
	
	// IDAT chunk, written in place: length, type, zlib stream, CRC.
	at = ImageWriteU32BigEndian(at, (u32)zlib_size);
	u8 *idat_type_and_data = at;
	bytes_copy(at, (void*)"IDAT", 4);
	at += 4;
	
	*at++ = 0x78; // deflate, 32 KB window
	*at++ = 0x01; // no preset dictionary, (0x78 * 256 + 0x01) is a multiple of 31 as zlib requires
	
	image_adler32_t adler = { 1, 0 };
	u64 offset = 0;
	for(u64 block = 0;
		block < blocks;
		++block)
	{
		u64 remaining = raw_size - offset;
		u16 length = (u16)(remaining > PNG_STORED_BLOCK_MAX ? PNG_STORED_BLOCK_MAX : remaining);
		b32 b_last = (block == blocks - 1);
		
		*at++ = b_last ? 0x01 : 0x00; // bit 0: last block, bits 1-2: 00 = stored
		*at++ = (u8)(length & 0xFF);  // length, little endian (deflate is little endian, PNG is big endian)
		*at++ = (u8)(length >> 8);
		*at++ = (u8)(~length & 0xFF); // the same length inverted, as a check
		*at++ = (u8)((u16)~length >> 8);
		
		ImagePNGCopyRaw(image, offset, at, length);
		ImageAdler32Update(&adler, at, length);
		at += length;
		offset += length;
	}
	
	at = ImageWriteU32BigEndian(at, (adler.b << 16) | adler.a);
	at = ImageWriteU32BigEndian(at, ImageCRC32(0, idat_type_and_data, 4 + zlib_size));
	
	at = ImageWritePNGChunk(at, "IEND", 0, 0);
	
	*out_size = (u64)(at - file);
	return file;
}

/** Encodes and saves the image as a PNG file. The arena is only used as scratch memory, it is left as it was. */
global_f b32
ImageWritePNG(arena_t *arena, image_t *image, char *path)
{
	SCRATCH_ARENA(arena);

	u64 size = 0;
	u8 *data = ImageEncodePNG(temp_arena, image, &size);
	if(!data)
	{
		return false;
	}

	return PlatformWriteFile(path, data, size);
}
