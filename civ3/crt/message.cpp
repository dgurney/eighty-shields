// The C runtime's runtime error messages (MSVC 6, multithreaded): the
// texts of _NMSG_TEXT, written to stderr or shown in a message box with the
// program's name, through user32's MessageBoxA, which the runtime finds at
// run time.
//
// Later code reads nothing of their frames, but they call at the original's
// depths, with the registers that user32's functions save there, and keep
// the buffers whose addresses they pass where the original's frame has
// them.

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
	const uint32_t mode = rd(c, civ3::globals::__error_mode);
	if (mode != out_to_stderr && (mode != out_to_default || rd(c, civ3::globals::__app_type) != console_app))
		return mode;
	civ3::call(c, civ3__NMSG_WRITE, {rt_crnl});
	if (const uint32_t hook = rd(c, civ3::globals::_adbgmsg)) civ3::call_indirect(c, hook);
	return civ3::call(c, civ3__NMSG_WRITE, {rt_banner});
}

// Writes runtime error `n`'s text from _NMSG_TEXT (rterrs): to stderr if
// messages go there (a console program's, or __error_mode's choice), else
// in a message box with the program's name, but for the new line before a
// banner. The search for the number reads the dword after the table too,
// where it ends unfound. Returns what the last call leaves in eax, or the
// entry where the search ended unfound, or the error mode.
CIV3_CDECL(_NMSG_WRITE) {
	constexpr uint32_t table = civ3::globals::rterrs, table_end = table + rterr_count * rterr_size;
	const uint32_t n = A(0);
	uint32_t entry = table;
	while (rd(c, entry) != n) {
		entry += rterr_size;
		if (static_cast<int32_t>(entry) >= static_cast<int32_t>(table_end)) break;
	}
	if (rd(c, entry) != n) return entry;
	const uint32_t text = rd(c, entry + rterr_text);
	const uint32_t mode = rd(c, civ3::globals::__error_mode);
	if (mode == out_to_stderr || (mode == out_to_default && rd(c, civ3::globals::__app_type) == console_app)) {
		// WriteFile(GetStdHandle(STD_ERROR_HANDLE), text, strlen(text),
		// &written, NULL), with the count written to the argument's slot.
		// The original pushes WriteFile's arguments around the other calls.
		const uint32_t written = c.esp + 4;
		const uint32_t length = civ3::call_at(c, 0x1b4, civ3_strlen, {text});
		const uint32_t handle =
			civ3::call_indirect_at(c, 0x1bc, rd(c, civ3::imports::GetStdHandle), {std_error_handle});
		return civ3::call_indirect_at(c, 0x1ac, rd(c, civ3::imports::WriteFile), {handle, text, length, written, 0});
	}
	if (n == rt_crnl) return mode;
	// The buffers of the program's name and of the message, in the
	// original's frame.
	const uint32_t progname = c.esp - 0x1a8, outmsg = c.esp - 0xa4;
	if (!civ3::call_indirect_at(c, 0x1ac, rd(c, civ3::imports::GetModuleFileNameA), {0, progname, max_path}))
		civ3::call_at(c, 0x1ac, civ3_strcpy, {progname, civ3::globals::str_program_name_unknown});
	// The program's name, or its last 59 bytes after "...".
	uint32_t name = progname;
	if (civ3::call_at(c, 0x1b0, civ3_strlen, {progname}) + 1 > max_progname) {
		name = progname + civ3::call_at(c, 0x1b0, civ3_strlen, {progname}) - (max_progname - 1);
		civ3::call_at(c, 0x1b4, civ3_strncpy, {name, civ3::globals::str_ellipsis, 3});
	}
	// The message is put together with every call's arguments left on the
	// stack.
	civ3::call_at(c, 0x1b0, civ3_strcpy, {outmsg, civ3::globals::str_runtime_error});
	civ3::call_at(c, 0x1b8, civ3_strcat, {outmsg, name});
	civ3::call_at(c, 0x1c0, civ3_strcat, {outmsg, civ3::globals::str_two_newlines});
	civ3::call_at(c, 0x1c8, civ3_strcat, {outmsg, text});
	// The original holds its ebp frame, the entry's offset in the table in
	// esi and the name in edi.
	const civ3::Holding ebp = civ3::frame_pointer(c);
	const civ3::Holding esi(c, &rc::Cpu::esi, entry - table), edi(c, &rc::Cpu::edi, name);
	return civ3::call_at(c, 0x1d0, civ3___crtMessageBoxA, {outmsg, civ3::globals::str_runtime_library, mb_style});
}

// MessageBoxA(owner, text, caption, type) through user32, which the runtime
// does not import: LoadLibraryA and GetProcAddress on the first call, which
// keeps the functions in globals, and the active window's last active popup
// as the owner where there is one. Returns MessageBoxA's result, or 0 if
// there is no MessageBoxA. Its calls are from below three saved registers,
// with the owner (0 until there is one) in ebx and, if it loads user32, the
// module in edi and GetProcAddress in esi, as the original holds them.
CIV3_CDECL(__crtMessageBoxA) {
	constexpr uint32_t depth = 12;
	const civ3::Holding ebx(c, &rc::Cpu::ebx, 0), esi(c, &rc::Cpu::esi, c.esi), edi(c, &rc::Cpu::edi, c.edi);
	if (!rd(c, civ3::globals::pfnMessageBoxA)) {
		const uint32_t user32 = c.edi =
			civ3::import_at(c, depth, civ3::imports::LoadLibraryA, {civ3::globals::str_user32});
		if (!user32) return 0;
		const uint32_t get_proc = c.esi = rd(c, civ3::imports::GetProcAddress);
		const uint32_t message_box = civ3::call_indirect_at(c, depth, get_proc, {user32, civ3::globals::str_MessageBoxA});
		rc::wr32(c.mem, civ3::globals::pfnMessageBoxA, message_box);
		if (!message_box) return 0;
		rc::wr32(c.mem, civ3::globals::pfnGetActiveWindow,
		         civ3::call_indirect_at(c, depth, get_proc, {user32, civ3::globals::str_GetActiveWindow}));
		rc::wr32(c.mem, civ3::globals::pfnGetLastActivePopup,
		         civ3::call_indirect_at(c, depth, get_proc, {user32, civ3::globals::str_GetLastActivePopup}));
	}
	uint32_t owner = 0;
	if (const uint32_t get_active = rd(c, civ3::globals::pfnGetActiveWindow)) {
		owner = c.ebx = civ3::call_indirect_at(c, depth, get_active);
		if (owner) {
			if (const uint32_t get_popup = rd(c, civ3::globals::pfnGetLastActivePopup))
				owner = c.ebx = civ3::call_indirect_at(c, depth, get_popup, {owner});
		}
	}
	return civ3::call_indirect_at(c, depth, rd(c, civ3::globals::pfnMessageBoxA), {owner, A(0), A(1), A(2)});
}
