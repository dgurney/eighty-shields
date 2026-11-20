// Native allocations and recompiled Heap* calls must share ownership and
// size information across the platform boundary.
#include "guest_api.h"
#include "platform/host/autotest.h"
#include "platform/heap.h"

#include <cstdlib>
#include <cstring>

int main() {
	rc::memory_init();
	rc::attach_thread(0x10000, "main");
	rc::Cpu& c = rc::current_thread()->cpu;
	const uint32_t heap = platform::heap::create();
	const uint32_t a = platform::heap::allocate(c, heap, 31, true);
	CHECK(a != 0);
	const platform::host::autotest::Allocation first = platform::host::autotest::allocation_at(a + 7);
	CHECK(first.address == a && first.size == 31 && first.generation != 0);
	CHECK(platform::host::autotest::allocation_alive(first, a + 7, 24));
	CHECK(!platform::host::autotest::allocation_alive(first, a + 7, 25));
	CHECK(api("HeapSize", {heap, 0, a}) == 31);
	for (uint32_t i = 0; i < 31; ++i) CHECK(rc::rd8(c.mem, a + i) == 0);
	std::memset(c.mem + a, 0xa5, 31);
	const uint32_t b = api("HeapReAlloc", {heap, 8, a, 101});
	CHECK(b != 0);
	for (uint32_t i = 0; i < 101; ++i) CHECK(rc::rd8(c.mem, b + i) == (i < 31 ? 0xa5 : 0));
	CHECK(platform::heap::release(heap, b));
	CHECK(!platform::host::autotest::allocation_alive(first, a, 1));

	const uint32_t d = api("HeapAlloc", {heap, 0, 64});
	CHECK(d != 0);
	const platform::host::autotest::Allocation before_shrink = platform::host::autotest::allocation_at(d);
	std::memset(c.mem + d, 0x5a, 64);
	const uint32_t e = platform::heap::reallocate(c, heap, d, 17);
	CHECK(e == d);
	const platform::host::autotest::Allocation shrinking = platform::host::autotest::allocation_at(e);
	CHECK(shrinking.size == 17);
	CHECK(shrinking.generation == before_shrink.generation);
	CHECK(platform::host::autotest::allocation_alive(before_shrink, e, 17));
	CHECK(!platform::host::autotest::allocation_alive(before_shrink, e, 18));
	CHECK(platform::host::autotest::allocation_alive(shrinking, e, 17));
	CHECK(!platform::host::autotest::allocation_alive(shrinking, e, 18));
	CHECK(api("HeapSize", {heap, 0, e}) == 17);
	CHECK(platform::heap::reallocate(c, heap, e, 0xffffffffu) == 0);
	CHECK(api("HeapSize", {heap, 0, e}) == 17);
	for (uint32_t i = 0; i < 17; ++i) CHECK(rc::rd8(c.mem, e + i) == 0x5a);
	CHECK(api("HeapFree", {heap, 0, e}) == 1);
	CHECK(!platform::host::autotest::allocation_alive(shrinking, e, 1));
	const uint32_t reused = platform::heap::allocate(c, heap, 64);
	CHECK(reused == d);
	const platform::host::autotest::Allocation replacement = platform::host::autotest::allocation_at(reused);
	CHECK(replacement.generation != shrinking.generation);
	CHECK(!platform::host::autotest::allocation_alive(shrinking, reused, 1));
	CHECK(platform::host::autotest::allocation_alive(replacement, reused, 64));
	CHECK(platform::heap::allocate(c, heap, 0xffffffffu) == 0);
	CHECK(platform::heap::release(heap, 0));
	CHECK(api("HeapDestroy", {heap}) == 1);
	CHECK(!platform::host::autotest::allocation_alive(replacement, reused, 1));
	return g_fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
