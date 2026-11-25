#pragma once

#include "civ3/guest/native.h"
#include "civ3/engine/animation.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/ui/controls.h"

namespace civ3::game {

void method_noop_1(rc::Cpu& c, uint32_t unused_arg_0);
void method_noop_2(rc::Cpu& c, uint32_t unused_arg_0, uint32_t unused_arg_1);
void method_noop_3(rc::Cpu& c, uint32_t unused_arg_0, uint32_t unused_arg_1, uint32_t unused_arg_2);
uint32_t method_zero_1(rc::Cpu& c, uint32_t unused_arg_0);
uint32_t method_zero_2(rc::Cpu& c, uint32_t unused_arg_0, uint32_t unused_arg_1);
uint32_t method_zero_3(rc::Cpu& c, uint32_t unused_arg_0, uint32_t unused_arg_1, uint32_t unused_arg_2);
uint32_t method_zero_4(rc::Cpu& c, uint32_t unused_arg_0, uint32_t unused_arg_1, uint32_t unused_arg_2, uint32_t unused_arg_3);
uint32_t method_zero_7(rc::Cpu& c, uint32_t unused_arg_0, uint32_t unused_arg_1, uint32_t unused_arg_2, uint32_t unused_arg_3, uint32_t unused_arg_4, uint32_t unused_arg_5, uint32_t unused_arg_6);
uint32_t method_0x18_4(rc::Cpu& c, uint32_t unused_arg_0, uint32_t unused_arg_1, uint32_t unused_arg_2, uint32_t unused_arg_3);
uint32_t method_one(rc::Cpu& c);
uint32_t method_one_second(rc::Cpu& c);
uint32_t method_one_2(rc::Cpu& c, uint32_t unused_arg_0, uint32_t unused_arg_1);
uint32_t form_poll_network(rc::Cpu& c);
uint32_t method_first_argument(rc::Cpu&, uint32_t argument);
gaddr<void> method_this(rc::Cpu&, gaddr<void> self);
Form method_this_from_surface(rc::Cpu& c, Surface self);
uint32_t method_dword_at_4(rc::Cpu& c, gaddr<void> self);
uint32_t method_dword_at_8(rc::Cpu& c, gaddr<void> self);
uint32_t method_dword_at_0x48(rc::Cpu& c, gaddr<void> self);
uint32_t method_dword_at_0x4c(rc::Cpu& c, gaddr<void> self);
gaddr<const char> method_address_of_0x74(rc::Cpu&, biq::Civilization self);
uint32_t method_dword_at_0x20_1(rc::Cpu&, AnimationInfo self, uint32_t);
uint32_t method_dword_at_0x24_1(rc::Cpu&, AnimationInfo self, uint32_t);
uint32_t surface_slot_init(rc::Cpu& c, Surface self, uint32_t width, uint32_t height, uint32_t bits, uint32_t flags);
uint32_t surface_slot_create(rc::Cpu& c, Surface self, uint32_t width, uint32_t height, uint32_t bits);
uint32_t surface_slot_release(rc::Cpu& c, Surface self);
uint32_t form_slot_present(rc::Cpu& c, Form self);
} // namespace civ3::game

CIV3_NATIVE(stdcall, civ3::game::method_noop_1, method_noop_1);
CIV3_NATIVE(stdcall, civ3::game::method_noop_2, method_noop_2);
CIV3_NATIVE(stdcall, civ3::game::method_noop_3, method_noop_3);
CIV3_NATIVE(stdcall, civ3::game::method_zero_1, method_zero_1);
CIV3_NATIVE(stdcall, civ3::game::method_zero_2, method_zero_2);
CIV3_NATIVE(stdcall, civ3::game::method_zero_3, method_zero_3);
CIV3_NATIVE(stdcall, civ3::game::method_zero_4, method_zero_4);
CIV3_NATIVE(stdcall, civ3::game::method_zero_7, method_zero_7);
CIV3_NATIVE(stdcall, civ3::game::method_0x18_4, method_0x18_4);
CIV3_NATIVE(cdecl, civ3::game::method_one, method_one);
CIV3_NATIVE(cdecl, civ3::game::method_one_second, method_one_second);
CIV3_NATIVE(stdcall, civ3::game::method_one_2, method_one_2);
CIV3_NATIVE(cdecl, civ3::game::form_poll_network, form_poll_network);
CIV3_NATIVE(stdcall, civ3::game::method_first_argument, method_first_argument);
CIV3_NATIVE(thiscall, civ3::game::method_this, method_this);
CIV3_NATIVE(thiscall, civ3::game::method_this_from_surface, method_this_from_surface);
CIV3_NATIVE(thiscall, civ3::game::method_dword_at_4, method_dword_at_4);
CIV3_NATIVE(thiscall, civ3::game::method_dword_at_8, method_dword_at_8);
CIV3_NATIVE(thiscall, civ3::game::method_dword_at_0x48, method_dword_at_0x48);
CIV3_NATIVE(thiscall, civ3::game::method_dword_at_0x4c, method_dword_at_0x4c);
CIV3_NATIVE(thiscall, civ3::game::method_address_of_0x74, method_address_of_0x74);
CIV3_NATIVE(thiscall, civ3::game::method_dword_at_0x20_1, method_dword_at_0x20_1);
CIV3_NATIVE(thiscall, civ3::game::method_dword_at_0x24_1, method_dword_at_0x24_1);
CIV3_NATIVE(thiscall, civ3::game::surface_slot_init, surface_slot_init);
CIV3_NATIVE(thiscall, civ3::game::surface_slot_create, surface_slot_create);
CIV3_NATIVE(thiscall, civ3::game::surface_slot_release, surface_slot_release);
CIV3_NATIVE(thiscall, civ3::game::form_slot_present, form_slot_present);
