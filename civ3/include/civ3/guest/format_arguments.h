// MSVC 6 runtime formats consume integer arguments in 32-bit words. A
// string argument keeps its host pointer even on a 64-bit build.
#pragma once

#include "civ3/guest/bytes.h"

#include <algorithm>
#include <span>

namespace civ3::crt {

struct FormatArgument {
	uint32_t word{};
	const void* pointer{};
	bool writable{};

	template <class T> requires(std::is_integral_v<T> || std::is_enum_v<T>)
	FormatArgument(T value) : word(static_cast<uint32_t>(value)) {}
	template <class T> FormatArgument(Field<T> value) : FormatArgument(value.get()) {}
	explicit FormatArgument(const void* address, bool can_write = false) : pointer(address), writable(can_write) {}
};

template <class T> FormatArgument format_argument(const rc::Cpu&, T value) { return FormatArgument(value); }
template <class T> FormatArgument format_argument(const rc::Cpu& c, gaddr<T> pointer) {
	return FormatArgument(Bytes(c, pointer).host(), !std::is_const_v<T>);
}

class FormatArguments {
public:
	explicit FormatArguments(std::span<const FormatArgument> args) : args_(args) {}
	// The original fprintf(stream, line) has no supplied arguments. Its
	// format and the words following it are in the same caller buffer.
	explicit FormatArguments(std::span<const uint8_t> line) : line_(line) {}

	uint32_t integer() {
		if (!line_.empty()) {
			uint32_t value = 0;
			const size_t bytes = std::min(line_.size(), sizeof(value));
			std::memcpy(&value, line_.data(), bytes);
			line_ = line_.subspan(bytes);
			return value;
		}
		const auto value = next();
		return value.pointer ? static_cast<uint32_t>(reinterpret_cast<uintptr_t>(value.pointer)) : value.word;
	}
	uint64_t wide_integer() {
		const uint32_t low = integer();
		return low | (uint64_t{integer()} << 32);
	}
	void* pointer() {
		if (!line_.empty()) {
			integer();
			return nullptr;
		}
		return const_cast<void*>(next().pointer);
	}
	void* destination() {
		const auto value = next();
		return value.writable ? const_cast<void*>(value.pointer) : nullptr;
	}
	uintptr_t address() {
		if (!line_.empty()) return integer();
		const auto value = next();
		return value.pointer ? reinterpret_cast<uintptr_t>(value.pointer) : value.word;
	}

private:
	FormatArgument next() {
		if (args_.empty()) return FormatArgument(0);
		const auto value = args_.front();
		args_ = args_.subspan(1);
		return value;
	}
	std::span<const FormatArgument> args_;
	std::span<const uint8_t> line_;
};

uint32_t format_list(rc::Cpu& c, uint32_t depth, gaddr<char> buffer, uint32_t count,
                     gaddr<const char> format, FormatArguments args);

} // namespace civ3::crt
