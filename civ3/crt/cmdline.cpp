// The C runtime's command line and environment at startup (MSVC 6): the
// environment block copied from Windows, the program's environ and argv,
// and WinMain's command line.
//
// The copies are in the guest heap, allocated in the original's order, and
// the functions keep the original's frames and registers (civ3::push in
// civ3/include/civ3/override.h): they are the first code the game runs, and
// what they leave on the stack is what later code finds there.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(__initmbctable);
CIV3_HAND_WRITTEN(_ismbblead);
CIV3_HAND_WRITTEN(malloc);
CIV3_HAND_WRITTEN(free);
CIV3_HAND_WRITTEN(_amsg_exit);
CIV3_HAND_WRITTEN(strcpy);
CIV3_HAND_WRITTEN(memcpy);
CIV3_HAND_WRITTEN(strlen);
CIV3_HAND_WRITTEN(parse_cmdline);

namespace {

constexpr uint8_t dquote = '"', space = ' ', tab = '\t', backslash = '\\';
// Runtime errors for _amsg_exit: _RT_SPACEARG (no memory for argv) and
// _RT_SPACEENV (no memory for environ).
constexpr uint32_t rt_spacearg = 8, rt_spaceenv = 9;
// _MAX_PATH, the size of the program name's buffer.
constexpr uint32_t max_path = 0x104;
// What __crtGetEnvironmentStringsA found works: GetEnvironmentStringsW,
// else GetEnvironmentStrings.
constexpr uint32_t use_w = 1, use_a = 2;

uint8_t byte(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }

// Whether a byte leads a double-byte character: the runtime's _mbctype
// table, which parse_cmdline reads itself (_ismbblead inlined).
bool lead_byte(const rc::Cpu& c, uint8_t b) { return byte(c, civ3::globals::_mbctype + 1 + b) & 4; }

void increment(rc::Cpu& c, uint32_t counter) { rc::wr32(c.mem, counter, rc::rd32(c.mem, counter) + 1); }

// The code page tables, before the first use of the command line or the
// environment.
void initmbctable(rc::Cpu& c, uint32_t ret) {
	if (!rc::rd32(c.mem, civ3::globals::__mbctype_initialized)) civ3::call(c, civ3___initmbctable, {}, ret);
}

} // namespace

// WinMain's lpCmdLine: the command line after the program name (quoted or
// up to the first space or control character) and the blanks after it.
CIV3_CDECL(_wincmdln) {
	constexpr uint32_t self = civ3::entries::_wincmdln;
	initmbctable(c, self + 0xe);
	civ3::push(c, c.esi);
	c.esi = rc::rd32(c.mem, civ3::globals::_acmdln);
	uint8_t ch = byte(c, c.esi);
	if (ch == dquote) {
		for (;;) {
			ch = byte(c, ++c.esi);
			if (ch == dquote || ch == 0) break;
			c.eax = ch;
			const uint32_t lead = civ3::call(c, civ3__ismbblead, {ch}, self + 0x30);
			civ3::pop_ecx(c);
			if (lead) ++c.esi;
		}
		if (byte(c, c.esi) == dquote) ++c.esi;
	} else if (ch > space) {
		do ++c.esi;
		while (byte(c, c.esi) > space);
	}
	for (;;) {
		ch = byte(c, c.esi);
		if (ch == 0 || ch > space) break;
		++c.esi;
	}
	const uint32_t p = c.esi;
	c.esi = civ3::pop(c);
	return p;
}

// environ: a copy of each "name=value" string of the environment block in the
// heap, but those that start with '=' (the drives' current directories), and
// then the block is freed. Returns what free leaves in eax.
CIV3_CDECL(_setenvp) {
	constexpr uint32_t self = civ3::entries::_setenvp;
	civ3::push(c, c.ebx);
	c.ebx = 0;
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	initmbctable(c, self + 0x12);
	c.esi = rc::rd32(c.mem, civ3::globals::_aenvptr);
	c.edi = 0;
	for (uint8_t ch; (ch = byte(c, c.esi)) != 0;) {
		c.eax = (c.eax & 0xFFFFFF00u) | ch;
		if (ch != '=') ++c.edi;
		const uint32_t len = civ3::call(c, civ3_strlen, {c.esi}, self + 0x2b);
		civ3::pop_ecx(c);
		c.esi += len + 1;
	}
	c.eax = c.edi * 4 + 4;
	c.esi = civ3::call(c, civ3_malloc, {c.eax}, self + 0x3f);
	civ3::pop_ecx(c);
	rc::wr32(c.mem, civ3::globals::_environ, c.esi);
	if (!c.esi) {
		civ3::call(c, civ3__amsg_exit, {rt_spaceenv}, self + 0x53);
		civ3::pop_ecx(c);
	}
	c.edi = rc::rd32(c.mem, civ3::globals::_aenvptr);
	if (byte(c, c.edi)) {
		civ3::push(c, c.ebp);
		do {
			c.ebp = civ3::call(c, civ3_strlen, {c.edi}, self + 0x65) + 1;
			civ3::pop_ecx(c);
			if (byte(c, c.edi) != '=') {
				const uint32_t copy = civ3::call(c, civ3_malloc, {c.ebp}, self + 0x74);
				civ3::pop_ecx(c);
				rc::wr32(c.mem, c.esi, copy);
				if (!copy) {
					civ3::call(c, civ3__amsg_exit, {rt_spaceenv}, self + 0x82);
					civ3::pop_ecx(c);
				}
				civ3::call(c, civ3_strcpy, {rc::rd32(c.mem, c.esi), c.edi}, self + 0x8b);
				civ3::pop_ecx(c);
				c.esi += 4;
			}
			c.edi += c.ebp;
		} while (byte(c, c.edi));
		c.ebp = civ3::pop(c);
	}
	const uint32_t r = civ3::call(c, civ3_free, {rc::rd32(c.mem, civ3::globals::_aenvptr)}, self + 0xa2);
	civ3::pop_ecx(c);
	rc::wr32(c.mem, civ3::globals::_aenvptr, 0);
	rc::wr32(c.mem, c.esi, 0);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	rc::wr32(c.mem, civ3::globals::__env_initialized, 1);
	c.ebx = civ3::pop(c);
	return r;
}

// Splits the command line `cmdstart` into arguments by the rules of
// Microsoft's C runtime, counting them (with the null that ends argv) in
// *numargs and their bytes in *numchars; with argv and args it also stores
// them there, the strings in args. The original keeps its locals in its
// argument slots (copychar in cmdstart's, inquote in numchars's, and argv as
// it advances in its own), and leaves numargs in eax, numchars in ecx and in
// edx what its byte loads leave there.
CIV3_CDECL(parse_cmdline) {
	const uint32_t slot_copychar = c.esp + 4, slot_argv = c.esp + 8, slot_inquote = c.esp + 0x14;
	uint32_t p = A(0), argv = A(1), args = A(2);
	const uint32_t numargs = A(3), numchars = A(4);
	uint32_t edx = c.edx;
	auto load_dl = [&](uint32_t a) {
		edx = (edx & 0xFFFFFF00u) | byte(c, a);
		return static_cast<uint8_t>(edx);
	};
	auto copy = [&](uint8_t b) {
		rc::wr8(c.mem, args, b);
		++args;
	};
	auto next_arg = [&] {
		if (!argv) return;
		rc::wr32(c.mem, argv, args);
		argv += 4;
		rc::wr32(c.mem, slot_argv, argv);
	};
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	rc::wr32(c.mem, numchars, 0);
	civ3::push(c, c.edi);
	rc::wr32(c.mem, numargs, 1);
	next_arg();

	// The program name, quoted or up to a blank, without quotes.
	if (byte(c, p) == dquote) {
		for (;;) {
			++p;
			const uint8_t ch = load_dl(p);
			if (ch == dquote || ch == 0) break;
			edx = ch;
			if (lead_byte(c, ch)) {
				increment(c, numchars);
				if (args) copy(load_dl(p++));
			}
			increment(c, numchars);
			if (args) copy(load_dl(p));
		}
		increment(c, numchars);
		if (args) copy(0);
		if (byte(c, p) == dquote) ++p;
	} else {
		uint8_t ch;
		do {
			increment(c, numchars);
			if (args) copy(load_dl(p));
			ch = load_dl(p++);
			if (lead_byte(c, ch)) {
				increment(c, numchars);
				if (args) copy(byte(c, p));
				++p;
			}
		} while (ch != space && ch != 0 && ch != tab);
		if (ch == 0)
			--p;
		else if (args)
			rc::wr8(c.mem, args - 1, 0);
	}

	// The arguments.
	rc::wr32(c.mem, slot_inquote, 0);
	for (;;) {
		if (!byte(c, p)) break;
		for (uint8_t ch = load_dl(p); ch == space || ch == tab; ch = load_dl(p)) ++p;
		if (!byte(c, p)) break;
		next_arg();
		edx = numargs;
		increment(c, numargs);
		for (;;) {
			rc::wr32(c.mem, slot_copychar, 1);
			uint32_t numslash = 0;
			while (byte(c, p) == backslash) {
				++p;
				++numslash;
			}
			if (byte(c, p) == dquote) {
				// 2n backslashes and a quote: n backslashes, and the quote
				// starts or ends a quoted part ("" inside one is a quote);
				// 2n + 1 backslashes and a quote: n backslashes and a quote.
				if (!(numslash & 1)) {
					bool doubled = false;
					if (rc::rd32(c.mem, slot_inquote)) {
						edx = p + 1;
						doubled = byte(c, p + 1) == dquote;
						if (doubled) ++p;
					}
					if (!doubled) rc::wr32(c.mem, slot_copychar, 0);
					argv = rc::rd32(c.mem, slot_argv);
					edx = rc::rd32(c.mem, slot_inquote) == 0;
					rc::wr32(c.mem, slot_inquote, edx);
				}
				numslash >>= 1;
			}
			edx = numslash;
			for (; numslash; --numslash) {
				if (args) copy(backslash);
				increment(c, numchars);
			}
			const uint8_t ch = load_dl(p);
			if (ch == 0 || (!rc::rd32(c.mem, slot_inquote) && (ch == space || ch == tab))) break;
			if (rc::rd32(c.mem, slot_copychar)) {
				if (args) {
					if (lead_byte(c, ch)) {
						copy(ch);
						++p;
						increment(c, numchars);
					}
					copy(load_dl(p));
				} else {
					edx = ch;
					if (lead_byte(c, ch)) {
						++p;
						increment(c, numchars);
					}
				}
				increment(c, numchars);
			}
			++p;
		}
		if (args) copy(0);
		increment(c, numchars);
	}
	if (argv) rc::wr32(c.mem, argv, 0);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	increment(c, numargs);
	c.ebp = civ3::pop(c);
	c.ecx = numchars;
	c.edx = edx;
	return numargs;
}

// __argc and __argv, from the command line, or from the program's path if
// the command line is empty, which _pgmptr points to: argv and its strings
// are one block in the heap. Returns __argc, the original's eax.
CIV3_CDECL(_setargv) {
	constexpr uint32_t self = civ3::entries::_setargv;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	// Its locals numargs and numchars, which `push ecx` reserves.
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	const uint32_t numargs = c.ebp - 4, numchars = c.ebp - 8;
	civ3::push(c, c.ebx);
	c.ebx = 0;
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	initmbctable(c, self + 0x17);
	c.esi = civ3::globals::_pgmname;
	civ3::call_import(c, civ3::imports::GetModuleFileNameA, {0, c.esi, max_path}, self + 0x29);
	const uint32_t cmdline = rc::rd32(c.mem, civ3::globals::_acmdln);
	rc::wr32(c.mem, civ3::globals::_pgmptr, c.esi);
	c.edi = byte(c, cmdline) ? cmdline : c.esi;

	// The first pass counts; its arguments stay on the stack below the call
	// to malloc, which the original pops with them.
	for (const uint32_t a : {numchars, numargs, 0u, 0u, c.edi}) civ3::push(c, a);
	c.eax = numargs;
	civ3::call(c, civ3_parse_cmdline, {}, self + 0x4c);
	c.ecx = rc::rd32(c.mem, numargs);
	c.eax = rc::rd32(c.mem, numchars) + c.ecx * 4;
	c.esi = civ3::call(c, civ3_malloc, {c.eax}, self + 0x5b);
	c.esp += 0x14;
	if (!c.esi) {
		civ3::call(c, civ3__amsg_exit, {rt_spacearg}, self + 0x6b);
		civ3::pop_ecx(c);
	}
	c.eax = c.esi + rc::rd32(c.mem, numargs) * 4;
	civ3::call(c, civ3_parse_cmdline, {c.edi, c.esi, c.eax, numargs, numchars}, self + 0x82);
	const uint32_t argc = rc::rd32(c.mem, numargs) - 1;
	rc::wr32(c.mem, civ3::globals::__argv, c.esi);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	rc::wr32(c.mem, civ3::globals::__argc, argc);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return argc;
}

// A copy of the environment block in the heap, in the ANSI code page: from
// GetEnvironmentStringsW, converted, where that works (the first call
// remembers which), else from GetEnvironmentStrings. 0 if there is none.
CIV3_CDECL(__crtGetEnvironmentStringsA) {
	constexpr uint32_t self = civ3::entries::__crtGetEnvironmentStringsA;
	// Two locals that `push ecx` reserves: the wide block's length, and the
	// copy.
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	const uint32_t wide_length = c.esp + 4, copy = c.esp;
	const uint32_t use = c.eax = rc::rd32(c.mem, civ3::globals::f_use_env);
	civ3::push(c, c.ebx);
	civ3::push(c, c.ebp);
	c.ebp = rc::rd32(c.mem, civ3::imports::GetEnvironmentStringsW);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.ebx = c.esi = c.edi = 0;
	uint32_t r = 0;
	bool wide = use == use_w, known = use == use_w || use == use_a;
	if (use == 0) {
		c.esi = civ3::call_indirect(c, c.ebp, {}, self + 0x1d);
		if (c.esi) {
			rc::wr32(c.mem, civ3::globals::f_use_env, use_w);
			wide = known = true;
		} else {
			c.edi = civ3::call_import(c, civ3::imports::GetEnvironmentStrings, {}, self + 0x35);
			if (c.edi) {
				rc::wr32(c.mem, civ3::globals::f_use_env, use_a);
				known = true;
			}
		}
	}
	if (known && wide) {
		if (!c.esi) c.esi = civ3::call_indirect(c, c.ebp, {}, self + 0x5d);
		if (c.esi) {
			// The block's length in characters, with the NUL that ends it.
			uint32_t end = c.esi;
			if (rc::rd16(c.mem, end)) {
				do {
					do end += 2;
					while (rc::rd16(c.mem, end));
					end += 2;
				} while (rc::rd16(c.mem, end));
			}
			const uint32_t length = static_cast<uint32_t>(static_cast<int32_t>(end - c.esi) >> 1) + 1;
			c.edi = rc::rd32(c.mem, civ3::imports::WideCharToMultiByte);
			c.eax = length;
			rc::wr32(c.mem, wide_length, length);
			// The size of the converted block (CP_ACP, no flags, no
			// default character), then the conversion.
			c.ebp = civ3::call_indirect(c, c.edi, {0, 0, c.esi, length, 0, 0, 0, 0}, self + 0x95);
			if (c.ebp) {
				const uint32_t block = civ3::call(c, civ3_malloc, {c.ebp}, self + 0xa1);
				civ3::pop_ecx(c);
				rc::wr32(c.mem, copy, block);
				if (block) {
					if (!civ3::call_indirect(c, c.edi, {0, 0, c.esi, rc::rd32(c.mem, wide_length), block, c.ebp, 0, 0},
					                         self + 0xb7)) {
						civ3::call(c, civ3_free, {rc::rd32(c.mem, copy)}, self + 0xc4);
						civ3::pop_ecx(c);
						rc::wr32(c.mem, copy, 0);
					}
					c.ebx = rc::rd32(c.mem, copy);
				}
			}
			civ3::call_import(c, civ3::imports::FreeEnvironmentStringsW, {c.esi}, self + 0xd4);
			r = c.ebx;
		}
	} else if (known) {
		if (!c.edi) c.edi = civ3::call_import(c, civ3::imports::GetEnvironmentStrings, {}, self + 0xe7);
		if (c.edi) {
			// The block's size, with the NUL that ends it.
			uint32_t end = c.edi;
			if (byte(c, end)) {
				do {
					do ++end;
					while (byte(c, end));
					++end;
				} while (byte(c, end));
			}
			c.eax = c.ebp = end - c.edi + 1;
			c.esi = civ3::call(c, civ3_malloc, {c.ebp}, self + 0x108);
			civ3::pop_ecx(c);
			if (c.esi) civ3::call(c, civ3_memcpy, {c.esi, c.edi, c.ebp}, self + 0x11b);
			civ3::call_import(c, civ3::imports::FreeEnvironmentStringsA, {c.edi}, self + 0x125);
			r = c.esi;
		}
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebp = civ3::pop(c);
	c.ebx = civ3::pop(c);
	civ3::pop(c);
	c.ecx = civ3::pop(c);
	return r;
}
