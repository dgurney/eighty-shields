// Checks platform::version::commit_hash and title_suffix in normal and
// deterministic modes. Run with `ctest --test-dir build`.

#include "platform/clock.h"
#include "platform/version.h"

#include <cstdio>
#include <string>
#include <string_view>

static int g_fail = 0;
#define CHECK(cond)                                                        \
	do {                                                                   \
		if (!(cond)) {                                                     \
			++g_fail;                                                      \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
		}                                                                  \
	} while (0)

static bool is_hex(std::string_view s) {
	if (s.empty()) return false;
	for (const char c : s) {
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
	}
	return true;
}

int main() {
	const std::string_view hash = platform::version::commit_hash();
	CHECK(hash == "unknown" || is_hex(hash));

	const std::string_view suffix = platform::version::title_suffix();
	if (platform::clock::deterministic()) {
		CHECK(suffix.empty());
	} else {
		const std::string expected = " (remaster " + std::string(hash) + ")";
		CHECK(suffix == expected);
	}
	return g_fail ? 1 : 0;
}
