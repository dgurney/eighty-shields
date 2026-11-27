#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/guest/native.h"

#include <optional>

namespace civ3::engine {

civ3::DataIO dataio_construct(civ3::DataIO io);
uint32_t dataio_write(civ3::DataIO io, gaddr<void> bytes);
std::optional<uint32_t> dataio_payload_size(DataIO io, const Bytes& record);
uint32_t dataio_read(civ3::DataIO io, gaddr<void> bytes);

DataIO dataio_assign(DataIO io, DataIO other);
void dataio_destruct(DataIO io);
uint32_t dataio_serialize(DataIO io, bool write, gaddr<void> bytes);
uint32_t dataio_fail(DataIO io, uint32_t has_code, uint32_t code);
uint32_t dataio_record_size(DataIO io);
uint32_t dataio_size(DataIO io);

} // namespace civ3::engine

