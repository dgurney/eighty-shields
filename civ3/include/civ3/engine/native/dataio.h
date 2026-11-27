#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/guest/native.h"

#include <optional>

namespace civ3::engine {

civ3::DataIO dataio_construct(rc::Cpu& c, civ3::DataIO io);
uint32_t dataio_write(rc::Cpu& c, civ3::DataIO io, gaddr<void> bytes);
std::optional<uint32_t> dataio_payload_size(rc::Cpu& c, DataIO io, const Bytes& record);
uint32_t dataio_read(rc::Cpu& c, civ3::DataIO io, gaddr<void> bytes);

DataIO dataio_assign(rc::Cpu& c, DataIO io, DataIO other);
void dataio_destruct(rc::Cpu& c, DataIO io);
uint32_t dataio_serialize(rc::Cpu& c, DataIO io, bool write, gaddr<void> bytes);
uint32_t dataio_fail(rc::Cpu& c, DataIO io, uint32_t has_code, uint32_t code);
uint32_t dataio_record_size(rc::Cpu& c, DataIO io);
uint32_t dataio_size(rc::Cpu& c, DataIO io);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::dataio_construct, dataio_construct);
CIV3_NATIVE(thiscall, civ3::engine::dataio_write, dataio_write);
CIV3_NATIVE(thiscall, civ3::engine::dataio_read, dataio_read);
CIV3_NATIVE(thiscall, civ3::engine::dataio_assign, dataio_assign);
CIV3_NATIVE(thiscall, civ3::engine::dataio_destruct, dataio_destruct);
CIV3_NATIVE(thiscall, civ3::engine::dataio_serialize, dataio_serialize);
CIV3_NATIVE(thiscall, civ3::engine::dataio_fail, dataio_fail);
CIV3_NATIVE(thiscall, civ3::engine::dataio_record_size, dataio_record_size);
CIV3_NATIVE(thiscall, civ3::engine::dataio_size, dataio_size);
