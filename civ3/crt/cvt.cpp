// The C runtime's conversions of text to doubles (MSVC 6's fltintrn), for
// atof, and the setup of printf's and scanf's floating-point conversions.
//
// Every digit comes from the 12-byte arithmetic of ld12.cpp
// (__strgtold12), never from the host. The doubles pass through the x87
// model as the originals' fld and fstp do, which quiets a signalling NaN.
// Later code reads nothing of these functions' frames or of the ecx and edx
// they leave but three bytes of GOG's atof (tools/recomp/data/kept.json),
// so they keep only those, but call at the originals' depths and keep the
// locals whose addresses they pass on where the originals have them.

#include "c_locale.h"

CIV3_HAND_WRITTEN(__strgtold12);
CIV3_HAND_WRITTEN(_ld12tod);
CIV3_HAND_WRITTEN(_fltin2);
CIV3_HAND_WRITTEN(strlen);

namespace {

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }

} // namespace

// Fills printf's and scanf's table of conversions (_cfltcvt_tab), which
// holds _fptrap's address, a runtime error, until a program that uses
// floating point runs this: _cfltcvt, _cropzeros, _fassign, _forcdecpt,
// _positive and _cfltcvt again (_cldcvt, for long doubles).
CIV3_CDECL(_cfltcvt_init) {
	const uint32_t tab = civ3::globals::_cfltcvt_tab;
	wr32(c, tab, civ3::entries::_cfltcvt);
	wr32(c, tab + 4, civ3::entries::_cropzeros);
	wr32(c, tab + 8, civ3::entries::_fassign);
	wr32(c, tab + 0xC, civ3::entries::_forcdecpt);
	wr32(c, tab + 0x10, civ3::entries::_positive);
	wr32(c, tab + 0x14, civ3::entries::_cfltcvt);
	return civ3::entries::_cfltcvt;
}

// The number at str in the _flt flt (atof's): flags (0x200 no digits, 0x80
// overflow, 0x100 underflow), the bytes read and the double at 0x10.
CIV3_CDECL(_fltin2) {
	// Below the saved ebp, the LDOUBLE, the double and the end of the
	// number, and the saved ebx, esi and edi.
	constexpr uint32_t depth = 0x28;
	const uint32_t ld = c.esp - 0x1C, d = c.esp - 0x10, end = c.esp - 8;
	const uint32_t status = civ3::call_at(c, depth, civ3___strgtold12, {ld, end, A(1), 0, 0, 0, 0});
	uint32_t flags = 0;
	if (status & 4) {
		flags = 0x200;
		wr32(c, d, 0);
		wr32(c, d + 4, 0);
	} else {
		const uint32_t r = civ3::call_at(c, depth, civ3__ld12tod, {ld, d});
		if (status & 2 || r == 1) flags = 0x80;
		if (status & 1 || r == 2) flags |= 0x100;
	}
	const uint32_t flt = A(0), read = rd32(c, end) - A(1);
	rc::fpush(c, rc::ldf64(c.mem, d));
	wr32(c, flt, flags);
	rc::wrf64(c.mem, flt + 0x10, FST(0));
	rc::fpop(c);
	wr32(c, flt + 4, read);
	return flt;
}

// The number at the start of str, after white space, as a double on the x87
// stack (0.0 for none).
CIV3_CDECL_X87(atof) {
	// Below the saved ebp, the _flt, and the saved esi.
	const uint32_t flt = c.esp - 0x1C;
	uint32_t p = A(0);
	while (civ3::crt::ctype_byte(c, rd8(c, p)) & civ3::crt::space) ++p;
	// The original pushes _fltin2's last two arguments before it calls
	// strlen; later code reads GOG's.
	const uint32_t len = civ3::call_at(c, 0x28, civ3_strlen, {p});
	const uint32_t r = civ3::call_at(c, 0x20, civ3__fltin2, {flt, p, len, 0, 0});
	rc::fpush(c, rc::ldf64(c.mem, r + 0x10));
}
