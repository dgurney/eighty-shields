// The Civilopedia's form: its drawing, its buttons, its alphabet, its keys
// and its life.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/civilopedia.h"

namespace civ3::ui {

// Its constructor and destructor (0x004d71c0, 0x004d73f0), its deleting
// destructor (slot 0, 0x004d77c0) and that of its surface's vtable
// (civilopedia_surface_vtable's slot 0xc, 0x004d73e0).
Civilopedia* civilopedia_construct(Civilopedia* self);

} // namespace civ3::ui

