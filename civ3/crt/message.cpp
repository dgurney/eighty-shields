// The C runtime's runtime error messages (MSVC 6, multithreaded): the
// texts of _NMSG_TEXT, written to stderr or shown in a message box with the
// program's name, through user32's MessageBoxA, which the runtime finds at
// run time.
//
// Like the rest of the runtime's hand-written functions these keep the
// original's frames (civ3::push): their saved registers, return addresses
// (the entry plus the offset after each call), the registers their callees
// see and what they leave in ecx.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(strcpy);
CIV3_HAND_WRITTEN(strcat);
CIV3_HAND_WRITTEN(strlen);
CIV3_HAND_WRITTEN(strncpy);
CIV3_HAND_WRITTEN(_NMSG_WRITE);
CIV3_HAND_WRITTEN(__crtMessageBoxA);

namespace {

// Runtime errors (_NMSG_TEXT's numbers): the new line and the banner around
// a message on stderr (_RT_CRNL, _RT_BANNER).
constexpr uint32_t rt_crnl = 0xfc, rt_banner = 0xff;
// _NMSG_TEXT: {number, text} entries, as many as fit in the table's size.
constexpr uint32_t rterr_size = 8, rterr_text = 4, rterr_count = 18;
// Where messages go (__error_mode): _OUT_TO_DEFAULT, which decides by the
// kind of program, and _OUT_TO_STDERR; and a console program (__app_type).
constexpr uint32_t out_to_default = 0, out_to_stderr = 1, console_app = 1;
// The message box's program name, MAX_PATH bytes, which the message keeps
// the last 60 bytes of with its NUL; and its style, MB_OK | MB_ICONHAND |
// MB_SETFOREGROUND | MB_TASKMODAL.
constexpr uint32_t max_path = 0x104, max_progname = 0x3c, mb_style = 0x12010;
constexpr uint32_t std_error_handle = 0xFFFFFFF4u;

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }

} // namespace

// The new line and the banner around a message on stderr, with the
// debugger's hook (_adbgmsg) between them, if messages go there. Returns
// what the last call leaves in eax, or the error mode.
CIV3_CDECL(_FF_MSGBANNER) {
	constexpr uint32_t self = civ3::entries::_FF_MSGBANNER;
	c.eax = rd(c, civ3::globals::__error_mode);
	if (c.eax != out_to_stderr &&
	    (c.eax != out_to_default || rd(c, civ3::globals::__app_type) != console_app))
		return c.eax;
	civ3::call(c, civ3__NMSG_WRITE, {rt_crnl}, self + 0x21);
	c.eax = rd(c, civ3::globals::_adbgmsg);
	civ3::pop_ecx(c);
	if (c.eax) civ3::call_indirect(c, c.eax, {}, self + 0x2d);
	const uint32_t r = civ3::call(c, civ3__NMSG_WRITE, {rt_banner}, self + 0x37);
	civ3::pop_ecx(c);
	return r;
}

// Writes runtime error `n`'s text from _NMSG_TEXT (rterrs): to stderr if
// messages go there (a console program's, or __error_mode's choice), else
// in a message box with the program's name, but for the new line before a
// banner. The search for the number reads the dword after the table too,
// where it ends unfound. Returns what the last call leaves in eax, or what
// the search or the error mode left there.
CIV3_CDECL(_NMSG_WRITE) {
	constexpr uint32_t self = civ3::entries::_NMSG_WRITE;
	constexpr uint32_t table = civ3::globals::rterrs, table_end = table + rterr_count * rterr_size;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x1a4;
	const uint32_t progname = c.ebp - 0x1a4, outmsg = c.ebp - 0xa0, written = c.ebp + 8;
	c.edx = rd(c, c.ebp + 8);
	c.ecx = 0;
	c.eax = table;
	while (c.edx != rd(c, c.eax)) {
		c.eax += rterr_size;
		++c.ecx;
		if (static_cast<int32_t>(c.eax) >= static_cast<int32_t>(table_end)) break;
	}
	civ3::push(c, c.esi);
	c.esi = c.ecx << 3;
	if (c.edx == rd(c, table + c.esi)) {
		c.eax = rd(c, civ3::globals::__error_mode);
		if (c.eax == out_to_stderr ||
		    (c.eax == out_to_default && rd(c, civ3::globals::__app_type) == console_app)) {
			// WriteFile(GetStdHandle(STD_ERROR_HANDLE), text, strlen(text),
			// &written, NULL), with the count written to the argument's
			// slot.
			c.eax = written;
			c.esi = table + c.esi + rterr_text;
			civ3::push(c, 0);
			civ3::push(c, c.eax);
			civ3::push(c, rd(c, c.esi));
			c.eax = civ3::call(c, civ3_strlen, {}, self + 0x13d);
			c.ecx = civ3::pop(c);
			civ3::push(c, c.eax);
			civ3::push(c, rd(c, c.esi));
			c.eax = civ3::call_import(c, civ3::imports::GetStdHandle, {std_error_handle}, self + 0x149);
			civ3::push(c, c.eax);
			civ3::call_import(c, civ3::imports::WriteFile, {}, self + 0x150);
			c.esp += 20; // WriteFile is stdcall
		} else if (c.edx != rt_crnl) {
			c.eax = progname;
			c.eax = civ3::call_import(c, civ3::imports::GetModuleFileNameA, {0, progname, max_path}, self + 0x73);
			if (!c.eax) {
				c.eax = progname;
				civ3::call(c, civ3_strcpy, {progname, civ3::globals::str_program_name_unknown}, self + 0x88);
				civ3::pop_ecx(c);
			}
			// The program's name, or its last 59 bytes after "...".
			c.eax = progname;
			civ3::push(c, c.edi);
			civ3::push(c, c.eax);
			c.edi = progname;
			c.eax = civ3::call(c, civ3_strlen, {}, self + 0x9d) + 1;
			c.ecx = civ3::pop(c);
			if (c.eax > max_progname) {
				c.eax = progname;
				civ3::push(c, c.eax);
				c.edi = civ3::call(c, civ3_strlen, {}, self + 0xb0);
				c.eax = progname - (max_progname - 1);
				c.edi += c.eax;
				civ3::call(c, civ3_strncpy, {c.edi, civ3::globals::str_ellipsis, 3}, self + 0xca);
				c.esp += 4;
			}
			// The message is put together with every call's arguments left
			// on the stack.
			c.eax = outmsg;
			civ3::push(c, civ3::globals::str_runtime_error);
			civ3::push(c, c.eax);
			civ3::call(c, civ3_strcpy, {}, self + 0xde);
			c.eax = outmsg;
			civ3::push(c, c.edi);
			civ3::push(c, c.eax);
			civ3::call(c, civ3_strcat, {}, self + 0xeb);
			c.eax = outmsg;
			civ3::push(c, civ3::globals::str_two_newlines);
			civ3::push(c, c.eax);
			civ3::call(c, civ3_strcat, {}, self + 0xfc);
			civ3::push(c, rd(c, table + c.esi + rterr_text));
			c.eax = outmsg;
			civ3::push(c, c.eax);
			civ3::call(c, civ3_strcat, {}, self + 0x10e);
			civ3::push(c, mb_style);
			c.eax = outmsg;
			civ3::push(c, civ3::globals::str_runtime_library);
			civ3::push(c, c.eax);
			civ3::call(c, civ3___crtMessageBoxA, {}, self + 0x124);
			c.esp += 0x2c;
			c.edi = civ3::pop(c);
		}
	}
	c.esi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// MessageBoxA(owner, text, caption, type) through user32, which the runtime
// does not import: LoadLibraryA and GetProcAddress on the first call, which
// keeps the functions in globals, and the active window's last active popup
// as the owner where there is one. Returns MessageBoxA's result, or 0 if
// there is no MessageBoxA.
CIV3_CDECL(__crtMessageBoxA) {
	constexpr uint32_t self = civ3::entries::__crtMessageBoxA;
	const uint32_t text_slot = c.esp + 4, caption_slot = c.esp + 8, type_slot = c.esp + 12;
	civ3::push(c, c.ebx);
	c.ebx = 0;
	const bool loaded = rd(c, civ3::globals::pfnMessageBoxA) != 0;
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	uint32_t r = 0;
	bool found = true;
	if (!loaded) {
		c.edi = civ3::call_import(c, civ3::imports::LoadLibraryA, {civ3::globals::str_user32}, self + 0x18);
		found = c.edi != 0;
		if (found) {
			c.esi = rd(c, civ3::imports::GetProcAddress);
			c.eax = civ3::call_indirect(c, c.esi, {c.edi, civ3::globals::str_MessageBoxA}, self + 0x2c);
			rc::wr32(c.mem, civ3::globals::pfnMessageBoxA, c.eax);
			found = c.eax != 0;
		}
		if (found) {
			c.eax = civ3::call_indirect(c, c.esi, {c.edi, civ3::globals::str_GetActiveWindow}, self + 0x3d);
			rc::wr32(c.mem, civ3::globals::pfnGetActiveWindow, c.eax);
			c.eax = civ3::call_indirect(c, c.esi, {c.edi, civ3::globals::str_GetLastActivePopup}, self + 0x4a);
			rc::wr32(c.mem, civ3::globals::pfnGetLastActivePopup, c.eax);
		}
	}
	if (found) {
		c.eax = rd(c, civ3::globals::pfnGetActiveWindow);
		if (c.eax) {
			c.ebx = civ3::call_indirect(c, c.eax, {}, self + 0x5a);
			if (c.ebx) {
				c.eax = rd(c, civ3::globals::pfnGetLastActivePopup);
				if (c.eax) c.ebx = civ3::call_indirect(c, c.eax, {c.ebx}, self + 0x6c);
			}
		}
		// The arguments as the pushes read them, each from its slot.
		civ3::push(c, rd(c, type_slot));
		civ3::push(c, rd(c, caption_slot));
		civ3::push(c, rd(c, text_slot));
		civ3::push(c, c.ebx);
		r = civ3::call_indirect(c, rd(c, civ3::globals::pfnMessageBoxA), {}, self + 0x81);
		c.esp += 16; // MessageBoxA is stdcall
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	return r;
}
