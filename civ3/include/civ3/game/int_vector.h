#pragma once

#include "civ3/game/biq/unit_type.h"
#include "civ3/guest/native.h"

// The int vector's methods that hand-written code inlines as the original
// does (civ3/game/int_vector.cpp).
namespace civ3 {
struct DwordList;
}

namespace civ3::int_vector {

// The element pointers are the vector's, and `value` the bytes of the
// element to copy (an int, or a pair of them).

// resize(n, value): elements of the int at `value` added up to `n`, or the
// vector cut to `n` (int_vector_resize). Its calls go `depth` below c.esp,
// under a caller's frame that holds `value`.
void resize(biq::IntVector* v, uint32_t n, const void* value);

// The same instances for a vector of pairs of ints (the lava's, the city
// screen's luxuries): its count, insert(at, n, value), and erase(from, to).
uint32_t pairs_count(biq::IntVector* v);
void pairs_insert(biq::IntVector* v, int32_t* at, uint32_t n, const void* value);
void pairs_erase(biq::IntVector* v, int32_t* from, int32_t* to);

uint32_t size(biq::IntVector* v);

uint32_t lava_size(biq::IntVector* v);

int32_t* uninitialized_copy(int32_t* first, int32_t* last, int32_t* to);

int32_t* uninitialized_fill(int32_t* to, uint32_t n, const void* value);

int32_t* lava_uninitialized_copy(int32_t* first, int32_t* last, int32_t* to);

int32_t* lava_uninitialized_fill(int32_t* to, uint32_t n, const void* value);

int32_t* copy(int32_t* first, int32_t* last, int32_t* to);

int32_t* construct(int32_t* at, const void* value);

int32_t* erase(biq::IntVector* v, int32_t* from, int32_t* to);

void resize_entry(biq::IntVector* v, uint32_t n, const void* value);

void lava_resize(biq::IntVector* v, uint32_t n, const void* value);

void insert(biq::IntVector* v, int32_t* at, uint32_t n, const void* value);

biq::IntVector* assign(biq::IntVector* v, biq::IntVector* other);

uint32_t push_dword(DwordList* list, Word value);

} // namespace civ3::int_vector

namespace civ3::game {

int32_t* int_vector_at(civ3::biq::IntVector* v, uint32_t i);
uint32_t vector_out_of_range(const void* unused_self);
uint32_t lava_out_of_range(const void* unused_self);
uint32_t unit_rows_out_of_range(const void* unused_self);

} // namespace civ3::game
