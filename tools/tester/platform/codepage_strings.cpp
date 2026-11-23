#include "platform/cp1252.h"
#include "civ3/guest/override.h"

namespace platform::cp1252 {
void widen(rc::Cpu& c, uint32_t src, uint32_t dst, int32_t count) {
	const uint32_t n = static_cast<uint32_t>(count);
	civ3::platform_import(c, civ3::imports::MultiByteToWideChar, {1252, 0, src, n, dst, n});
}

void narrow(rc::Cpu& c, uint32_t src, uint32_t dst, int32_t count) {
	const uint32_t n = static_cast<uint32_t>(count);
	civ3::platform_import(c, civ3::imports::WideCharToMultiByte, {1252, 0, src, n, dst, n, 0, 0});
}

void byte_types(rc::Cpu& c, uint32_t src, uint32_t dst, int32_t count, bool classify) {
	const uint32_t n = static_cast<uint32_t>(count);
	civ3::platform_import(c, civ3::imports::GetStringTypeA, {0, classify ? 1u : 0u, src, n, dst});
}

void wide_types(rc::Cpu& c, uint32_t src, uint32_t dst, int32_t count, bool classify) {
	const uint32_t n = static_cast<uint32_t>(count);
	civ3::platform_import(c, civ3::imports::GetStringTypeW, {classify ? 1u : 0u, src, n, dst});
}

void map_bytes(rc::Cpu& c, uint32_t src, uint32_t dst, int32_t count, bool upper, bool lower) {
	const uint32_t n = static_cast<uint32_t>(count);
	const uint32_t flags = (upper ? 0x200u : 0u) | (lower ? 0x100u : 0u);
	civ3::platform_import(c, civ3::imports::LCMapStringA, {0, flags, src, n, dst, n});
}

void map_wide(rc::Cpu& c, uint32_t src, uint32_t dst, int32_t count, bool upper, bool lower) {
	const uint32_t n = static_cast<uint32_t>(count);
	const uint32_t flags = (upper ? 0x200u : 0u) | (lower ? 0x100u : 0u);
	civ3::platform_import(c, civ3::imports::LCMapStringW, {0, flags, src, n, dst, n});
}

int compare_bytes(rc::Cpu& c, uint32_t first, int32_t n1, uint32_t second, int32_t n2, bool fold) {
	const uint32_t result = civ3::platform_import(c, civ3::imports::CompareStringA,
	    {0, fold ? 1u : 0u, first, static_cast<uint32_t>(n1), second, static_cast<uint32_t>(n2)});
	return static_cast<int>(result) - 2;
}

int compare_wide(rc::Cpu& c, uint32_t first, int32_t n1, uint32_t second, int32_t n2, bool fold) {
	const uint32_t result = civ3::platform_import(c, civ3::imports::CompareStringW,
	    {0, fold ? 1u : 0u, first, static_cast<uint32_t>(n1), second, static_cast<uint32_t>(n2)});
	return static_cast<int>(result) - 2;
}

uint32_t copy_bounded(rc::Cpu& c, uint32_t dst, uint32_t src, uint32_t capacity) {
	return civ3::platform_import(c, civ3::imports::lstrcpynA, {dst, src, capacity});
}
uint32_t uppercase(rc::Cpu& c, uint32_t address) {
	return civ3::platform_import(c, civ3::imports::CharUpperA, {address});
}
} // namespace platform::cp1252
