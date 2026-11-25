// Harness for reference-free rule-logic unit tests (#460).
//
// Test sources (civ3/test/rules/*_test.cpp) include this header and the game's
// typed views and native declarations. They contain no `rc::` names and no
// guest addresses (enforced by ctest's guest_boundary), so the same test code
// compiles and runs on the guest build, the reference recording build
// (rule_tests_reference), and the native branch (#443).
#pragma once

#include "civ3/guest/override.h"
#include "civ3/guest/scratch.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace civ3::rule_test {

// Execution context passed to typed views, global accessors, and civ3::direct.
// Defined by civ3/include/civ3/guest/scratch.h so this header stays unchanged
// on the native branch (#443).
using Context = civ3::Context;

// Scenario loads can reuse the previous default rules (0x0059ab50).
// Restore temporary BIQ changes before the next fixture loads.
template <class T> class RuleEdits {
public:
	RuleEdits() = default;
	RuleEdits(const RuleEdits&) = delete;
	RuleEdits& operator=(const RuleEdits&) = delete;

	~RuleEdits() {
		for (auto edit = saved_.rbegin(); edit != saved_.rend(); ++edit)
			edit->first.set(edit->second);
	}
	void set(Field<T> field, T value) {
		saved_.emplace_back(field, field.get());
		field.set(value);
	}

private:
	std::vector<std::pair<Field<T>, T>> saved_;
};

// Plain-text key=value output builder for a single test case.
class Record {
public:
	Record& add(std::string_view key, int32_t value) { return append(key, std::to_string(value)); }
	Record& add(std::string_view key, uint32_t value) { return append(key, std::to_string(value)); }
	Record& add(std::string_view key, int64_t value) { return append(key, std::to_string(value)); }
	Record& add(std::string_view key, uint64_t value) { return append(key, std::to_string(value)); }
	Record& add(std::string_view key, int16_t value) { return append(key, std::to_string(value)); }
	Record& add(std::string_view key, uint16_t value) { return append(key, std::to_string(value)); }
	Record& add(std::string_view key, int8_t value) { return append(key, std::to_string(static_cast<int32_t>(value))); }
	Record& add(std::string_view key, uint8_t value) { return append(key, std::to_string(static_cast<uint32_t>(value))); }
	Record& add(std::string_view key, bool value) { return append(key, value ? "true" : "false"); }
	Record& add(std::string_view key, std::string_view value) { return append(key, value); }
	Record& add(std::string_view key, const char* value) { return append(key, value ? std::string_view(value) : std::string_view("<null>")); }

	Record& hex(std::string_view key, uint32_t value) {
		char buf[16];
		std::snprintf(buf, sizeof(buf), "0x%08x", value);
		return append(key, buf);
	}

	const std::string& text() const { return text_; }

private:
	Record& append(std::string_view key, std::string_view val) {
		if (!text_.empty()) text_ += ' ';
		text_ += key;
		text_ += '=';
		text_ += val;
		return *this;
	}

	std::string text_;
};

class Harness {
public:
	virtual ~Harness() = default;

	virtual Context& ctx() = 0;

	// Loads a committed save (path relative to repository root, e.g.
	// "saves/huns_fall_of_rome_battles.SAV") into a fresh game state.
	virtual void load_save(std::string_view repo_relative_path) = 0;

	// Sets and reads the game's PRNG state (Game::random) and the CRT's
	// rand() state so every test fixes random seeds and checks draw order.
	virtual void set_game_rng(uint32_t seed) = 0;
	virtual uint32_t game_rng() = 0;
	virtual void set_crt_rng(uint32_t seed) = 0;
	virtual uint32_t crt_rng() = 0;

	// Queues input steps (platform/src/autotest.cpp's syntax, untimed, e.g.
	// "key RETURN" or "click 512 400; wait idle; key ESCAPE") that the game's
	// message pump runs in order once the game next waits for input. A case queues what the player would do before
	// calling a function that runs a modal loop, which returns once the
	// input ends it, as it would in play.
	virtual void queue_input(std::string_view steps) = 0;

	// Fails the current test immediately if `condition` is false.
	virtual void require(bool condition, std::string_view detail) = 0;

	// Records (in rule_tests_reference --record) or checks (in rule_tests)
	// one case's outputs for the test's registered function and address.
	virtual void check(std::string_view case_name, const Record& rec) = 0;
	virtual void check(std::string_view fn_name, std::string_view orig_addr, std::string_view case_name,
	                   const Record& rec) = 0;
};

struct TestEntry {
	const char* group;
	const char* fn_name;
	const char* orig_addr;
	void (*run)(Harness&);
};

void register_test(TestEntry entry);

struct Registrar {
	explicit Registrar(TestEntry entry) { register_test(entry); }
};

} // namespace civ3::rule_test

#define CIV3_RULE_TEST_CAT2(a, b) a##b
#define CIV3_RULE_TEST_CAT(a, b) CIV3_RULE_TEST_CAT2(a, b)
#define CIV3_RULE_TEST(group, fn_name, orig_addr, func)                                                      \
	static const ::civ3::rule_test::Registrar CIV3_RULE_TEST_CAT(civ3_rule_test_reg_, __LINE__){             \
		{group, fn_name, orig_addr, func}                                                                    \
	}
