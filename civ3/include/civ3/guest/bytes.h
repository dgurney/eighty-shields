// Guest bytes that no view's field describes (#454): a buffer a caller
// passes, a record's bytes behind a pointer, a C string, known by an address
// and at most a size the code computes. Bytes reads and writes them through
// the views' proxies and the helpers that tell the stack and heap audits of
// their writes (guest_copy and the others, civ3/guest/hand_written.h), so
// that hand-written code needs neither civ3::ptr nor raw accessors:
//
//   const Bytes out(c, bytes);                // a gaddr<uint8_t> parameter
//   out.at<uint32_t>(0) = h.io().fourcc();
//   out.at<int32_t>(4) = h.turn_count();
//   if (Bytes(self.text()).str().size() > n) ...
//
// On the native build (#443) it becomes a host pointer with the same
// operations.
#pragma once

#include "civ3/guest/frame.h"
#include "civ3/guest/view.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <type_traits>

namespace civ3 {

struct Bytes {
	template <class V> Bytes(const rc::Cpu& c, gaddr<V> p) : mem(c.mem), addr(detail::Backing::addr(p)) {}
	// No bytes, as a null char pointer.
	Bytes(const rc::Cpu& c, std::nullptr_t) : mem(c.mem), addr(0) {}
	// What a pointer field points to.
	template <class V>
	explicit Bytes(const Ptr<V>& p) : mem(detail::Backing::mem(p)), addr(detail::Backing::addr(p.get())) {}

	explicit operator bool() const { return addr != 0; }
	Bytes operator+(uint32_t n) const { return {mem, addr + n}; }
	Bytes operator-(uint32_t n) const { return {mem, addr - n}; }
	// The bytes between two places, as the difference of two char pointers.
	uint32_t operator-(const Bytes& o) const { return addr - o.addr; }
	friend bool operator==(const Bytes& a, const Bytes& b) { return a.addr == b.addr; }
	friend auto operator<=>(const Bytes& a, const Bytes& b) { return a.addr <=> b.addr; }
	// The address, to pass on to a function that takes a guest pointer.
	template <class V = void> gaddr<V> ptr() const { return detail::Backing::word<gaddr<V>>(addr); }

	// The T at byte `at`: a view, a scalar's Local or another layout type's
	// proxy (civ3::Frame::local's). For a byte format (a record, a packet,
	// a buffer's text), not for a structure, which has a view whose fields
	// name its offsets.
	template <class T> auto at(uint32_t off) const { return detail::place<T>(mem, addr + off); }

	// The C string here, to its NUL.
	std::string_view str() const {
		const char* p = reinterpret_cast<const char*>(mem + addr);
		return {p, std::strlen(p)};
	}

	// memmove of n bytes from host memory or from other guest bytes, and
	// memset, as the audits are told of them.
	void copy(const void* src, size_t n) const { guest_copy(mem, addr, src, n); }
	void copy(const Bytes& src, size_t n) const { guest_copy(mem, addr, src.mem + src.addr, n); }
	// Exchange two elements of a byte array, as the CRT's sort swaps them.
	void swap(const Bytes& other, uint32_t size) const {
		if (mem == other.mem && addr == other.addr) return;
		std::swap_ranges(mem + addr, mem + addr + size, other.mem + other.addr);
		RC_AUDIT_WRITE(addr, size);
		RC_AUDIT_WRITE(other.addr, size);
	}
	void fill(int byte, size_t n) const { guest_fill(mem, addr, byte, n); }
	void mark_written(uint32_t size) const { RC_AUDIT_WRITE(addr, size); }
	// strcpy and strcat of a host string or of a guest one (guest_strcpy's
	// and guest_strcat's).
	void strcpy(const char* s) const { copy(s, std::strlen(s) + 1); }
	void strcpy(const Bytes& src) const { copy(src, src.str().size() + 1); }
	void strcat(const char* s) const { (*this + static_cast<uint32_t>(str().size())).strcpy(s); }
	void strcat(const Bytes& src) const { (*this + static_cast<uint32_t>(str().size())).strcpy(src); }
	// n bytes from src, forwards and a dword at a time, as the compiler's
	// inlined `rep movsd` and `rep movsb` (civ3::copy_forward): a destination
	// above an overlapping source reads what the copy wrote.
	void copy_forward(rc::Cpu& c, const Bytes& src, uint32_t n) const { ::civ3::copy_forward(c, addr, src.addr, n); }

	// An original rep movsd with a count of dwords. Keep the count separate
	// from byte offsets so it retains all 32 bits. Overlapping copies and
	// copies that cross the address boundary read and write one dword at a time.
	void copy_dwords_forward(rc::Cpu& c, const Bytes& src, uint32_t count) const {
		uint32_t unused = 0, from = src.addr, to = addr;
		rc::rep_movs<uint32_t>(c, c.mem, unused, count, from, to);
	}

	// For a host routine that consumes a contiguous byte range. Its caller
	// must establish that the range fits and use audited accesses in audit builds.
	uint8_t* contiguous_data() const { return mem + addr; }
	// A host pointer to the bytes, for the platform's host-side readers and
	// for a log's %p.
	const void* host() const { return mem + addr; }

	bool fits(uint64_t size) const { return size <= (uint64_t{1} << 32) - addr; }
	bool disjoint(const Bytes& other, uint64_t size) const {
		return fits(size) && other.fits(size) &&
		       (uint64_t{addr} + size <= other.addr || uint64_t{other.addr} + size <= addr);
	}

	// The original fills rows with rep stos, sometimes between cld and a
	// restoration of the flags. Return the position after the final element.
	template <class T>
	Bytes repeat(rc::Cpu& c, uint32_t value, uint32_t count, bool forward = false) const {
		const uint32_t direction = c.df;
		if (forward) c.df = 0;
		uint32_t next = addr, unused_source = 0;
		rc::rep_stos<T>(c, mem, value, count, unused_source, next);
		c.df = direction;
		return {mem, next};
	}

private:
	friend struct detail::Backing;
	Bytes(uint8_t* m, uint32_t a) : mem(m), addr(a) {}
	uint8_t* mem;
	uint32_t addr;
};

// The bytes of a structure or field in place (a view or a proxy), as a cast
// of its pointer to char*.
template <class X> Bytes bytes_of(const X& x) {
	return detail::Backing::place<Bytes>(detail::Backing::mem(x), detail::Backing::addr(x));
}

// What a guest pointer points to, as *p: a view, a scalar's Local or another
// layout type's proxy, read-only or not as the code uses it.
template <class T> auto deref(const rc::Cpu& c, gaddr<T> p) {
	return detail::place<std::remove_const_t<T>>(c.mem, detail::Backing::addr(p));
}

// A dynamically sized array at p. Its owning record or algorithm has the count.
template <class T> auto elements(const rc::Cpu& c, gaddr<T> p) {
	using E = std::remove_const_t<T>;
	using P = std::conditional_t<detail::has_layout<E>, E, proxy_t<E>>;
	return detail::Backing::place<Array<P, 0>>(c.mem, detail::Backing::addr(p));
}

} // namespace civ3
