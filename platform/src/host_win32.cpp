#ifdef _WIN32

#include "host_win32.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <process.h>

namespace platform::sync::win32 {

bool start_thread(std::size_t stack_bytes, void (*fn)(void*), void* arg) {
	struct Start {
		void (*fn)(void*);
		void* arg;
	};
	auto* start = new Start{fn, arg};
	// The size is what the thread reserves, not the first commit.
	const uintptr_t h = _beginthreadex(nullptr, static_cast<unsigned>(stack_bytes), [](void* p) -> unsigned {
		const Start s = *static_cast<Start*>(p);
		delete static_cast<Start*>(p);
		s.fn(s.arg);
		return 0;
	}, start, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
	if (!h) {
		delete start;
		return false;
	}
	CloseHandle(reinterpret_cast<HANDLE>(h));
	return true;
}

void* hold_name(const std::string& name) {
	// A mutex nobody waits on: its name exists while a process has it open.
	const std::wstring wide = L"Local\\" + std::wstring(name.begin(), name.end());
	HANDLE h = CreateMutexW(nullptr, FALSE, wide.c_str());
	if (!h) return nullptr;
	if (GetLastError() == ERROR_ALREADY_EXISTS) {
		CloseHandle(h);
		return nullptr;
	}
	return h;
}

void release_name(void* held) { CloseHandle(static_cast<HANDLE>(held)); }

} // namespace platform::sync::win32

#endif
