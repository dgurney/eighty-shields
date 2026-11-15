// Host static cleanup must preserve reverse registration order, including
// a destructor registering another destructor while exit is in progress.
#include "check.h"
#include "platform/lifetime.h"
#include "rc/runtime.h"

#include <cstdlib>
#include <vector>

namespace {

std::vector<int> destroyed;
uint32_t third;

void first(rc::Cpu& c) {
	destroyed.push_back(1);
	c.esp += 4;
}

void second(rc::Cpu& c) {
	destroyed.push_back(2);
	CHECK(platform::lifetime::on_exit(third) == 0);
	c.esp += 4;
}

void added(rc::Cpu& c) {
	destroyed.push_back(3);
	c.esp += 4;
}

void check() {
	CHECK((destroyed == std::vector<int>{2, 3, 1}));
	if (g_fail) std::abort();
}

} // namespace

int main() {
	rc::memory_init();
	rc::attach_thread(0x10000, "main");
	platform::lifetime::start();
	CHECK(std::atexit(check) == 0);
	third = rc::make_thunk(added, "added destructor");
	CHECK(platform::lifetime::on_exit(rc::make_thunk(first, "first destructor")) == 0);
	CHECK(platform::lifetime::on_exit(rc::make_thunk(second, "second destructor")) == 0);
	platform::lifetime::exit(0);
}
