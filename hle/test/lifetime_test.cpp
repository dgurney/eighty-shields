// Host static cleanup must preserve reverse registration order, including
// a destructor registering another destructor while exit is in progress.
#include "check.h"
#include "platform/lifetime.h"
#include "rc/runtime.h"

#include <cstdlib>
#include <vector>

namespace {

std::vector<int> destroyed;
void added(rc::Cpu&);

void first(rc::Cpu&) {
	destroyed.push_back(1);
}

void second(rc::Cpu&) {
	destroyed.push_back(2);
	CHECK(platform::lifetime::on_exit(added) == 0);
}

void added(rc::Cpu&) {
	destroyed.push_back(3);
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
	CHECK(platform::lifetime::on_exit(first) == 0);
	CHECK(platform::lifetime::on_exit(second) == 0);
	platform::lifetime::exit(0);
}
