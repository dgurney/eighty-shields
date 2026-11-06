// Numeric and memory helpers called by the engine's drawing objects.
#include "civ3/crt/strings.h"
#include "civ3/override.h"
#include "civ3/view.h"

CIV3_HAND_WRITTEN(parse_binary);
CIV3_HAND_WRITTEN(parse_hexadecimal);
namespace {
uint32_t binary(rc::Cpu& c,uint32_t text) {
	uint32_t value=0;
	for (uint8_t ch=rc::rd8(c.mem,text);ch=='0'||ch=='1';ch=rc::rd8(c.mem,++text)) value=value*2+ch-'0';
	return value;
}
uint32_t hexadecimal(rc::Cpu& c,uint32_t text) {
	uint32_t value=0;
	for (;;) {
		const uint8_t ch=rc::rd8(c.mem,text++);
		uint32_t digit;
		if (ch>='0'&&ch<='9') digit=ch-'0';
		else if (ch>='A'&&ch<='F') digit=ch-'A'+10;
		else if (ch>='a'&&ch<='f') digit=ch-'a'+10;
		else return value;
		value=value*16+digit;
	}
}
}
CIV3_CDECL(parse_binary) {return binary(c,A(0));}
CIV3_CDECL(parse_hexadecimal) {return hexadecimal(c,A(0));}
CIV3_CDECL(parse_engine_number) {
	uint32_t text=A(0);
	if (rc::rd8(c.mem,text)=='0') {
		++text;
		const uint8_t prefix=rc::rd8(c.mem,text);
		if (prefix=='B'||prefix=='b') return binary(c,text+1);
		if (prefix=='X'||prefix=='x') return hexadecimal(c,text+1);
		if (prefix=='D'||prefix=='d') ++text;
	}
	return civ3::crt::read_decimal(c,text);
}
CIV3_CDECL(swap_dwords) {
	const uint32_t a=A(0),b=A(1);
	if (a!=b) {
		civ3::Field<uint32_t> first(c.mem,a),second(c.mem,b);
		const uint32_t saved=first;
		first=second.get();second=saved;
	}
	return c.eax;
}
CIV3_CDECL(find_character_back) {
	const uint32_t first=A(0);uint32_t last=A(1);const uint8_t ch=A(2);
	if (!first||!last) return 0;
	for (uint32_t remaining=last-first;remaining;--remaining,--last) if (rc::rd8(c.mem,last)==ch) return last;
	return 0;
}
CIV3_CDECL(integer_square_root) {
	const int32_t value=A(0);
	if (value<=1) return value;
	int32_t guess=value>>1;
	for (;;) {
		const int32_t next=(value/guess+guess)>>1;
		if (next>=guess) return guess;
		guess=next;
	}
}
CIV3_CDECL(fill16) {
	uint32_t dest=A(0);const uint16_t word=A(1);const uint32_t count=A(2);
	if (count&1) {rc::wr16(c.mem,dest,word);dest+=2;}
	const uint32_t pair=word|(static_cast<uint32_t>(word)<<16);
	const int32_t pairs=static_cast<int32_t>(count)/2;
	for (int32_t i=0;i<pairs;++i,dest+=4) rc::wr32(c.mem,dest,pair);
	return c.eax;
}
CIV3_CDECL(font_set_default) {
	rc::wr32(c.mem,civ3::globals::legacy_font_default,A(0));
	return c.eax;
}
