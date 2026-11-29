// Numeric and memory helpers called by the engine's drawing objects.
#include "civ3/engine/drawing.h"
#include "civ3/engine/state.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/pcx.h"
#include "civ3/guest/override.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/frame.h"
#include "civ3/raw.h"

namespace {
CIV3_GLOBAL(legacy_default_font, legacy_font_default, civ3::gaddr<civ3::DrawingFont>);

uint8_t first_byte(civ3::gaddr<const char> text) { return static_cast<uint8_t>(civ3::chars(text)[0]); }

uint32_t binary(civ3::gaddr<const char> text) {
	uint32_t value=0;
	for (uint8_t ch=first_byte(text);ch=='0'||ch=='1';text+=1,ch=first_byte(text)) value=value*2+ch-'0';
	return value;
}
uint32_t hexadecimal(civ3::gaddr<const char> text) {
	uint32_t value=0;
	for (;;) {
		const uint8_t ch=first_byte(text);
		text+=1;
		uint32_t digit;
		if (ch>='0'&&ch<='9') digit=ch-'0';
		else if (ch>='A'&&ch<='F') digit=ch-'A'+10;
		else if (ch>='a'&&ch<='f') digit=ch-'a'+10;
		else return value;
		value=value*16+digit;
	}
}
}
uint32_t civ3::engine::parse_binary(const gaddr<const char> text) {return binary(text);}
uint32_t civ3::engine::parse_hexadecimal(const gaddr<const char> text) {return hexadecimal(text);}
uint32_t civ3::engine::parse_engine_number(gaddr<char> text) {
	if (first_byte(text)=='0') {
		text+=1;
		const uint8_t prefix=first_byte(text);
		if (prefix=='B'||prefix=='b') return binary(text+1);
		if (prefix=='X'||prefix=='x') return hexadecimal(text+1);
		if (prefix=='D'||prefix=='d') text+=1;
	}
	return civ3::crt::read_decimal(text);
}
void civ3::engine::swap_dwords(gaddr<uint32_t> first, gaddr<uint32_t> second) {
	if (first != second) swap(deref(first), deref(second));
}
civ3::gaddr<const char> civ3::engine::find_character_back(const gaddr<const char> first, gaddr<const char> last, const uint8_t ch) {

	if (!first||!last) return nullptr;
	for (uint32_t remaining=static_cast<uint32_t>(last-first);remaining;--remaining,last-=1) if (first_byte(last)==ch) return last;
	return nullptr;
}
uint32_t civ3::engine::integer_square_root(const int32_t value) {
	if (value<=1) return value;
	int32_t guess=value>>1;
	for (;;) {
		const int32_t next=(value/guess+guess)>>1;
		if (next>=guess) return guess;
		guess=next;
	}
}
void civ3::engine::fill16(gaddr<uint8_t> dest, const uint16_t word, const uint32_t count) {

	if (count&1) {civ3::store<uint16_t>(civ3::raw_bytes(dest), word);dest+=2;}
	const uint32_t pair=word|(static_cast<uint32_t>(word)<<16);
	const int32_t pairs=static_cast<int32_t>(count)/2;
	for (int32_t i=0;i<pairs;++i,dest+=4) civ3::store<uint32_t>(civ3::raw_bytes(dest), pair);
	return;
}
void civ3::engine::font_set_default(DrawingFont font) {
	legacy_default_font() = font;
}
// Sets a rectangle from origin (x, y) and size (w, h), returning its address
// (0x0048bdc0).
civ3::UiRect civ3::engine::rect_set(UiRect r, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	r.left() = static_cast<int32_t>(x);
	r.top() = static_cast<int32_t>(y);
	r.right() = static_cast<int32_t>(x + width);
	r.bottom() = static_cast<int32_t>(y + height);
	return r;
}
// Packs 8-bit RGB channels into a high-bit-tagged RGB565 or RGB555 pixel
// matching jgl's format (0x0048d180).
uint32_t civ3::engine::color_from_rgb(uint32_t red, uint32_t green, uint32_t blue) {
	const uint32_t is_565 = the_jgl()->is_rgb565();
	const uint32_t b = (blue & 0xffu) >> 3;
	if (is_565 == 1) return 0x80000000u | ((red & 0xf8u) << 8) | ((green & 0xfcu) << 3) | b;
	return 0x80000000u | ((red & 0xf8u) << 7) | ((green & 0xf8u) << 2) | b;
}
