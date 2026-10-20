// The C runtime's environment setters (MSVC 6): __crtsetenv, the heart of
// _putenv, with findenv and copy_environ, and __wtomb_environ, which builds
// environ from the wide environment through it; and _strdup, which
// copy_environ copies with.
//
// None of this runs in the game. getenv converts the wide environment only
// when there is no environ but a _wenviron, and _wenviron is set only by a
// program with a wide main: the game's environ is set up at startup
// (_setenvp, civ3/crt/cmdline.cpp) and nothing calls _putenv. The functions
// are here because getenv's code reaches them, so that no recompiled copy
// of them is left. They keep the original's frames and registers, as the
// rest of the runtime does.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(malloc);
CIV3_HAND_WRITTEN(free);
CIV3_HAND_WRITTEN(realloc);
CIV3_HAND_WRITTEN(strcpy);
CIV3_HAND_WRITTEN(_amsg_exit);
CIV3_HAND_WRITTEN(strlen);
CIV3_HAND_WRITTEN(_mbschr);
CIV3_HAND_WRITTEN(_mbsnbicoll);
CIV3_HAND_WRITTEN(__crtsetenv);
CIV3_HAND_WRITTEN(findenv);
CIV3_HAND_WRITTEN(copy_environ);
CIV3_HAND_WRITTEN(_strdup);
CIV3_HAND_WRITTEN(__wtomb_environ);

namespace {

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
void wr8(rc::Cpu& c, uint32_t a, uint8_t v) { rc::wr8(c.mem, a, v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

// WideCharToMultiByte's CP_OEMCP, which __wtomb_environ converts to.
constexpr uint32_t cp_oemcp = 1;
// _amsg_exit's _RT_SPACEENV: no memory for the environment.
constexpr uint32_t rt_spaceenv = 9;
constexpr uint32_t failed = 0xFFFFFFFFu;

} // namespace

// environ from the wide environment: each of _wenviron's strings converted
// to the OEM code page in a block of the heap and set with __crtsetenv,
// which keeps it. 0, or -1 when a conversion or an allocation fails.
CIV3_CDECL(__wtomb_environ) {
	constexpr uint32_t self = civ3::entries::__wtomb_environ;
	civ3::push(c, c.ecx);
	const uint32_t copy = c.esp; // the slot `push ecx` reserves
	civ3::push(c, c.ebx);
	civ3::push(c, c.ebp);
	civ3::push(c, c.esi);
	c.esi = rd32(c, civ3::globals::_wenviron);
	civ3::push(c, c.edi);
	c.edi = 0;
	uint32_t r = 0;
	c.eax = rd32(c, c.esi);
	if (c.eax) {
		c.ebx = rd32(c, civ3::imports::WideCharToMultiByte);
		do {
			c.ebp = civ3::call_indirect(c, c.ebx, {cp_oemcp, 0, c.eax, failed, 0, 0, 0, 0}, self + 0x25);
			if (!c.ebp) {
				r = failed;
				break;
			}
			c.eax = civ3::call(c, civ3_malloc, {c.ebp}, self + 0x31);
			civ3::pop_ecx(c);
			wr32(c, copy, c.eax);
			if (!c.eax) {
				r = failed;
				break;
			}
			c.eax = civ3::call_indirect(c, c.ebx, {cp_oemcp, 0, rd32(c, c.esi), failed, c.eax, c.ebp, 0, 0},
			                            self + 0x47);
			if (!c.eax) {
				r = failed;
				break;
			}
			civ3::call(c, civ3___crtsetenv, {rd32(c, copy), 0}, self + 0x55);
			c.eax = rd32(c, c.esi + 4);
			c.esi += 4;
			civ3::pop_ecx(c);
		} while (c.eax);
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebp = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.ecx = civ3::pop(c);
	return r;
}

// _putenv's work: option is "name=value", which adds the variable to environ
// (option itself, which environ keeps) or replaces it, or "name=", which
// removes it; with primary, Windows' environment is set too, from a copy.
// The first change copies environ if it is still the one main was given
// (__initenv). 0, or -1 for an option without a name or '=', or when memory
// runs out.
CIV3_CDECL(__crtsetenv) {
	constexpr uint32_t self = civ3::entries::__crtsetenv;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	const uint32_t option = rd32(c, c.ebp + 8), primary = rd32(c, c.ebp + 0xc), env_at = c.ebp - 4,
	               equal_at = c.ebp - 8;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	const auto done = [&](uint32_t r) {
		c.edi = civ3::pop(c);
		c.esi = civ3::pop(c);
		c.ebx = civ3::pop(c);
		c.esp = c.ebp;
		c.ebp = civ3::pop(c);
		return r;
	};
	c.edi = 0;
	if (!option) return done(failed);
	c.esi = civ3::call(c, civ3__mbschr, {option, '='}, self + 0x19);
	civ3::pop_ecx(c);
	wr32(c, equal_at, c.esi);
	if (!c.esi || option == c.esi) return done(failed);
	c.eax = rd32(c, civ3::globals::_environ);
	// Whether to remove it: nothing after the '='.
	c.ebx = rd8(c, c.esi + 1) == 0;
	if (c.eax == rd32(c, civ3::globals::__initenv)) {
		c.eax = civ3::call(c, civ3_copy_environ, {c.eax}, self + 0x44);
		civ3::pop_ecx(c);
		wr32(c, civ3::globals::_environ, c.eax);
	}
	if (!c.eax) {
		if (primary && rd32(c, civ3::globals::_wenviron)) {
			if (civ3::call(c, civ3___wtomb_environ, {}, self + 0x60)) return done(failed);
		} else {
			if (c.ebx) return done(0);
			c.eax = civ3::call(c, civ3_malloc, {4}, self + 0x7b);
			civ3::pop_ecx(c);
			wr32(c, civ3::globals::_environ, c.eax);
			if (!c.eax) return done(failed);
			wr32(c, c.eax, c.edi);
			if (!rd32(c, civ3::globals::_wenviron)) {
				c.eax = civ3::call(c, civ3_malloc, {4}, self + 0x96);
				civ3::pop_ecx(c);
				wr32(c, civ3::globals::_wenviron, c.eax);
				if (!c.eax) return done(failed);
				wr32(c, c.eax, c.edi);
			}
		}
	}
	c.esi -= option;
	c.edi = rd32(c, civ3::globals::_environ);
	wr32(c, env_at, c.edi);
	c.esi = civ3::call(c, civ3_findenv, {option, c.esi}, self + 0xb7);
	civ3::pop_ecx(c);
	if (s32(c.esi) >= 0 && rd32(c, c.edi)) {
		if (c.ebx) {
			// Freed, and the entries after it moved down over it.
			const uint32_t entry = rd32(c, c.edi + c.esi * 4);
			c.edi += c.esi * 4;
			civ3::call(c, civ3_free, {entry}, self + 0xd3);
			civ3::pop_ecx(c);
			while (rd32(c, c.edi)) {
				c.eax = rd32(c, c.edi + 4);
				++c.esi;
				wr32(c, c.edi, c.eax);
				c.edi += 4;
			}
			c.eax = c.esi << 2;
			c.eax = civ3::call(c, civ3_realloc, {rd32(c, env_at), c.eax}, self + 0xf2);
			civ3::pop_ecx(c);
			if (c.eax) wr32(c, civ3::globals::_environ, c.eax);
		} else {
			c.eax = option;
			wr32(c, c.edi + c.esi * 4, c.eax);
		}
	} else {
		if (c.ebx) return done(0);
		// Not there (findenv gives minus the number of entries): appended.
		if (s32(c.esi) < 0) c.esi = 0 - c.esi;
		c.eax = c.esi * 4 + 8;
		c.eax = civ3::call(c, civ3_realloc, {c.edi, c.eax}, self + 0x11a);
		civ3::pop_ecx(c);
		if (!c.eax) return done(failed);
		c.ecx = option;
		wr32(c, c.eax + c.esi * 4, c.ecx);
		wr32(c, c.eax + c.esi * 4 + 4, 0);
		wr32(c, civ3::globals::_environ, c.eax);
	}
	if (primary) {
		civ3::push(c, option);
		c.eax = civ3::call(c, civ3_strlen, {}, self + 0x142) + 2;
		civ3::push(c, c.eax);
		c.esi = civ3::call(c, civ3_malloc, {}, self + 0x14a);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
		if (c.esi) {
			civ3::call(c, civ3_strcpy, {c.esi, option}, self + 0x15b);
			// The copy cut at its '=': the name, and the value after it
			// unless the variable is removed.
			c.eax = c.esi - option + rd32(c, equal_at);
			civ3::pop_ecx(c);
			wr8(c, c.eax, 0);
			++c.eax;
			c.ebx = c.ebx ? 0 : c.eax;
			civ3::call_import(c, civ3::imports::SetEnvironmentVariableA, {c.esi, c.ebx}, self + 0x179);
			civ3::call(c, civ3_free, {c.esi}, self + 0x17f);
			civ3::pop_ecx(c);
		}
	}
	return done(0);
}

// The index of the variable whose name is the first len bytes of name (the
// same but for case, by the code page's locale) in environ, or minus the
// number of variables when there is none.
CIV3_CDECL(findenv) {
	constexpr uint32_t self = civ3::entries::findenv;
	const uint32_t name = A(0), len = A(1);
	civ3::push(c, c.esi);
	c.esi = rd32(c, civ3::globals::_environ);
	civ3::push(c, c.edi);
	const auto index = [&] {
		return static_cast<uint32_t>(s32(c.esi - rd32(c, civ3::globals::_environ)) >> 2);
	};
	uint32_t r = 0;
	c.eax = rd32(c, c.esi);
	bool found = false;
	if (c.eax) {
		c.edi = len;
		do {
			const uint32_t differs = civ3::call(c, civ3__mbsnbicoll, {name, c.eax, c.edi}, self + 0x1d);
			if (!differs) {
				c.eax = rd32(c, c.esi);
				c.eax = (c.eax & 0xFFFFFF00u) | rd8(c, c.eax + c.edi);
				const uint8_t after = static_cast<uint8_t>(c.eax);
				if (after == '=' || after == 0) {
					found = true;
					break;
				}
			}
			c.eax = rd32(c, c.esi + 4);
			c.esi += 4;
		} while (c.eax);
	}
	r = found ? index() : 0 - index();
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return r;
}

// A copy of the environment env in the heap: the table, and each string
// with _strdup. Null for no env; _amsg_exit when the table cannot be
// allocated.
CIV3_CDECL(copy_environ) {
	constexpr uint32_t self = civ3::entries::copy_environ;
	const uint32_t env = A(0);
	civ3::push(c, c.edi);
	c.edi = env;
	c.ecx = 0;
	if (!c.edi) {
		c.eax = 0;
		c.edi = civ3::pop(c);
		return c.eax;
	}
	c.eax = c.edi + 4;
	if (rd32(c, c.edi)) {
		do {
			c.edx = rd32(c, c.eax);
			++c.ecx;
			c.eax += 4;
		} while (c.edx);
	}
	civ3::push(c, c.ebx);
	civ3::push(c, c.ebp);
	c.eax = c.ecx * 4 + 4;
	civ3::push(c, c.esi);
	c.esi = civ3::call(c, civ3_malloc, {c.eax}, self + 0x31);
	civ3::pop_ecx(c);
	c.ebp = c.esi;
	if (!c.esi) {
		civ3::call(c, civ3__amsg_exit, {rt_spaceenv}, self + 0x41);
		civ3::pop_ecx(c);
	}
	c.eax = rd32(c, c.edi);
	c.ebx = c.edi;
	while (c.eax) {
		c.ebx += 4;
		c.eax = civ3::call(c, civ3__strdup, {c.eax}, self + 0x53);
		wr32(c, c.esi, c.eax);
		c.eax = rd32(c, c.ebx);
		civ3::pop_ecx(c);
		c.esi += 4;
	}
	wr32(c, c.esi, 0);
	c.eax = c.ebp;
	c.esi = civ3::pop(c);
	c.ebp = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.edi = civ3::pop(c);
	return c.eax;
}

// A copy of the string s in the heap, or null for none or when it cannot be
// allocated.
CIV3_CDECL(_strdup) {
	constexpr uint32_t self = civ3::entries::_strdup;
	const uint32_t s = A(0);
	civ3::push(c, c.esi);
	c.esi = s;
	uint32_t r = 0;
	if (c.esi) {
		civ3::push(c, c.esi);
		c.eax = civ3::call(c, civ3_strlen, {}, self + 0xf) + 1;
		civ3::push(c, c.eax);
		c.eax = civ3::call(c, civ3_malloc, {}, self + 0x16);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
		if (c.eax) {
			r = civ3::call(c, civ3_strcpy, {c.eax, c.esi}, self + 0x23);
			civ3::pop_ecx(c);
		}
	}
	c.esi = civ3::pop(c);
	return r;
}
