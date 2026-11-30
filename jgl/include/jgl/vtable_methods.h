// Forward declarations of jgl.dll vtable methods.
#pragma once

#include "civ3/guest/view.h"
#include "civ3/guest/word.h"
#include "jgl/font.h"
#include "jgl/graphsy.h"
#include "jgl/object.h"
#include "jgl/palette.h"
#include "jgl/sprite.h"
#include "jgl/surface.h"

namespace civ3 { struct Palette; }

namespace jgl::font {
Font* delete_from_base(Object* self, uint32_t flags);
} // namespace jgl::font
namespace jgl::graphsy {
void ignored_1(void*, uint32_t);
uint32_t is_rgb565(void*);
uint32_t unimplemented_4(void*, uint32_t, uint32_t, uint32_t, uint32_t);
} // namespace jgl::graphsy

