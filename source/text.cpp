/* date = December 17th 2026 */

/* How f32 -> text keeps values exact (see text.h).
 *
 * A f32 has about 7.2 decimal digits of precision, and 9 significant digits are always enough to tell any two floats
 * apart. So the writer tries 1, 2, ... 9 digits and keeps the first text that the parser reads back as the very same
 * float: short texts for "nice" values (0.1, 4, -0.25) and exact round trips for every value.
 *
 * The math is done in f64, which is much more precise than f32: the small rounding errors of f64 (around 1e-16) are
 * far below the distance between two neighbour floats (around 1e-7), so they never change which float a text means.
 * The tests check this over millions of floats. */

internal_f u32
TextF32Bits(f32 value)
{
	u32 bits;
	bytes_copy(&bits, &value, sizeof(bits));
	return bits;
}

internal_f f32
TextF32FromBits(u32 bits)
{
	f32 value;
	bytes_copy(&value, &bits, sizeof(value));
	return value;
}

internal_f u64
TextF64Bits(f64 value)
{
	u64 bits;
	bytes_copy(&bits, &value, sizeof(bits));
	return bits;
}

internal_f b32
TextIsDigit(char c)
{
	return (c >= '0') && (c <= '9');
}

/** 10^exponent (exponent >= 0). Exact up to 10^22, the largest power of ten a f64 holds exactly. */
internal_f f64
TextPow10(s32 exponent)
{
	static const f64 k_pow10[] =
	{
		1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11,
		1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22,
	};

	// Past 10^340 a f64 is infinite anyway: no need to keep multiplying.
	if(exponent > 340)
	{
		exponent = 340;
	}

	f64 result = 1.0;
	while(exponent > 22)
	{
		result *= 1e22;
		exponent -= 22;
	}

	return result * k_pow10[exponent];
}

/** value * 10^exponent. Dividing for negative exponents keeps it exact when 10^-exponent is exact. */
internal_f f64
TextScaleByPow10(f64 value, s32 exponent)
{
	if(exponent >= 0)
	{
		return value * TextPow10(exponent);
	}
	return value / TextPow10(-exponent);
}

internal_f u64
TextPow10U64(u32 exponent)
{
	u64 result = 1;
	for(u32 idx = 0;
		idx < exponent;
		++idx)
	{
		result *= 10;
	}
	return result;
}

internal_f u32
TextWriteU64Digits(char *dest, u32 capacity, u64 value)
{
	char digits[20];
	u32 count = 0;
	do
	{
		digits[count] = (char)('0' + (value % 10));
		value /= 10;
		++count;
	}
	while(value != 0);

	if(count > capacity)
	{
		return 0;
	}

	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		dest[idx] = digits[count - 1 - idx];
	}
	return count;
}

internal_f u32
TextCopyLiteral(char *dest, char *literal)
{
	u32 length = 0;
	while(literal[length])
	{
		dest[length] = literal[length];
		++length;
	}
	return length;
}

internal_f b32
TextEqualsLiteral(char *text, u32 length, char *literal)
{
	u32 idx = 0;
	while((idx < length) && literal[idx] && (text[idx] == literal[idx]))
	{
		++idx;
	}
	return (idx == length) && (literal[idx] == 0);
}

global_f u32
TextWriteU32(char *dest, u32 capacity, u32 value)
{
	return TextWriteU64Digits(dest, capacity, value);
}

global_f u32
TextWriteS32(char *dest, u32 capacity, s32 value)
{
	if(value >= 0)
	{
		return TextWriteU64Digits(dest, capacity, (u64)value);
	}

	if(capacity < 2)
	{
		return 0;
	}

	// Through s64: -(-2147483648) does not fit in a s32.
	u64 magnitude = (u64)(-(s64)value);
	u32 written = TextWriteU64Digits(dest + 1, capacity - 1, magnitude);
	if(written == 0)
	{
		return 0;
	}

	dest[0] = '-';
	return written + 1;
}

/** The first `precision` significant digits of value (> 0), rounded, and the power of ten of the first one:
 * value ~= 0.digits * 10^(exponent10 + 1), e.g. 0.25 with precision 2 gives digits 25 and exponent10 -1. */
internal_f u64
TextDecimalDigits(f64 value, u32 precision, s32 *exponent10)
{
	// First guess from the binary exponent of the f64: log10(2) = 0.30103. It can be one off, fixed below.
	s32 exponent2 = (s32)((TextF64Bits(value) >> 52) & 0x7FF) - 1023;
	f64 guess = (f64)exponent2 * 0.30102999566398120;
	s32 e10 = (s32)guess;
	if((f64)e10 > guess)
	{
		e10 -= 1; // (s32) rounds towards zero, we want floor
	}

	u64 low = TextPow10U64(precision - 1);
	u64 high = low * 10;
	u64 digits = 0;

	for(u32 attempt = 0;
		attempt < 4;
		++attempt)
	{
		f64 scaled = TextScaleByPow10(value, (s32)precision - 1 - e10);
		digits = (u64)(scaled + 0.5);

		if(digits >= high)
		{
			e10 += 1;
		}
		else if(digits < low)
		{
			e10 -= 1;
		}
		else
		{
			break;
		}
	}

	*exponent10 = e10;
	return digits;
}

/** Writes sign + digits with the decimal point placed by exponent10. out needs TEXT_NUMBER_MAX_CHARS. */
internal_f u32
TextFormatDecimal(char *out, b32 b_negative, u64 digits, u32 precision, s32 exponent10)
{
	// 2.50 is written 2.5
	while((precision > 1) && ((digits % 10) == 0))
	{
		digits /= 10;
		precision -= 1;
	}

	char digit_chars[9];
	for(u32 idx = 0;
		idx < precision;
		++idx)
	{
		digit_chars[precision - 1 - idx] = (char)('0' + (digits % 10));
		digits /= 10;
	}

	u32 at = 0;
	if(b_negative)
	{
		out[at++] = '-';
	}

	s32 count = (s32)precision;
	if((exponent10 >= -4) && (exponent10 <= 8))
	{
		if(exponent10 >= 0)
		{
			// Integer part, padded with zeros when the digits end before the point (1200).
			for(s32 idx = 0;
				idx <= exponent10;
				++idx)
			{
				out[at++] = (idx < count) ? digit_chars[idx] : '0';
			}

			if(count > exponent10 + 1)
			{
				out[at++] = '.';
				for(s32 idx = exponent10 + 1;
					idx < count;
					++idx)
				{
					out[at++] = digit_chars[idx];
				}
			}
		}
		else
		{
			// 0.000123
			out[at++] = '0';
			out[at++] = '.';
			for(s32 idx = 0;
				idx < -exponent10 - 1;
				++idx)
			{
				out[at++] = '0';
			}

			for(s32 idx = 0;
				idx < count;
				++idx)
			{
				out[at++] = digit_chars[idx];
			}
		}
	}
	else
	{
		// 1.5e-7
		out[at++] = digit_chars[0];
		if(count > 1)
		{
			out[at++] = '.';
			for(s32 idx = 1;
				idx < count;
				++idx)
			{
				out[at++] = digit_chars[idx];
			}
		}

		out[at++] = 'e';
		at += TextWriteS32(out + at, TEXT_NUMBER_MAX_CHARS - at, exponent10);
	}

	return at;
}

/** out needs TEXT_NUMBER_MAX_CHARS. */
internal_f u32
TextFormatF32(char *out, f32 value)
{
	u32 bits = TextF32Bits(value);
	b32 b_negative = (bits >> 31) != 0;
	u32 exponent_bits = (bits >> 23) & 0xFF;
	u32 mantissa_bits = bits & 0x7FFFFF;

	if(exponent_bits == 0xFF)
	{
		if(mantissa_bits != 0)
		{
			return TextCopyLiteral(out, "nan");
		}
		return TextCopyLiteral(out, b_negative ? "-inf" : "inf");
	}

	if((bits & 0x7FFFFFFF) == 0)
	{
		return TextCopyLiteral(out, b_negative ? "-0" : "0");
	}

	f64 magnitude = (f64)value;
	if(b_negative)
	{
		magnitude = -magnitude;
	}

	u32 length = 0;
	for(u32 precision = 1;
		precision <= 9;
		++precision)
	{
		s32 exponent10 = 0;
		u64 digits = TextDecimalDigits(magnitude, precision, &exponent10);
		length = TextFormatDecimal(out, b_negative, digits, precision, exponent10);

		f32 read_back = 0.0f;
		if(TextParseF32(out, length, &read_back) && (TextF32Bits(read_back) == bits))
		{
			return length;
		}
	}

	// Not reached: 9 digits always read back exactly (checked by the tests). Keep the 9 digit text anyway.
	return length;
}

global_f u32
TextWriteF32(char *dest, u32 capacity, f32 value)
{
	char text[TEXT_NUMBER_MAX_CHARS];
	u32 length = TextFormatF32(text, value);
	if(length > capacity)
	{
		return 0;
	}

	bytes_copy(dest, text, length);
	return length;
}

global_f b32
TextParseU32(char *text, u32 length, u32 *out)
{
	if(length == 0)
	{
		return false;
	}

	u64 value = 0;
	for(u32 idx = 0;
		idx < length;
		++idx)
	{
		if(!TextIsDigit(text[idx]))
		{
			return false;
		}

		value = value * 10 + (u64)(text[idx] - '0');
		if(value > 0xFFFFFFFF)
		{
			return false;
		}
	}

	*out = (u32)value;
	return true;
}

global_f b32
TextParseS32(char *text, u32 length, s32 *out)
{
	b32 b_negative = (length > 0) && (text[0] == '-');
	u32 start = b_negative ? 1 : 0;

	u32 magnitude = 0;
	if(!TextParseU32(text + start, length - start, &magnitude))
	{
		return false;
	}

	if(b_negative)
	{
		if(magnitude > 2147483648u)
		{
			return false;
		}
		*out = (s32)(-(s64)magnitude);
		return true;
	}

	if(magnitude > 2147483647u)
	{
		return false;
	}
	*out = (s32)magnitude;
	return true;
}

global_f b32
TextParseF32(char *text, u32 length, f32 *out)
{
	u32 at = 0;
	b32 b_negative = false;
	if((at < length) && ((text[at] == '-') || (text[at] == '+')))
	{
		b_negative = (text[at] == '-');
		++at;
	}

	u32 sign_bit = b_negative ? 0x80000000 : 0;
	if(TextEqualsLiteral(text + at, length - at, "inf"))
	{
		*out = TextF32FromBits(sign_bit | 0x7F800000);
		return true;
	}
	if(TextEqualsLiteral(text + at, length - at, "nan"))
	{
		*out = TextF32FromBits(sign_bit | 0x7FC00000);
		return true;
	}

	/* All the digits go into one integer (mantissa) and the position of the point into a power of ten:
	 * "12.5e3" = 125 * 10^(3 - 1). Past 18 digits the rest cannot change a f32, they only move the point. */
	u64 mantissa = 0;
	s32 exponent10 = 0;
	b32 b_any_digit = false;

	while((at < length) && TextIsDigit(text[at]))
	{
		b_any_digit = true;
		if(mantissa < 100000000000000000ull)
		{
			mantissa = mantissa * 10 + (u64)(text[at] - '0');
		}
		else
		{
			exponent10 += 1;
		}
		++at;
	}

	if((at < length) && (text[at] == '.'))
	{
		++at;
		while((at < length) && TextIsDigit(text[at]))
		{
			b_any_digit = true;
			if(mantissa < 100000000000000000ull)
			{
				mantissa = mantissa * 10 + (u64)(text[at] - '0');
				exponent10 -= 1;
			}
			++at;
		}
	}

	if(!b_any_digit)
	{
		return false;
	}

	if((at < length) && ((text[at] == 'e') || (text[at] == 'E')))
	{
		++at;
		b32 b_exponent_negative = false;
		if((at < length) && ((text[at] == '-') || (text[at] == '+')))
		{
			b_exponent_negative = (text[at] == '-');
			++at;
		}

		if((at >= length) || !TextIsDigit(text[at]))
		{
			return false;
		}

		s32 exponent = 0;
		while((at < length) && TextIsDigit(text[at]))
		{
			// Clamped: anything this big is already infinite or zero.
			if(exponent < 100000)
			{
				exponent = exponent * 10 + (text[at] - '0');
			}
			++at;
		}

		exponent10 += b_exponent_negative ? -exponent : exponent;
	}

	if(at != length)
	{
		return false;
	}

	f64 value = TextScaleByPow10((f64)mantissa, exponent10);
	f32 result = (f32)value;

	// Too big for a f32 (it became infinite): that is an error, not a value.
	if((TextF32Bits(result) & 0x7F800000) == 0x7F800000)
	{
		return false;
	}

	*out = TextF32FromBits(TextF32Bits(result) | sign_bit);
	return true;
}

///////
/// Format

struct text_format_t
{
	char *dest;
	u32 capacity; // without the 0
	u32 length;
};

struct text_format_spec_t
{
	b32 b_left;
	b32 b_zeros;
	u32 width;
	s32 precision; // -1 = not given
	u32 size;      // 0 = int, 1 = l, 2 = ll or z
};

internal_f void
TextFormatPutChar(text_format_t *out, char c)
{
	if(out->length < out->capacity)
	{
		out->dest[out->length++] = c;
	}
}

internal_f void
TextFormatPutRepeated(text_format_t *out, char c, u32 count)
{
	for(u32 idx = 0;
		idx < count;
		++idx)
	{
		TextFormatPutChar(out, c);
	}
}

/** The text in its width. Zeros go between the sign and the digits. */
internal_f void
TextFormatPut(text_format_t *out, text_format_spec_t *spec, char *text, u32 length, b32 b_number)
{
	u32 padding = (spec->width > length) ? (spec->width - length) : 0;
	b32 b_zeros = spec->b_zeros && b_number && !spec->b_left;
	u32 at = 0;
	if(!spec->b_left && !b_zeros)
	{
		TextFormatPutRepeated(out, ' ', padding);
	}
	if(b_zeros)
	{
		if((length > 0) && (text[0] == '-'))
		{
			TextFormatPutChar(out, text[at++]);
		}
		TextFormatPutRepeated(out, '0', padding);
	}
	for(;
		at < length;
		++at)
	{
		TextFormatPutChar(out, text[at]);
	}
	if(spec->b_left)
	{
		TextFormatPutRepeated(out, ' ', padding);
	}
}

/** Returns the chars written. dest: at least 20. */
internal_f u32
TextWriteU64Base(char *dest, u64 value, u32 base, char *digits)
{
	char reversed[20]; // 2^64 in base 10
	u32 length = 0;
	do
	{
		reversed[length++] = digits[value % base];
		value /= base;
	} while(value > 0);
	for(u32 idx = 0;
		idx < length;
		++idx)
	{
		dest[idx] = reversed[length - 1 - idx];
	}
	return length;
}

#define TEXT_FORMAT_MAX_DECIMALS 9

/** With exactly this many decimals. dest: at least 48. */
internal_f u32
TextWriteF64Decimals(char *dest, f64 value, u32 decimals)
{
	f64 magnitude = (value < 0.0) ? -value : value;
	if((value != value) || (magnitude >= 1e18))
	{
		return TextWriteF32(dest, TEXT_NUMBER_MAX_CHARS, (f32)value); // nan, inf, huge
	}
	if(decimals > TEXT_FORMAT_MAX_DECIMALS)
	{
		decimals = TEXT_FORMAT_MAX_DECIMALS;
	}
	u64 power = 1;
	for(u32 idx = 0;
		idx < decimals;
		++idx)
	{
		power *= 10;
	}
	u64 whole = (u64)magnitude;
	u64 fraction = (u64)((magnitude - (f64)whole) * (f64)power + 0.5);
	if(fraction >= power) // 0.9996 with 3 decimals: 1.000
	{
		fraction -= power;
		++whole;
	}

	u32 length = 0;
	if(value < 0.0)
	{
		dest[length++] = '-';
	}
	length += TextWriteU64Base(&dest[length], whole, 10, "0123456789");
	if(decimals > 0)
	{
		dest[length++] = '.';
		char digits[20];
		u32 digits_length = TextWriteU64Base(digits, fraction, 10, "0123456789");
		for(u32 idx = digits_length;
			idx < decimals;
			++idx)
		{
			dest[length++] = '0';
		}
		bytes_copy(&dest[length], digits, digits_length);
		length += digits_length;
	}
	return length;
}

/** The flags, width, precision and size after a '%'. Returns where the type letter is. */
internal_f char*
TextFormatReadSpec(char *at, text_format_spec_t *spec, va_list *args)
{
	*spec = {};
	spec->precision = -1;
	while((*at == '-') || (*at == '0'))
	{
		if(*at == '-')
		{
			spec->b_left = true;
		}
		else
		{
			spec->b_zeros = true;
		}
		++at;
	}
	while((*at >= '0') && (*at <= '9'))
	{
		spec->width = spec->width * 10 + (u32)(*at++ - '0');
	}
	if(*at == '.')
	{
		++at;
		spec->precision = 0;
		if(*at == '*')
		{
			spec->precision = va_arg(*args, int);
			++at;
		}
		while((*at >= '0') && (*at <= '9'))
		{
			spec->precision = spec->precision * 10 + (*at++ - '0');
		}
	}
	if(*at == 'z')
	{
		spec->size = 2;
		++at;
	}
	while(*at == 'l')
	{
		++spec->size;
		++at;
	}
	return at;
}

global_f u32
TextFormatArgs(char *dest, u32 capacity, char *format, va_list args)
{
	if(capacity == 0)
	{
		return 0;
	}
	text_format_t out = { dest, capacity - 1, 0 };

	char *at = format;
	while(*at)
	{
		if(*at != '%')
		{
			TextFormatPutChar(&out, *at++);
			continue;
		}

		char *start = at;
		text_format_spec_t spec;
		at = TextFormatReadSpec(at + 1, &spec, &args);
		char type = *at;
		if(type)
		{
			++at;
		}

		char number[64];
		u32 length = 0;
		if(type == '%')
		{
			TextFormatPutChar(&out, '%');
		}
		else if(type == 'c')
		{
			number[0] = (char)va_arg(args, int);
			TextFormatPut(&out, &spec, number, 1, false);
		}
		else if((type == 's') && (spec.size == 0))
		{
			char *text = va_arg(args, char*);
			if(!text)
			{
				text = "(null)";
			}
			// Up to the precision without looking for the 0: %.*s texts may not have one.
			while(((spec.precision < 0) || (length < (u32)spec.precision)) && text[length])
			{
				++length;
			}
			TextFormatPut(&out, &spec, text, length, false);
		}
		else if((type == 's') && (spec.size == 1))
		{
			wchar_t *text = va_arg(args, wchar_t*);
			while(text && *text)
			{
				TextFormatPutChar(&out, (*text < 128) ? (char)*text : '?');
				++text;
			}
		}
		else if((type == 'd') || (type == 'i'))
		{
			s64 value = 0;
			if(spec.size >= 2)
			{
				value = va_arg(args, long long);
			}
			else if(spec.size == 1)
			{
				value = va_arg(args, long);
			}
			else
			{
				value = va_arg(args, int);
			}
			u64 magnitude = (u64)value;
			if(value < 0)
			{
				number[length++] = '-';
				magnitude = 0 - magnitude; // right for the smallest s64 too, which has no positive
			}
			length += TextWriteU64Base(&number[length], magnitude, 10, "0123456789");
			TextFormatPut(&out, &spec, number, length, true);
		}
		else if((type == 'u') || (type == 'x') || (type == 'X'))
		{
			u64 value = 0;
			if(spec.size >= 2)
			{
				value = va_arg(args, unsigned long long);
			}
			else if(spec.size == 1)
			{
				value = va_arg(args, unsigned long);
			}
			else
			{
				value = va_arg(args, unsigned int);
			}
			char *digits = (type == 'X') ? (char*)"0123456789ABCDEF" : (char*)"0123456789abcdef";
			length = TextWriteU64Base(number, value, (type == 'u') ? 10 : 16, digits);
			TextFormatPut(&out, &spec, number, length, true);
		}
		else if(type == 'f')
		{
			length = TextWriteF64Decimals(number, va_arg(args, double), (spec.precision < 0) ? 6 : (u32)spec.precision);
			TextFormatPut(&out, &spec, number, length, true);
		}
		else if(type == 'g')
		{
			length = TextWriteF32(number, sizeof(number), (f32)va_arg(args, double));
			TextFormatPut(&out, &spec, number, length, true);
		}
		else
		{
			while(*start)
			{
				TextFormatPutChar(&out, *start++);
			}
			break;
		}
	}
	dest[out.length] = 0;
	return out.length;
}

global_f u32
TextFormat(char *dest, u32 capacity, char *format, ...)
{
	va_list args;
	va_start(args, format);
	u32 length = TextFormatArgs(dest, capacity, format, args);
	va_end(args);
	return length;
}
