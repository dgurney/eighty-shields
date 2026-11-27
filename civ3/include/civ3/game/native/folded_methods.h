#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/word.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/audio.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/ui/controls.h"

namespace civ3::game {

void method_noop_1(Word unused_arg_0);
void method_noop_2(Word unused_arg_0, Word unused_arg_1);
void method_noop_3(Word unused_arg_0, Word unused_arg_1, Word unused_arg_2);
uint32_t method_zero_1(Word unused_arg_0);
uint32_t method_zero_2(Word unused_arg_0, Word unused_arg_1);
uint32_t method_zero_3(Word unused_arg_0, Word unused_arg_1, Word unused_arg_2);
uint32_t method_zero_4(Word unused_arg_0, Word unused_arg_1, Word unused_arg_2, Word unused_arg_3);
uint32_t method_zero_7(Word unused_arg_0, Word unused_arg_1, Word unused_arg_2, Word unused_arg_3, Word unused_arg_4, Word unused_arg_5, Word unused_arg_6);
uint32_t method_0x18_4(Word unused_arg_0, Word unused_arg_1, Word unused_arg_2, Word unused_arg_3);
uint32_t method_one();
uint32_t method_one_second();
uint32_t method_one_2(Word unused_arg_0, Word unused_arg_1);
uint32_t form_poll_network();
uint32_t method_first_argument(uint32_t argument);
gaddr<void> method_this(gaddr<void> self);
Form method_this_from_surface(Surface self);
gaddr<int8_t> method_dword_at_4(AnimationInfo self);
Word method_dword_at_8(gaddr<void> self);
gaddr<SoundProxy> method_dword_at_0x48(SoundProxy self);
gaddr<SoundProxy> method_dword_at_0x4c(SoundProxy self);
gaddr<const char> method_address_of_0x74(biq::Civilization self);
uint32_t method_dword_at_0x20_1(AnimationInfo self, uint32_t);
uint32_t method_dword_at_0x24_1(AnimationInfo self, uint32_t);
uint32_t surface_slot_init(Surface self, uint32_t width, uint32_t height, uint32_t bits, uint32_t flags);
uint32_t surface_slot_create(Surface self, uint32_t width, uint32_t height, uint32_t bits);
uint32_t surface_slot_release(Surface self);
uint32_t form_slot_present(Form self);
} // namespace civ3::game

