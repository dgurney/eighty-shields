// The resources' records: their
// constructor, the scenario's resize of their array, their reader and their
// write. The loader reads the GOOD section itself, with this reader for each
// record, and the writer writes it with the write.

#include "civ3/game/biq/writer.h"
#include "records.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(resource_construct);

namespace {

using civ3::biq::Resource;

constexpr uint32_t record_size = sizeof(Resource::Layout);

} // namespace

// The constructor: the default name and an empty entry, no tech, the rest 0.
// Returns what the original leaves in eax, the yields' address.
CIV3_THISCALL(resource_construct, 0) {
	const Resource r(c, c.ecx);
	r.unread() = 0;
	r.name() = civ3::ptr(c, civ3::globals::str_good_name);
	r.civilopedia_entry() = civ3::ptr(c, civ3::globals::ansi_empty);
	r.type() = 0;
	r.appearance_ratio() = 0;
	r.disappearance_probability() = 0;
	r.icon() = 0;
	r.required_tech() = -1;
	r.food() = 0;
	r.shields() = 0;
	r.commerce() = 0;
	return r.food().addr;
}

// resize(count): the array freed as one block, without destructors, and a
// new one of `count` constructed records (none for 0 or less, or if the
// allocation fails). The count is set whatever happens. Returns what the
// original leaves in eax: the last constructor's, or what the allocation or
// the free left.
CIV3_THISCALL(resources_resize, 1) {
	const civ3::Scenario s(c, c.ecx);
	return civ3::biq::resize_records(c, s.resources().addr, s.resource_count().addr, static_cast<int32_t>(A(0)),
	                                 record_size, civ3_resource_construct);
}

// read(stream): the record from its length on. Returns
// fseek's result.
CIV3_THISCALL(resource_read, 1) {
	const Resource r(c, c.ecx);
	civ3::biq::RecordReader in(c, A(0), r.unread().addr);
	in.read_length();
	in.field(r.name().addr, sizeof(Resource::Layout::name));
	in.field(r.civilopedia_entry().addr, sizeof(Resource::Layout::civilopedia_entry));
	in.group({{r.type().addr, 4},
	        {r.appearance_ratio().addr, 4},
	        {r.disappearance_probability().addr, 4},
	        {r.icon().addr, 4},
	        {r.required_tech().addr, 4}});
	// The yields as one read.
	in.field(r.food().addr, 0xc);
	return in.finish();
}

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order, the yields as one as it reads them. Returns
// fseek's result.
int32_t civ3::biq::resource::write(rc::Cpu& c, Resource r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.name(), r.civilopedia_entry(), r.type(), r.appearance_ratio(), r.disappearance_probability(),
	         r.icon(), r.required_tech());
	w.field(r.food().addr, 0xc);
	return w.finish();
}

bool civ3::biq::resource::is_tradable(rc::Cpu&, Resource r) {
	return r.type() == Resource::luxury || r.type() == Resource::strategic;
}
bool civ3::biq::resource::is_luxury(rc::Cpu&, Resource r) { return r.type() == Resource::luxury; }
bool civ3::biq::resource::is_strategic(rc::Cpu&, Resource r) { return r.type() == Resource::strategic; }

CIV3_ADAPTER(resource_write, civ3::biq::resource::write);
CIV3_ADAPTER(resource_is_tradable, civ3::biq::resource::is_tradable);
CIV3_ADAPTER(resource_is_luxury, civ3::biq::resource::is_luxury);
CIV3_ADAPTER(resource_is_strategic, civ3::biq::resource::is_strategic);
