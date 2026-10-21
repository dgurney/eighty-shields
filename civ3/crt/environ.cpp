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
// of them is left. Later code reads nothing of their frames; they call at
// the original's depths, with the registers that their callees save.
// __crtsetenv keeps the original's frame and registers (civ3::push), as its
// callees save nearly every register it keeps a variable in, each with
// other values on each path.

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
// which keeps it. 0, or -1 when a conversion or an allocation fails. Its
// calls are from below the slot of `push ecx` and four saved registers,
// with WideCharToMultiByte in ebx, the size in ebp, the entry in esi and 0
// in edi, as the original holds them: the heap saves them, and so does
// __crtsetenv, whose callees allocate too.
CIV3_CDECL(__wtomb_environ) {
	constexpr uint32_t depth = 0x14;
	uint32_t at = rd32(c, civ3::globals::_wenviron);
	if (!rd32(c, at)) return 0;
	const uint32_t convert = rd32(c, civ3::imports::WideCharToMultiByte);
	const civ3::Holding ebx(c, &rc::Cpu::ebx, convert), ebp(c, &rc::Cpu::ebp, c.ebp), esi(c, &rc::Cpu::esi, at),
		edi(c, &rc::Cpu::edi, 0);
	for (uint32_t wide; (wide = rd32(c, at)) != 0; c.esi = at += 4) {
		const uint32_t size = c.ebp = civ3::call_indirect_at(c, depth, convert, {cp_oemcp, 0, wide, failed, 0, 0, 0, 0});
		if (!size) return failed;
		const uint32_t copy = civ3::call_at(c, depth, civ3_malloc, {size});
		if (!copy) return failed;
		if (!civ3::call_indirect_at(c, depth, convert, {cp_oemcp, 0, wide, failed, copy, size, 0, 0})) return failed;
		civ3::call_at(c, depth, civ3___crtsetenv, {copy, 0});
	}
	return 0;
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
	const uint32_t name = A(0), len = A(1);
	uint32_t at = rd32(c, civ3::globals::_environ);
	bool found = false;
	for (uint32_t var; !found && (var = rd32(c, at)) != 0;) {
		// Below the two saved registers.
		if (!civ3::call_at(c, 8, civ3__mbsnbicoll, {name, var, len})) {
			const uint8_t after = rd8(c, rd32(c, at) + len);
			found = after == '=' || after == 0;
		}
		if (!found) at += 4;
	}
	const auto index = static_cast<uint32_t>(s32(at - rd32(c, civ3::globals::_environ)) >> 2);
	return found ? index : 0 - index;
}

// A copy of the environment env in the heap: the table, and each string
// with _strdup. Null for no env; _amsg_exit when the table cannot be
// allocated. Its calls are from below four saved registers. The original
// holds env in edi, and where its _strdup allocates, the next entry in ebx,
// the table in ebp and the slot in esi.
CIV3_CDECL(copy_environ) {
	constexpr uint32_t depth = 0x10;
	const uint32_t env = A(0);
	if (!env) return 0;
	const civ3::Holding edi(c, &rc::Cpu::edi, env);
	uint32_t count = 0;
	if (rd32(c, env)) {
		do ++count;
		while (rd32(c, env + 4 * count));
	}
	const uint32_t table = civ3::call_at(c, depth, civ3_malloc, {count * 4 + 4});
	if (!table) civ3::call_at(c, depth, civ3__amsg_exit, {rt_spaceenv});
	const civ3::Holding ebp(c, &rc::Cpu::ebp, table);
	uint32_t out = table;
	for (uint32_t at = env, var; (var = rd32(c, at)) != 0; out += 4) {
		at += 4;
		const civ3::Holding ebx(c, &rc::Cpu::ebx, at), esi(c, &rc::Cpu::esi, out);
		wr32(c, out, civ3::call_at(c, depth, civ3__strdup, {var}));
	}
	wr32(c, out, 0);
	return table;
}

// A copy of the string s in the heap, or null for none or when it cannot be
// allocated. Its calls are from below a saved register.
CIV3_CDECL(_strdup) {
	const uint32_t s = A(0);
	if (!s) return 0;
	// malloc is called with strlen's argument still pushed.
	const uint32_t copy = civ3::call_at(c, 8, civ3_malloc, {civ3::call_at(c, 4, civ3_strlen, {s}) + 1});
	if (!copy) return 0;
	return civ3::call_at(c, 4, civ3_strcpy, {copy, s});
}
