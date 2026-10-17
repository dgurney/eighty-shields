// Helpers for tests that call HLE APIs the way guest code calls them.
#pragma once

#include "check.h"
#include "rc/runtime.h"

#include <cstdint>
#include <initializer_list>

// Calls a kernel32 API on the calling thread's guest stack.
inline uint32_t api(const char* name, std::initializer_list<uint32_t> args) {
	rc::Cpu& c = rc::current_thread()->cpu;
	const rc::HostFn fn = rc::find_api("kernel32", name);
	if (!fn) rc::fatal("kernel32!%s is not implemented", name);
	const uint32_t esp = c.esp;
	c.esp -= 4 + 4 * static_cast<uint32_t>(args.size());
	uint32_t at = c.esp + 4;
	for (const uint32_t a : args) {
		rc::wr32(c.mem, at, a);
		at += 4;
	}
	fn(c);
	if (c.esp != esp) rc::fatal("kernel32!%s popped the wrong number of arguments", name);
	return c.eax;
}
