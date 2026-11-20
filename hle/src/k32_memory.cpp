#include "hle/hle.h"
#include "platform/heap.h"

#include <mutex>

namespace hle {

HLE_API("kernel32", HeapCreate, 3) { return platform::heap::create(); }
HLE_API("kernel32", HeapDestroy, 1) { return destroy_heap(A(0)); }

HLE_API("kernel32", HeapAlloc, 3) {
	return platform::heap::allocate(c, A(0), A(2), A(1) & 8u);
}

HLE_API("kernel32", HeapFree, 3) {
	const bool ok = platform::heap::release(A(0), A(2));
	if (!ok) RC_WARN("HeapFree(%08x, %08x): not a block of this heap", A(0), A(2));
	return ok;
}

HLE_API("kernel32", HeapSize, 3) { return heap_block_size(A(0), A(2)); }

HLE_API("kernel32", HeapReAlloc, 4) {
	return platform::heap::reallocate(c, A(0), A(2), A(3), A(1));
}

HLE_API("kernel32", HeapValidate, 3) { return 1; }

// -------------------------------------------------------- virtual memory

constexpr uint32_t MEM_COMMIT = 0x1000, MEM_RESERVE = 0x2000, MEM_DECOMMIT = 0x4000, MEM_RELEASE = 0x8000;

HLE_API("kernel32", VirtualAlloc, 4) {
	uint32_t addr = A(0);
	const uint32_t size = A(1), type = A(2);
	if (!size) {
		set_last_error(ERROR_INVALID_PARAMETER);
		return 0;
	}
	if (type & MEM_RESERVE || !addr) {
		addr = rc::vm_reserve(addr, size, "VirtualAlloc");
		if (!addr) {
			set_last_error(ERROR_NOT_ENOUGH_MEMORY);
			return 0;
		}
	}
	if (type & MEM_COMMIT) {
		rc::VmRegion r;
		if (!rc::vm_query(addr, &r) || uint64_t{addr} + size > uint64_t{r.base} + r.size) {
			set_last_error(ERROR_INVALID_PARAMETER);
			return 0;
		}
		rc::vm_commit(addr, size); // freshly committed pages read as zero
		track(addr, size, rd32(c.esp), "VirtualAlloc");
	}
	return addr;
}

HLE_API("kernel32", VirtualFree, 3) {
	const uint32_t addr = A(0), size = A(1), type = A(2);
	if (type & MEM_RELEASE) {
		rc::VmRegion r;
		const bool found = !size && rc::vm_query(addr, &r);
		if (size || !rc::vm_release(addr)) {
			set_last_error(ERROR_INVALID_PARAMETER);
			return 0;
		}
		if (found) untrack_region(r.base, r.size);
		return 1;
	}
	if (type & MEM_DECOMMIT) {
		rc::VmRegion r;
		if (!rc::vm_query(addr, &r)) {
			set_last_error(ERROR_INVALID_PARAMETER);
			return 0;
		}
		// Size 0 at a region's base means the whole region.
		rc::vm_decommit(addr, size ? size : (addr == r.base ? r.size : 0));
		return 1;
	}
	set_last_error(ERROR_INVALID_PARAMETER);
	return 0;
}

// --------------------------------------------------------- global memory

// A block's bytes are zeros whether or not GMEM_ZEROINIT asks for them: what
// Windows leaves in a block it does not zero is its heap's leftovers, which
// are the platform's to choose, not the game's. Here they would be those of
// the HLE's own allocations, which differ with what the hand-written code
// asks of the HLE. The exe's one GlobalAlloc (0x00624c42, its edit field's
// copy) leaves the block's last byte, the selection's NUL, unset, which the
// clipboard takes as a character where it is not 0 (docs/re/departures.md,
// "The clipboard's copy past its selection"); jgl.dll imports none.
HLE_API("kernel32", GlobalAlloc, 2) {
	const uint32_t a = galloc(std::max<uint32_t>(A(1), 1), true);
	track(a, std::max<uint32_t>(A(1), 1), rd32(c.esp), "GlobalAlloc");
	return a;
}
HLE_API("kernel32", GlobalLock, 1) { return A(0); }
HLE_API("kernel32", GlobalUnlock, 1) { return 1; }

// ------------------------------------------------------------------- TLS
//
// TlsGetValue slots live in the TEB at 0xE10, as on Windows.

namespace {
std::mutex g_tls_lock;
uint64_t g_tls_used = 0;
constexpr uint32_t kTlsSlots = 64;
uint32_t tls_array() { return rc::current_thread()->teb + 0xE10; }
} // namespace

HLE_API("kernel32", TlsAlloc, 0) {
	std::lock_guard lk(g_tls_lock);
	for (uint32_t i = 0; i < kTlsSlots; ++i) {
		if (!(g_tls_used & (1ull << i))) {
			g_tls_used |= 1ull << i;
			return i;
		}
	}
	return 0xFFFFFFFF;
}

HLE_API("kernel32", TlsFree, 1) {
	std::lock_guard lk(g_tls_lock);
	if (A(0) >= kTlsSlots) return 0;
	g_tls_used &= ~(1ull << A(0));
	return 1;
}

HLE_API("kernel32", TlsGetValue, 1) {
	if (A(0) >= kTlsSlots) return 0;
	set_last_error(ERROR_SUCCESS);
	return rd32(tls_array() + 4 * A(0));
}

HLE_API("kernel32", TlsSetValue, 2) {
	if (A(0) >= kTlsSlots) return 0;
	wr32(tls_array() + 4 * A(0), A(1));
	return 1;
}

} // namespace hle
