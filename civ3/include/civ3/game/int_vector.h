// The int vector's methods that hand-written code inlines as the original
// does (civ3/game/int_vector.cpp).
#pragma once

#include "civ3/game/biq/unit_type.h"

namespace civ3 {
struct DwordList;
}

namespace civ3::int_vector {

// The element pointers are the vector's, and `value` the bytes of the
// element to copy (an int, or a pair of them).

// resize(n, value): elements of the int at `value` added up to `n`, or the
// vector cut to `n` (int_vector_resize). Its calls go `depth` below c.esp,
// under a caller's frame that holds `value`.
void resize(rc::Cpu& c, biq::IntVector v, uint32_t n, gaddr<const void> value, uint32_t depth = 0);

// The same instances for a vector of pairs of ints (the lava's, the city
// screen's luxuries): its count, insert(at, n, value), whose calls go
// `depth` below c.esp, and erase(from, to).
uint32_t pairs_count(rc::Cpu& c, biq::IntVector v);
void pairs_insert(rc::Cpu& c, biq::IntVector v, gaddr<int32_t> at, uint32_t n, gaddr<const void> value,
                  uint32_t depth = 0);
void pairs_erase(rc::Cpu& c, biq::IntVector v, gaddr<int32_t> from, gaddr<int32_t> to);

uint32_t size(rc::Cpu& c, biq::IntVector v);

uint32_t lava_size(rc::Cpu& c, biq::IntVector v);

gaddr<int32_t> uninitialized_copy(rc::Cpu& c, gaddr<int32_t> first, gaddr<int32_t> last, gaddr<int32_t> to);

gaddr<int32_t> uninitialized_fill(rc::Cpu& c, gaddr<int32_t> to, uint32_t n, gaddr<const void> value);

gaddr<int32_t> lava_uninitialized_copy(rc::Cpu& c, gaddr<int32_t> first, gaddr<int32_t> last, gaddr<int32_t> to);

gaddr<int32_t> lava_uninitialized_fill(rc::Cpu& c, gaddr<int32_t> to, uint32_t n, gaddr<const void> value);

gaddr<int32_t> copy(rc::Cpu& c, gaddr<int32_t> first, gaddr<int32_t> last, gaddr<int32_t> to);

gaddr<int32_t> construct(rc::Cpu& c, gaddr<int32_t> at, gaddr<const void> value);

gaddr<int32_t> erase(rc::Cpu& c, biq::IntVector v, gaddr<int32_t> from, gaddr<int32_t> to);

void resize_entry(rc::Cpu& c, biq::IntVector v, uint32_t n, gaddr<const void> value);

void lava_resize(rc::Cpu& c, biq::IntVector v, uint32_t n, gaddr<const void> value);


void insert(rc::Cpu& c, biq::IntVector v, gaddr<int32_t> at, uint32_t n, gaddr<const void> value);

biq::IntVector assign(rc::Cpu& c, biq::IntVector v, biq::IntVector other);

uint32_t push_dword(rc::Cpu& c, DwordList list, Word value);




} // namespace civ3::int_vector
CIV3_NATIVE(thiscall, civ3::int_vector::size, int_vector_size);
CIV3_NATIVE(thiscall, civ3::int_vector::lava_size, lava_size);
CIV3_NATIVE(stdcall, civ3::int_vector::uninitialized_copy, int_uninitialized_copy);
CIV3_NATIVE(stdcall, civ3::int_vector::uninitialized_fill, int_uninitialized_fill);
CIV3_NATIVE(stdcall, civ3::int_vector::lava_uninitialized_copy, lava_uninitialized_copy);
CIV3_NATIVE(stdcall, civ3::int_vector::lava_uninitialized_fill, lava_uninitialized_fill);
CIV3_NATIVE(cdecl, civ3::int_vector::copy, int_copy);
CIV3_NATIVE(cdecl, civ3::int_vector::construct, int_construct);
CIV3_NATIVE(thiscall, civ3::int_vector::erase, int_vector_erase);
CIV3_NATIVE(thiscall, civ3::int_vector::resize_entry, int_vector_resize);
CIV3_NATIVE(thiscall, civ3::int_vector::lava_resize, lava_resize);
CIV3_NATIVE(thiscall, civ3::int_vector::insert, int_vector_insert);
CIV3_NATIVE(thiscall, civ3::int_vector::assign, int_vector_assign);
CIV3_NATIVE(thiscall, civ3::int_vector::push_dword, dword_list_push);
