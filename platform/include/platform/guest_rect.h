// Operations on rectangles held by the game, in guest memory.
#pragma once
#include "platform/rect.h"
namespace rc { struct Cpu; }
namespace platform::rect {
bool clear(rc::Cpu& c, uint32_t out);
bool equal(rc::Cpu& c, uint32_t a, uint32_t b);
bool intersect(rc::Cpu& c, uint32_t out, uint32_t a, uint32_t b);
bool unite(rc::Cpu& c, uint32_t out, uint32_t a, uint32_t b);
bool offset(rc::Cpu& c, uint32_t out, uint32_t dx, uint32_t dy);
bool inflate(rc::Cpu& c, uint32_t out, uint32_t dx, uint32_t dy);
bool contains(rc::Cpu& c, uint32_t area, uint32_t x, uint32_t y);
bool empty(rc::Cpu& c, uint32_t area);
} // namespace platform::rect
