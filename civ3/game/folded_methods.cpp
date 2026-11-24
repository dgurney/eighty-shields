// The game's folded methods: one-line bodies that the linker gave one copy
// each, which the vtables of many classes share and some callers call
// directly (the int vectors' destroy of a range). Each name says what the
// code does, whoever's slot it fills; `_N` is the count of stack arguments
// it pops. The engine's own copies are in civ3/engine/audio_helpers.cpp.
#include "civ3/net/poll.h"
#include "civ3/engine/animation.h"
#include "civ3/guest/override.h"
#include "civ3/game/native/folded_methods.h"

CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_create);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(window_present);

// The empty bodies leave eax as they find it.
CIV3_STDCALL(method_noop_1, 1) { return c.eax; }
void civ3::game::method_noop_2(rc::Cpu&, uint32_t, uint32_t) {}
CIV3_ADAPTER(method_noop_2, civ3::game::method_noop_2);
CIV3_STDCALL(method_noop_3, 3) { return c.eax; }

CIV3_STDCALL(method_zero_1, 1) { (void)c; return 0; }
CIV3_STDCALL(method_zero_2, 2) { (void)c; return 0; }
CIV3_STDCALL(method_zero_3, 3) { (void)c; return 0; }
CIV3_STDCALL(method_zero_4, 4) { (void)c; return 0; }
CIV3_STDCALL(method_zero_7, 7) { (void)c; return 0; }
CIV3_STDCALL(method_0x18_4, 4) { (void)c; return 0x18; }
CIV3_CDECL(method_one) { (void)c; return 1; }
// The same body again, which the linker kept apart (the timer slots, 0x118,
// of the credits' and two other screens' vtables).
CIV3_CDECL(method_one_second) { (void)c; return 1; }
CIV3_STDCALL(method_one_2, 2) { (void)c; return 1; }
CIV3_STDCALL(method_first_argument, 1) { return A(0); }
CIV3_THISCALL(method_this, 0) { return c.ecx; }
// The same from a form's surface part (0x274 into it): the form.
CIV3_THISCALL(method_this_from_surface, 0) { return c.ecx - 0x274; }
namespace {
struct DwordAt4Layout {
	uint32_t vtable;
	uint32_t value;
};
static_assert(offsetof(DwordAt4Layout, value) == 4);
struct DwordAt4 : civ3::View<DwordAt4, DwordAt4Layout> {
	using View::View;
	CIV3_FIELDS(vtable, value)
};
} // namespace

// The dword at 4 (improvement art's row, unit/animation INI path) and at 8
// (a tile's resource, its slot 0x9c, among its users), and the address 0x74
// into the object (a civilization's adjective, its slot 8).
CIV3_THISCALL(method_dword_at_4, 0) { return DwordAt4(c, c.ecx).value(); }
CIV3_THISCALL(method_dword_at_8, 0) { return rc::rd32(c.mem, c.ecx + 8); }
CIV3_THISCALL(method_address_of_0x74, 0) { return c.ecx + 0x74; }
// The dwords at 0x20 and 0x24, popping an argument they do not read (the
// animations' info's slots 0x4c and 0x50, whose fields they are).
CIV3_THISCALL(method_dword_at_0x20_1, 1) { return civ3::AnimationInfo(c, c.ecx).unknown_20(); }
CIV3_THISCALL(method_dword_at_0x24_1, 1) { return civ3::AnimationInfo(c, c.ecx).unknown_24(); }

// The surface's slots 0 to 2, which the surface parts of the forms keep:
// its making from a size with no flags, its making through jgl, and its
// release.
CIV3_THISCALL(surface_slot_init, 4) { return civ3::call_method(c, civ3_surface_init, c.ecx, {A(0), A(1), A(2), A(3), 0, 0}); }
CIV3_THISCALL(surface_slot_create, 3) { return civ3::call_method(c, civ3_surface_create, c.ecx, {A(0), A(1), A(2)}); }
CIV3_THISCALL(surface_slot_release, 0) { return civ3::call_method(c, civ3_surface_release, c.ecx); }

// A form's slot that shows it at once (window_present without its flag).
CIV3_THISCALL(form_slot_present, 0) { return civ3::call_method(c, civ3_window_present, c.ecx, {0}); }

// A screen's poll that has nothing of its own: the network's messages
// handled, and 1.
CIV3_CDECL(form_poll_network) {
	civ3::direct<civ3::net::poll>(c);
	return 1;
}
