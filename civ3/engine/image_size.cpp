// The size of a PCX image read without a surface (docs/re/engine-drawing.md,
// "The size of an image"), which the popups' pictures are laid out by.

#include "civ3/engine/files.h"
#include "civ3/engine/pcx.h"
#include "civ3/override.h"

#include <cstring>

namespace {

// The language's extension for a name without one: German (1) and French
// (2) art have their own; the others PCX's.
uint32_t extension(const rc::Cpu& c) {
	switch (rc::rd32(c.mem, civ3::globals::language)) {
	case 1: return civ3::globals::str_pcf;
	case 2: return civ3::globals::str_pcg;
	default: return civ3::globals::str_pcx;
	}
}

} // namespace

// image_size(path, width_out, height_out): the image's size from its
// header: 0, or 3 without a path or an output, or for what is not an 8-bit
// RLE PCX (the version and planes are not looked at), 6 where it does not
// open. The file's GetFileSize, which the original asks and drops, is left
// out.
CIV3_CDECL(pcx_image_size) {
	const uint32_t path = A(0), width_out = A(1), height_out = A(2);
	// The mapped file and the name with its extension, where the original's
	// frame has them; the calls go below.
	constexpr uint32_t depth = 0x1b4;
	const civ3::MappedFile file(c, c.esp - 0x1a4);
	const uint32_t name = c.esp - 0x110;
	civ3::direct_at<civ3::engine::mapped_file_construct>(c, depth, file);
	const uint32_t result = [&]() -> uint32_t {
		if (!path || !width_out || !height_out) return 3;
		const uint32_t length = static_cast<uint32_t>(std::strlen(civ3::ptr(c, path)));
		civ3::copy_forward(c, name, path, length + 1);
		// A '.' but in the first byte is its extension.
		bool dotted = false;
		for (uint32_t k = length; k && !dotted; --k) dotted = rc::rd8(c.mem, name + k) == '.';
		if (!dotted) civ3::copy_forward(c, name + length, extension(c), 5);
		if (!civ3::direct_at<civ3::engine::mapped_file_open>(c, depth, file, civ3::gaddr<const char>(name),
		                                                     civ3::MappedFile::sequential).addr)
			return 6;
		uint32_t data = file.view().get();
		const uint32_t magic = civ3::globals::pcx_magic;
		const size_t magic_length = std::strlen(civ3::ptr(c, magic));
		if (!std::strncmp(civ3::ptr(c, data), civ3::ptr(c, magic), magic_length))
			data += static_cast<uint32_t>(magic_length) + 1;
		const civ3::PcxHeader header(c, data);
		if (header.manufacturer() != civ3::PcxHeader::zsoft || header.encoding() != civ3::PcxHeader::rle) return 3;
		rc::wr32(c.mem, width_out, static_cast<uint32_t>(header.xmax()) - header.xmin() + 1);
		rc::wr32(c.mem, height_out, static_cast<uint32_t>(header.ymax()) - header.ymin() + 1);
		civ3::direct_at<civ3::engine::mapped_file_close>(c, depth, file);
		return 0;
	}();
	civ3::direct_at<civ3::engine::mapped_file_destruct>(c, depth, file);
	return result;
}
