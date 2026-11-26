// The resources' records: their
// constructor, the scenario's resize of their array, their reader and their
// write. The loader reads the GOOD section itself, with this reader for each
// record, and the writer writes it with the write.

#include "civ3/guest/override.h"
#include "civ3/game/biq/writer.h"
#include "records.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"

namespace {
namespace source_literals {

CIV3_STRING(str_good_name, "Good Name");

} // namespace source_literals
} // namespace


namespace {

using civ3::biq::Resource;


} // namespace

// The constructor: the default name and an empty entry, no tech, the rest 0.
// Returns what the original leaves in eax, the yields' address.
civ3::gaddr<int32_t> civ3::biq::resource::construct(rc::Cpu&, Resource r) {
	r.unread() = 0;
	r.name() = ::source_literals::str_good_name.get();
	r.civilopedia_entry() = "";
	r.type() = 0;
	r.appearance_ratio() = 0;
	r.disappearance_probability() = 0;
	r.icon() = 0;
	r.required_tech() = -1;
	r.food() = 0;
	r.shields() = 0;
	r.commerce() = 0;
	return r.food().ptr();
}

// resize(count): the array freed as one block, without destructors, and a
// new one of `count` constructed records (none for 0 or less, or if the
// allocation fails). The count is set whatever happens. Returns what the
// original leaves in eax: the last constructor's, or what the allocation or
// the free left.
uint32_t civ3::biq::resources_resize(rc::Cpu& c, Scenario s, int32_t count) {
	return civ3::biq::resize_records<resource::construct>(c, s.resources(), s.resource_count(), count);
}

CIV3_ADAPTER(resources_resize, civ3::biq::resources_resize);

// read(stream): the record from its length on. Returns
// fseek's result.
int32_t civ3::biq::resource::read(rc::Cpu& c, Resource r, gaddr<CrtFile> file) {
	civ3::biq::RecordReader in(c, file, r.unread().ptr());
	in.read_length();
	in.field(r.name().ptr(), sizeof(Resource::Layout::name));
	in.field(r.civilopedia_entry().ptr(), sizeof(Resource::Layout::civilopedia_entry));
	in.group({{r.type().ptr(), 4},
	        {r.appearance_ratio().ptr(), 4},
	        {r.disappearance_probability().ptr(), 4},
	        {r.icon().ptr(), 4},
	        {r.required_tech().ptr(), 4}});
	// The yields as one read.
	in.field(r.food().ptr(), 0xc);
	return in.finish();
}

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order, the yields as one as it reads them. Returns
// fseek's result.
int32_t civ3::biq::resource::write(rc::Cpu& c, Resource r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.name(), r.civilopedia_entry(), r.type(), r.appearance_ratio(), r.disappearance_probability(),
	         r.icon(), r.required_tech());
	w.field(r.food().ptr(), 0xc);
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

CIV3_ADAPTER(resource_construct, civ3::biq::resource::construct);
CIV3_ADAPTER(resource_read, civ3::biq::resource::read);
