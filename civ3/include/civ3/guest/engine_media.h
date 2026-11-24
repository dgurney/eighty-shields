// ABI state still observed by the original media routines or their callers.
#pragma once

#include "civ3/guest/frame.h"

namespace civ3::media_abi {

inline uint32_t last_result(const rc::Cpu& c) { return c.eax; }
inline bool forward_strings(const rc::Cpu& c) { return !c.df; }

// flc_load keeps ECX and EDX (kept.toml). The file destructor call leaves
// its dispatch table in EDX on paths where the destructor preserves it.
inline void flc_load_data(rc::Cpu& c, uint32_t data) { c.ecx = data; }
inline void flc_load_context(rc::Cpu& c, uint32_t data, uint32_t file) {
	c.ecx = data;
	c.edx = file;
}
inline void flc_load_dispatch(rc::Cpu& c, uint32_t table) { c.edx = table; }

// pcx_decode (0x00600220) restores three registers after calling a decoder.
class PcxCaller {
public:
	explicit PcxCaller(const rc::Cpu& c) : bx_(c.ebx), bp_(c.ebp), si_(c.esi) {}

	void restore(rc::Cpu& c) const {
		c.ebx = bx_;
		c.ebp = bp_;
		c.esi = si_;
	}

private:
	uint32_t bx_, bp_, si_;
};

// In pcx_decode8 a negative palette index can target the saved registers.
// Restore their actual frame values even when the palette load writes them.
class PcxPaletteSpill {
public:
	explicit PcxPaletteSpill(const rc::Cpu& c)
	    : bx_(Frame(c).local<uint32_t>(0x4c4)), bp_(Frame(c).local<uint32_t>(0x4c8)),
	      si_(Frame(c).local<uint32_t>(0x4cc)), di_(Frame(c).local<uint32_t>(0x4d0)) {
		bx_.set(c.ebx);
		bp_.set(c.ebp);
		si_.set(c.esi);
		di_.set(c.edi);
	}

	void restore(rc::Cpu& c) const {
		c.ebx = bx_.get();
		c.ebp = bp_.get();
		c.esi = si_.get();
		c.edi = di_.get();
	}

private:
	Local<uint32_t> bx_, bp_, si_, di_;
};

} // namespace civ3::media_abi
