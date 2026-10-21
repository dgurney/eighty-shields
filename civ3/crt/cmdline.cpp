// The C runtime's command line and environment at startup (MSVC 6): the
// environment block copied from Windows, the program's environ and argv,
// and WinMain's command line.
//
// The copies are in the guest heap, allocated in the original's order. The
// functions are the first code the game runs: they call at the original's
// depths, with the registers that their callees save, as later code finds
// what those leave on the stack, but of their own frames later code reads
// nothing.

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
// environment. _setmbcp saves ebx and ebp, which hold `ebx` and `ebp` in the
// original.
void initmbctable(rc::Cpu& c, uint32_t depth, uint32_t ebx, uint32_t ebp) {
	if (rc::rd32(c.mem, civ3::globals::__mbctype_initialized)) return;
	const uint32_t saved_ebx = c.ebx, saved_ebp = c.ebp;
	c.ebx = ebx;
	c.ebp = ebp;
	civ3::call_at(c, depth, civ3___initmbctable);
	c.ebx = saved_ebx;
	c.ebp = saved_ebp;
}

// Calls `fn` with edi set to `edi` for it to save, as the original's edi is
// there.
uint32_t call_with_edi(rc::Cpu& c, uint32_t edi, uint32_t depth, rc::HostFn fn, std::initializer_list<uint32_t> args) {
	const uint32_t saved = c.edi;
	c.edi = edi;
	civ3::call_at(c, depth, fn, args);
	c.edi = saved;
	return c.eax;
}

} // namespace

// WinMain's lpCmdLine: the command line after the program name (quoted or
// up to the first space or control character) and the blanks after it.
CIV3_CDECL(_wincmdln) {
	initmbctable(c, 0, c.ebx, c.ebp);
	uint32_t p = rc::rd32(c.mem, civ3::globals::_acmdln);
	if (byte(c, p) == dquote) {
		for (uint8_t ch; (ch = byte(c, ++p)) != dquote && ch != 0;) {
			// Below the saved esi.
			if (civ3::call_at(c, 4, civ3__ismbblead, {ch})) ++p;
		}
		if (byte(c, p) == dquote) ++p;
	} else if (byte(c, p) > space) {
		do ++p;
		while (byte(c, p) > space);
	}
	while (byte(c, p) != 0 && byte(c, p) <= space) ++p;
	return p;
}

// environ: a copy of each "name=value" string of the environment block in the
// heap, but those that start with '=' (the drives' current directories), and
// then the block is freed. Returns what free leaves in eax. Its calls are
// from below three saved registers, and those of the copying loop below a
// fourth.
CIV3_CDECL(_setenvp) {
	initmbctable(c, 12, 0, c.ebp);
	const uint32_t block = rc::rd32(c.mem, civ3::globals::_aenvptr);
	uint32_t count = 0;
	for (uint32_t p = block; byte(c, p); p += civ3::call_at(c, 12, civ3_strlen, {p}) + 1)
		if (byte(c, p) != '=') ++count;
	uint32_t slot = civ3::call_at(c, 12, civ3_malloc, {count * 4 + 4});
	rc::wr32(c.mem, civ3::globals::_environ, slot);
	if (!slot) civ3::call_at(c, 12, civ3__amsg_exit, {rt_spaceenv});
	for (uint32_t p = rc::rd32(c.mem, civ3::globals::_aenvptr); byte(c, p);) {
		const uint32_t size = civ3::call_at(c, 16, civ3_strlen, {p}) + 1;
		if (byte(c, p) != '=') {
			const uint32_t copy = civ3::call_at(c, 16, civ3_malloc, {size});
			rc::wr32(c.mem, slot, copy);
			if (!copy) civ3::call_at(c, 16, civ3__amsg_exit, {rt_spaceenv});
			// strcpy saves edi, which holds the string in the original.
			call_with_edi(c, p, 16, civ3_strcpy, {rc::rd32(c.mem, slot), p});
			slot += 4;
		}
		p += size;
	}
	const uint32_t r = civ3::call_at(c, 12, civ3_free, {rc::rd32(c.mem, civ3::globals::_aenvptr)});
	rc::wr32(c.mem, civ3::globals::_aenvptr, 0);
	rc::wr32(c.mem, slot, 0);
	rc::wr32(c.mem, civ3::globals::__env_initialized, 1);
	return r;
}

// Splits the command line `cmdstart` into arguments by the rules of
// Microsoft's C runtime, counting them (with the null that ends argv) in
// *numargs and their bytes in *numchars; with argv and args it also stores
// them there, the strings in args. Returns numargs. The original keeps its
// locals in its argument slots (copychar in cmdstart's, inquote in
// numchars's, and argv as it advances in its own), which are its caller's.
CIV3_CDECL(parse_cmdline) {
	const uint32_t slot_copychar = c.esp + 4, slot_argv = c.esp + 8, slot_inquote = c.esp + 0x14;
	uint32_t p = A(0), argv = A(1), args = A(2);
	const uint32_t numargs = A(3), numchars = A(4);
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
	rc::wr32(c.mem, numchars, 0);
	rc::wr32(c.mem, numargs, 1);
	next_arg();

	// The program name, quoted or up to a blank, without quotes.
	if (byte(c, p) == dquote) {
		for (;;) {
			const uint8_t ch = byte(c, ++p);
			if (ch == dquote || ch == 0) break;
			if (lead_byte(c, ch)) {
				increment(c, numchars);
				if (args) copy(byte(c, p++));
			}
			increment(c, numchars);
			if (args) copy(byte(c, p));
		}
		increment(c, numchars);
		if (args) copy(0);
		if (byte(c, p) == dquote) ++p;
	} else {
		uint8_t ch;
		do {
			increment(c, numchars);
			if (args) copy(byte(c, p));
			ch = byte(c, p++);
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
		while (byte(c, p) == space || byte(c, p) == tab) ++p;
		if (!byte(c, p)) break;
		next_arg();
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
						doubled = byte(c, p + 1) == dquote;
						if (doubled) ++p;
					}
					if (!doubled) rc::wr32(c.mem, slot_copychar, 0);
					// The original takes argv back from its slot here.
					argv = rc::rd32(c.mem, slot_argv);
					rc::wr32(c.mem, slot_inquote, rc::rd32(c.mem, slot_inquote) == 0);
				}
				numslash >>= 1;
			}
			for (; numslash; --numslash) {
				if (args) copy(backslash);
				increment(c, numchars);
			}
			const uint8_t ch = byte(c, p);
			if (ch == 0 || (!rc::rd32(c.mem, slot_inquote) && (ch == space || ch == tab))) break;
			if (rc::rd32(c.mem, slot_copychar)) {
				if (args) {
					if (lead_byte(c, ch)) {
						copy(ch);
						++p;
						increment(c, numchars);
					}
					copy(byte(c, p));
				} else if (lead_byte(c, ch)) {
					++p;
					increment(c, numchars);
				}
				increment(c, numchars);
			}
			++p;
		}
		if (args) copy(0);
		increment(c, numchars);
	}
	if (argv) rc::wr32(c.mem, argv, 0);
	increment(c, numargs);
	return numargs;
}

// __argc and __argv, from the command line, or from the program's path if
// the command line is empty, which _pgmptr points to: argv and its strings
// are one block in the heap. Returns __argc.
CIV3_CDECL(_setargv) {
	// Its counts, which parse_cmdline is given the addresses of, in the
	// original's frame, which it calls from below them and three saved
	// registers.
	constexpr uint32_t depth = 0x18;
	const uint32_t numargs = c.esp - 8, numchars = c.esp - 0xc;
	initmbctable(c, depth, 0, c.esp - 4);
	constexpr uint32_t pgmname = civ3::globals::_pgmname;
	civ3::call_indirect_at(c, depth, rc::rd32(c.mem, civ3::imports::GetModuleFileNameA), {0, pgmname, max_path});
	const uint32_t cmdline = rc::rd32(c.mem, civ3::globals::_acmdln);
	rc::wr32(c.mem, civ3::globals::_pgmptr, pgmname);
	const uint32_t start = byte(c, cmdline) ? cmdline : pgmname;

	// The first pass counts; malloc is called with its arguments still
	// pushed.
	civ3::call_at(c, depth, civ3_parse_cmdline, {start, 0, 0, numargs, numchars});
	const uint32_t argv = civ3::call_at(
		c, depth + 0x14, civ3_malloc, {rc::rd32(c.mem, numchars) + rc::rd32(c.mem, numargs) * 4});
	if (!argv) civ3::call_at(c, depth, civ3__amsg_exit, {rt_spacearg});
	civ3::call_at(c, depth, civ3_parse_cmdline,
	              {start, argv, argv + rc::rd32(c.mem, numargs) * 4, numargs, numchars});
	const uint32_t argc = rc::rd32(c.mem, numargs) - 1;
	rc::wr32(c.mem, civ3::globals::__argv, argv);
	rc::wr32(c.mem, civ3::globals::__argc, argc);
	return argc;
}

// A copy of the environment block in the heap, in the ANSI code page: from
// GetEnvironmentStringsW, converted, where that works (the first call
// remembers which), else from GetEnvironmentStrings. 0 if there is none.
// Its calls are from below two locals and four saved registers.
CIV3_CDECL(__crtGetEnvironmentStringsA) {
	constexpr uint32_t depth = 0x18;
	const auto call_import = [&](uint32_t slot, std::initializer_list<uint32_t> args = {}) {
		return civ3::call_indirect_at(c, depth, rc::rd32(c.mem, slot), args);
	};
	uint32_t use = rc::rd32(c.mem, civ3::globals::f_use_env);
	uint32_t wide = 0, narrow = 0;
	if (use == 0) {
		if ((wide = call_import(civ3::imports::GetEnvironmentStringsW))) {
			use = use_w;
		} else if ((narrow = call_import(civ3::imports::GetEnvironmentStrings))) {
			use = use_a;
		} else {
			return 0;
		}
		rc::wr32(c.mem, civ3::globals::f_use_env, use);
	}
	if (use == use_w) {
		if (!wide && !(wide = call_import(civ3::imports::GetEnvironmentStringsW))) return 0;
		// The block's length in characters, with the NUL that ends it.
		uint32_t end = wide;
		if (rc::rd16(c.mem, end)) {
			do {
				do end += 2;
				while (rc::rd16(c.mem, end));
				end += 2;
			} while (rc::rd16(c.mem, end));
		}
		const uint32_t length = static_cast<uint32_t>(static_cast<int32_t>(end - wide) >> 1) + 1;
		// The size of the converted block (CP_ACP, no flags, no default
		// character), then the conversion.
		uint32_t copy = 0;
		if (const uint32_t size =
		        call_import(civ3::imports::WideCharToMultiByte, {0, 0, wide, length, 0, 0, 0, 0})) {
			copy = civ3::call_at(c, depth, civ3_malloc, {size});
			if (copy && !call_import(civ3::imports::WideCharToMultiByte, {0, 0, wide, length, copy, size, 0, 0})) {
				civ3::call_at(c, depth, civ3_free, {copy});
				copy = 0;
			}
		}
		call_import(civ3::imports::FreeEnvironmentStringsW, {wide});
		return copy;
	}
	if (use != use_a) return 0;
	if (!narrow && !(narrow = call_import(civ3::imports::GetEnvironmentStrings))) return 0;
	// The block's size, with the NUL that ends it.
	uint32_t end = narrow;
	if (byte(c, end)) {
		do {
			do ++end;
			while (byte(c, end));
			++end;
		} while (byte(c, end));
	}
	const uint32_t size = end - narrow + 1;
	const uint32_t copy = civ3::call_at(c, depth, civ3_malloc, {size});
	if (copy) {
		// memcpy saves the registers that the original keeps the size, the
		// block and the copy in.
		const uint32_t ebp = c.ebp, esi = c.esi, edi = c.edi;
		c.ebp = size;
		c.esi = copy;
		c.edi = narrow;
		civ3::call_at(c, depth, civ3_memcpy, {copy, narrow, size});
		c.ebp = ebp;
		c.esi = esi;
		c.edi = edi;
	}
	call_import(civ3::imports::FreeEnvironmentStringsA, {narrow});
	return copy;
}
