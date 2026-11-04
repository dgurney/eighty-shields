#pragma once

#include <charconv>
#include <cstdint>
#include <string>

namespace difftest {

class Wire {
	std::string buffer;
public:
	Wire() { buffer.reserve(65536); }
	void text(const char* p, size_t n) { buffer.append(p, n); }
	void hex(uint64_t value) {
		char digits[16];
		const auto result = std::to_chars(digits, digits + sizeof digits, value, 16);
		buffer.append(digits, result.ptr);
	}
	void byte(char value) { buffer.push_back(value); }
	size_t size() const { return buffer.size(); }
	const char* data() const { return buffer.data(); }
	void clear() { buffer.clear(); }
};

}
