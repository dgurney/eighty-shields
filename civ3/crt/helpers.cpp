// MSVC 6 array construction/destruction iterators (without exception unwind) and _purecall.

#include "civ3/crt/runtime.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "platform/process.h"

void civ3::crt::eh_vector_destructor_iterator(gaddr<void> array, uint32_t size, int32_t count, ElementFunction destroy) {
	// Decrements until negative, so INT_MIN wraps to INT_MAX as in the original.
	const Bytes elements(array);
	for (uint32_t n = static_cast<uint32_t>(count) - 1; static_cast<int32_t>(n) >= 0; --n)
		destroy((elements + n * size).ptr());
}

uint32_t civ3::crt::eh_vector_constructor_iterator(gaddr<void> array, uint32_t size, int32_t count, ElementFunction construct, ElementFunction) {
	Bytes element(array);
	int32_t index = 0;
	for (; index < count; element = element + size, ++index)
		construct(element.ptr());
	return static_cast<uint32_t>(index);
}

// Same as eh_vector_constructor_iterator, passing 1 to construct virtual bases (0x0064bdea).
uint32_t civ3::crt::eh_vector_vb_constructor_iterator(gaddr<void> array, uint32_t size, int32_t count, VirtualBaseConstructor construct, ElementFunction) {
	Bytes element(array);
	int32_t index = 0;
	for (; index < count; element = element + size, ++index)
		construct(element.ptr(), 1);
	return static_cast<uint32_t>(index);
}

// _purecall (0x0064a3e7)
void pure_virtual_call_error() {
	constexpr uint32_t pure_virtual_call = 25;
	platform::process::runtime_error(pure_virtual_call, "R6025, pure virtual function call");
}

