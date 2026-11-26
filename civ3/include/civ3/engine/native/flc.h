#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t flc_delta_fli(rc::Cpu& c, civ3::Flc unused_self, FlcChunk unused_arg_0, civ3::FlcPlayer unused_arg_1, civ3::Sprite unused_arg_2);
civ3::Flc flc_construct(rc::Cpu& c, civ3::Flc flc);
void flc_close(rc::Cpu& c, civ3::Flc flc);
void flc_destruct(rc::Cpu& c, civ3::FlcPlayer player);
Sprite flc_next_frame(rc::Cpu& c, civ3::Flc flc, civ3::FlcPlayer player, civ3::Sprite target);
uint32_t flc_black(rc::Cpu& c, civ3::Flc unused_self, FlcChunk unused_arg_0, civ3::FlcPlayer unused_arg_1, const civ3::Sprite target);

FlcPlayer flc_delete(rc::Cpu& c, civ3::FlcPlayer self, uint32_t flags);
uint32_t flc_index(rc::Cpu& c, civ3::Flc flc, uint32_t direction_count, uint32_t frame_count);
uint32_t flc_open(rc::Cpu& c, civ3::Flc flc, gaddr<const char> source, uint32_t open_flags, Palette palette, uint32_t palette_mode);
Sprite flc_decode_frame(rc::Cpu& c, civ3::Flc flc, uint32_t direction_index, uint32_t frame_index, civ3::FlcPlayer player, civ3::Sprite target);
uint32_t flc_chunk(rc::Cpu& c, civ3::Flc flc, FlcChunk chunk, civ3::FlcPlayer player, civ3::Sprite target);
uint32_t flc_color(rc::Cpu& c, civ3::Flc flc, FlcChunk chunk);
uint32_t flc_delta_flc(rc::Cpu& c, civ3::Flc flc, FlcChunk chunk, civ3::FlcPlayer unused_arg_1, civ3::Sprite target);
uint32_t flc_byte_run(rc::Cpu& c, civ3::Flc flc, FlcChunk chunk, civ3::FlcPlayer unused_arg_1, civ3::Sprite target);
uint32_t flc_fli_copy(rc::Cpu& c, civ3::Flc unused_self, FlcChunk chunk, civ3::FlcPlayer unused_arg_1, civ3::Sprite target);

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
