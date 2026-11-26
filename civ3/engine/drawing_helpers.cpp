// Numeric and memory helpers called by the engine's drawing objects.
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/pcx.h"
#include "civ3/guest/override.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/bytes.h"

namespace {
using civ3::Bytes;
CIV3_GLOBAL(legacy_default_font, legacy_font_default, civ3::gaddr<civ3::DrawingFont>);

uint32_t binary(rc::Cpu& c,civ3::gaddr<const char> text) {
	uint32_t value=0;
	for (uint8_t ch=Bytes(c, text).at<uint8_t>(0);ch=='0'||ch=='1';text+=1,ch=Bytes(c, text).at<uint8_t>(0)) value=value*2+ch-'0';
	return value;
}
uint32_t hexadecimal(rc::Cpu& c,civ3::gaddr<const char> text) {
	uint32_t value=0;
	for (;;) {
		const uint8_t ch=Bytes(c, text).at<uint8_t>(0);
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
uint32_t civ3::engine::parse_binary(rc::Cpu& c, const gaddr<const char> text) {return binary(c,text);}
CIV3_ADAPTER(parse_binary, civ3::engine::parse_binary);
uint32_t civ3::engine::parse_hexadecimal(rc::Cpu& c, const gaddr<const char> text) {return hexadecimal(c,text);}
CIV3_ADAPTER(parse_hexadecimal, civ3::engine::parse_hexadecimal);
uint32_t civ3::engine::parse_engine_number(rc::Cpu& c, gaddr<char> text) {
	if (Bytes(c, text).at<uint8_t>(0)=='0') {
		text+=1;
		const uint8_t prefix=Bytes(c, text).at<uint8_t>(0);
		if (prefix=='B'||prefix=='b') return binary(c,text+1);
		if (prefix=='X'||prefix=='x') return hexadecimal(c,text+1);
		if (prefix=='D'||prefix=='d') text+=1;
	}
	return civ3::crt::read_decimal(c,text);
}
CIV3_ADAPTER(parse_engine_number, civ3::engine::parse_engine_number);
void civ3::engine::swap_dwords(rc::Cpu& c, gaddr<uint32_t> first, gaddr<uint32_t> second) {
	if (first != second) swap(deref(c, first), deref(c, second));
}
CIV3_ADAPTER(swap_dwords, civ3::engine::swap_dwords);
civ3::gaddr<const char> civ3::engine::find_character_back(rc::Cpu& c, const gaddr<const char> first, gaddr<const char> last, const uint8_t ch) {

	if (!first||!last) return nullptr;
	for (uint32_t remaining=static_cast<uint32_t>(last-first);remaining;--remaining,last-=1) if (Bytes(c, last).at<uint8_t>(0)==ch) return last;
	return nullptr;
}
CIV3_ADAPTER(find_character_back, civ3::engine::find_character_back);
uint32_t civ3::engine::integer_square_root(rc::Cpu&, const int32_t value) {
	if (value<=1) return value;
	int32_t guess=value>>1;
	for (;;) {
		const int32_t next=(value/guess+guess)>>1;
		if (next>=guess) return guess;
		guess=next;
	}
}
CIV3_ADAPTER(integer_square_root, civ3::engine::integer_square_root);
void civ3::engine::fill16(rc::Cpu& c, gaddr<uint8_t> dest, const uint16_t word, const uint32_t count) {

	if (count&1) {Bytes(c, dest).at<uint16_t>(0) = word;dest+=2;}
	const uint32_t pair=word|(static_cast<uint32_t>(word)<<16);
	const int32_t pairs=static_cast<int32_t>(count)/2;
	for (int32_t i=0;i<pairs;++i,dest+=4) Bytes(c, dest).at<uint32_t>(0) = pair;
	return;
}
CIV3_ADAPTER(fill16, civ3::engine::fill16);
void civ3::engine::font_set_default(rc::Cpu& c, DrawingFont font) {
	legacy_default_font(c) = font;
}
CIV3_ADAPTER(font_set_default, civ3::engine::font_set_default);
// Sets a rectangle from origin (x, y) and size (w, h), returning its address
// (0x0048bdc0).
civ3::UiRect civ3::engine::rect_set(rc::Cpu&, UiRect r, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	r.left() = static_cast<int32_t>(x);
	r.top() = static_cast<int32_t>(y);
	r.right() = static_cast<int32_t>(x + width);
	r.bottom() = static_cast<int32_t>(y + height);
	return r;
}
CIV3_ADAPTER(rect_set, civ3::engine::rect_set);
// Packs 8-bit RGB channels into a high-bit-tagged RGB565 or RGB555 pixel
// matching jgl's format (0x0048d180).
uint32_t civ3::engine::color_from_rgb(rc::Cpu& c, uint32_t red, uint32_t green, uint32_t blue) {
	const uint32_t is_565 = jgl_object_ptr(c)->is_rgb565(c);
	const uint32_t b = (blue & 0xffu) >> 3;
	if (is_565 == 1) return 0x80000000u | ((red & 0xf8u) << 8) | ((green & 0xfcu) << 3) | b;
	return 0x80000000u | ((red & 0xf8u) << 7) | ((green & 0xf8u) << 2) | b;
}
CIV3_ADAPTER(color_from_rgb, civ3::engine::color_from_rgb);
