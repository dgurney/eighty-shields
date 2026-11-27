// The size of a PCX image read without a surface, which the popups' pictures
// are laid out by.

#include "civ3/engine/files.h"
#include "civ3/engine/native/pcx.h"
#include "civ3/engine/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/bytes.h"

#include <vector>

#include <cstring>

namespace civ3::engine {
namespace {

CIV3_GLOBAL(language, language, uint32_t);
CIV3_STRING(str_pcf, ".pcf");
CIV3_STRING(str_pcg, ".pcg");

// The language's extension for a name without one: German (1) and French
// (2) art have their own; the others PCX's.
Bytes extension() {
	switch (language().get()) {
	case 1: return {str_pcf.ptr()};
	case 2: return {str_pcg.ptr()};
	default: return {source_literals::str_pcx.ptr()};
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
		const Bytes source(path);
		const uint32_t length = static_cast<uint32_t>(source.str().size());
		std::vector<char> name_storage(static_cast<size_t>(length) + 5);
		const Bytes name(pointer_from_host<char>(name_storage.data()));
		name.copy_forward(source, length + 1);
		// A '.' but in the first byte is its extension.
		bool dotted = false;
		for (uint32_t k = length; k && !dotted; --k) dotted = name.at<uint8_t>(k) == '.';
		if (!dotted) (name + length).copy_forward(extension(), 5);
		if (!civ3::engine::mapped_file_open(file, name.ptr<const char>(), civ3::MappedFile::sequential))
			return 6;
		Bytes data(file.view().get());
		const char* magic = source_literals::pcx_magic.get();
		const uint32_t magic_length = static_cast<uint32_t>(std::strlen(magic));
		if (!std::strncmp(reinterpret_cast<const char*>(data.contiguous_data()), magic, magic_length))
			data = data + magic_length + 1;
		const PcxHeader header = data.at<PcxHeader>(0);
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

