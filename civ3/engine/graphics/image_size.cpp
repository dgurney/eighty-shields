// The size of a PCX image read without a surface, which the popups' pictures
// are laid out by.

#include "civ3/engine/files.h"
#include "civ3/engine/state.h"
#include "civ3/engine/pcx.h"
#include "civ3/engine/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/frame.h"
#include "civ3/raw.h"

#include <vector>

#include <cstring>

namespace civ3::engine {
namespace {

CIV3_STRING(str_pcf, ".pcf");
CIV3_STRING(str_pcg, ".pcg");

// The language's extension for a name without one: German (1) and French
// (2) art have their own; the others PCX's.
const char* extension() {
	switch (language().get()) {
	case 1: return str_pcf.get();
	case 2: return str_pcg.get();
	default: return source_literals::str_pcx.get();
	}
}

} // namespace

// image_size(path, width_out, height_out): the image's size from its
// header: 0, or 3 without a path or an output, or for what is not an 8-bit
// RLE PCX (the version and planes are not looked at), 6 where it does not
// open. The file's GetFileSize, which the original asks and drops, is left
// out.
uint32_t pcx_image_size(gaddr<const char> path, gaddr<uint32_t> width_out, gaddr<uint32_t> height_out) {
	// The mapped file and the name with its extension, where the original's
	// frame has them; the calls go below.
	civ3::storage_t<MappedFile> file_storage{};
	const MappedFile file = civ3::local_view<MappedFile>(file_storage);
	civ3::engine::mapped_file_construct(file);
	const uint32_t result = [&]() -> uint32_t {
		if (!path || !width_out || !height_out) return 3;
		const char* const source = civ3::chars(path);
		const auto length = static_cast<uint32_t>(std::strlen(source));
		std::vector<uint8_t> name_storage(static_cast<size_t>(length) + 5);
		uint8_t* const name = name_storage.data();
		civ3::copy_forward(name, reinterpret_cast<const uint8_t*>(source), length + 1);
		// A '.' but in the first byte is its extension.
		bool dotted = false;
		for (uint32_t k = length; k && !dotted; --k) dotted = name[k] == '.';
		if (!dotted) civ3::copy_forward(name + length, reinterpret_cast<const uint8_t*>(extension()), 5);
		if (!civ3::engine::mapped_file_open(file, pointer_from_host<const char>(name), civ3::MappedFile::sequential))
			return 6;
		gaddr<uint8_t> data = file.view().get();
		const char* magic = source_literals::pcx_magic.get();
		const uint32_t magic_length = static_cast<uint32_t>(std::strlen(magic));
		if (!std::strncmp(reinterpret_cast<const char*>(civ3::raw_bytes(data)), magic, magic_length))
			data += static_cast<int32_t>(magic_length + 1);
		const PcxHeader header(data.as<PcxHeader>());
		if (header.manufacturer() != civ3::PcxHeader::zsoft || header.encoding() != civ3::PcxHeader::rle) return 3;
		deref(width_out) = static_cast<uint32_t>(header.xmax()) - header.xmin() + 1;
		deref(height_out) = static_cast<uint32_t>(header.ymax()) - header.ymin() + 1;
		civ3::engine::mapped_file_close(file);
		return 0;
	}();
	civ3::engine::mapped_file_destruct(file);
	return result;
}

} // namespace civ3::engine

