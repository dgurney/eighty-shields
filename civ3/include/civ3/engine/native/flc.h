#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t flc_delta_fli(civ3::Flc unused_self, FlcChunk unused_arg_0, civ3::FlcPlayer unused_arg_1, civ3::Sprite unused_arg_2);
civ3::Flc flc_construct(civ3::Flc flc);
void flc_close(civ3::Flc flc);
void flc_destruct(civ3::FlcPlayer player);
Sprite flc_next_frame(civ3::Flc flc, civ3::FlcPlayer player, civ3::Sprite target);
uint32_t flc_black(civ3::Flc unused_self, FlcChunk unused_arg_0, civ3::FlcPlayer unused_arg_1, const civ3::Sprite target);

FlcPlayer flc_delete(civ3::FlcPlayer self, uint32_t flags);
uint32_t flc_index(civ3::Flc flc, uint32_t direction_count, uint32_t frame_count);
uint32_t flc_open(civ3::Flc flc, gaddr<const char> source, uint32_t open_flags, Palette palette, uint32_t palette_mode);
Sprite flc_decode_frame(civ3::Flc flc, uint32_t direction_index, uint32_t frame_index, civ3::FlcPlayer player, civ3::Sprite target);
uint32_t flc_chunk(civ3::Flc flc, FlcChunk chunk, civ3::FlcPlayer player, civ3::Sprite target);
uint32_t flc_color(civ3::Flc flc, FlcChunk chunk);
uint32_t flc_delta_flc(civ3::Flc flc, FlcChunk chunk, civ3::FlcPlayer unused_arg_1, civ3::Sprite target);
uint32_t flc_byte_run(civ3::Flc flc, FlcChunk chunk, civ3::FlcPlayer unused_arg_1, civ3::Sprite target);
uint32_t flc_fli_copy(civ3::Flc unused_self, FlcChunk chunk, civ3::FlcPlayer unused_arg_1, civ3::Sprite target);

uint32_t flc_load(civ3::Flc flc, uint32_t flags);

} // namespace civ3::engine

