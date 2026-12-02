#include "check.h"
#include "platform/heap.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <limits>

#if defined(__clang__)
#if __has_feature(memory_sanitizer)
#include <sanitizer/msan_interface.h>
#endif
#endif

static bool new_bytes_are_zero(uint8_t* bytes, size_t count) {
#if defined(__clang__)
#if __has_feature(memory_sanitizer)
	for (size_t i = 0; i < count; ++i) CHECK(__msan_test_shadow(bytes + i, 1) == 0);
	__msan_unpoison(bytes, count);
#endif
#endif
	return std::all_of(bytes, bytes + count, [](uint8_t v) { return !v; });
}

int main(int argc, char**) {
	using namespace platform::heap;
	if (argc == 2) {
		void* block = allocate(31);
		if (!block) return EXIT_FAILURE;
		release(block);
		release(block);
		return EXIT_SUCCESS;
	}
	release(nullptr);
	auto* block = static_cast<uint8_t*>(allocate(31));
	if (!block) return EXIT_FAILURE;
	CHECK(available(block) == 31);
	CHECK(new_bytes_are_zero(block, 31));
	std::fill_n(block, 31, 0xa5);
	auto* grown = static_cast<uint8_t*>(reallocate(block, 101));
	if (!grown) return EXIT_FAILURE;
	CHECK(available(grown) == 101);
	CHECK(std::all_of(grown, grown + 31, [](uint8_t v) { return v == 0xa5; }));
	CHECK(new_bytes_are_zero(grown + 31, 70));
	auto* shrunk = static_cast<uint8_t*>(reallocate(grown, 17));
	if (!shrunk) return EXIT_FAILURE;
	CHECK(!reallocate(shrunk, std::numeric_limits<size_t>::max()));
	CHECK(available(shrunk) == 17);
	CHECK(std::all_of(shrunk, shrunk + 17, [](uint8_t v) { return v == 0xa5; }));
	release(shrunk);
	block = static_cast<uint8_t*>(allocate(0));
	CHECK(block != nullptr);
	release(block);
	return g_fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
