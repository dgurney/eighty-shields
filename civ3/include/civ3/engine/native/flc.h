#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t flc_delta_fli(rc::Cpu& c, uint32_t unused_self, uint32_t unused_arg_0, uint32_t unused_arg_1, uint32_t unused_arg_2);
civ3::Flc flc_construct(rc::Cpu& c, civ3::Flc flc);
uint32_t flc_close(rc::Cpu& c, civ3::Flc flc);
uint32_t flc_destruct(rc::Cpu& c, civ3::FlcPlayer player);
uint32_t flc_next_frame(rc::Cpu& c, civ3::Flc flc, civ3::FlcPlayer player, uint32_t target);
uint32_t flc_black(rc::Cpu& c, uint32_t unused_self, uint32_t unused_arg_0, uint32_t unused_arg_1, uint32_t target);

uint32_t flc_delete(rc::Cpu& c, uint32_t self, uint32_t flags);
uint32_t flc_index(rc::Cpu& c, civ3::Flc flc, uint32_t direction_count, uint32_t frame_count);
uint32_t flc_open(rc::Cpu& c, civ3::Flc flc, uint32_t source, uint32_t open_flags, uint32_t palette, uint32_t palette_mode);
uint32_t flc_decode_frame(rc::Cpu& c, civ3::Flc flc, uint32_t direction_index, uint32_t frame_index, civ3::FlcPlayer player, uint32_t target);
uint32_t flc_chunk(rc::Cpu& c, uint32_t flc, uint32_t chunk, civ3::FlcPlayer player, uint32_t target);
uint32_t flc_color(rc::Cpu& c, civ3::Flc flc, uint32_t chunk);
uint32_t flc_delta_flc(rc::Cpu& c, civ3::Flc flc, uint32_t chunk, uint32_t unused_arg_1, uint32_t target);
uint32_t flc_byte_run(rc::Cpu& c, civ3::Flc flc, uint32_t chunk, uint32_t unused_arg_1, uint32_t target);
uint32_t flc_fli_copy(rc::Cpu& c, uint32_t unused_self, uint32_t chunk, uint32_t unused_arg_1, uint32_t target);

uint32_t flc_load(rc::Cpu& c, civ3::Flc flc, uint32_t flags);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::flc_delta_fli, flc_delta_fli);
CIV3_NATIVE(thiscall, civ3::engine::flc_construct, flc_construct);
CIV3_NATIVE(thiscall, civ3::engine::flc_close, flc_close);
CIV3_NATIVE(thiscall, civ3::engine::flc_destruct, flc_destruct);
CIV3_NATIVE(thiscall, civ3::engine::flc_next_frame, flc_next_frame);
CIV3_NATIVE(thiscall, civ3::engine::flc_black, flc_black);
CIV3_NATIVE(thiscall, civ3::engine::flc_delete, flc_delete);
CIV3_NATIVE(thiscall, civ3::engine::flc_index, flc_index);
CIV3_NATIVE(thiscall, civ3::engine::flc_open, flc_open);
CIV3_NATIVE(thiscall, civ3::engine::flc_decode_frame, flc_decode_frame);
CIV3_NATIVE(thiscall, civ3::engine::flc_chunk, flc_chunk);
CIV3_NATIVE(thiscall, civ3::engine::flc_color, flc_color);
CIV3_NATIVE(thiscall, civ3::engine::flc_delta_flc, flc_delta_flc);
CIV3_NATIVE(thiscall, civ3::engine::flc_byte_run, flc_byte_run);
CIV3_NATIVE(thiscall, civ3::engine::flc_fli_copy, flc_fli_copy);
CIV3_NATIVE(thiscall, civ3::engine::flc_load, flc_load);
