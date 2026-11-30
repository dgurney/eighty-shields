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
int32_t* civ3::biq::resource::construct(Resource* r) {
	r->unread = 0;
	r->name.assign_padded(::source_literals::str_good_name.get());
	r->civilopedia_entry.assign_padded("");
	r->type = 0;
	r->appearance_ratio = 0;
	r->disappearance_probability = 0;
	r->icon = 0;
	r->required_tech = -1;
	r->food = 0;
	r->shields = 0;
	r->commerce = 0;
	return &r->food;
}

// resize(count): the array freed as one block, without destructors, and a
// new one of `count` constructed records (none for 0 or less, or if the
// allocation fails). The count is set whatever happens. Returns what the
// original leaves in eax: the last constructor's, or what the allocation or
// the free left.
void civ3::ScenarioBase::resources_resize(int32_t count) {
	ScenarioBase* s = this;
	civ3::biq::resize_records<biq::resource::construct>(s->resources, s->resource_count, count);
}

// read(stream): the record from its length on. Returns
// fseek's result.
int32_t civ3::biq::Resource::read(CrtFile* file) {
	biq::Resource* r = this;
	civ3::biq::RecordReader in(file, &r->unread);
	in.read_length();
	in.field(r->name.ptr(), sizeof(biq::Resource::name));
	in.field(r->civilopedia_entry.ptr(), sizeof(biq::Resource::civilopedia_entry));
	in.group({{&r->type, 4},
	        {&r->appearance_ratio, 4},
	        {&r->disappearance_probability, 4},
	        {&r->icon, 4},
	        {&r->required_tech, 4}});
	// The yields as one read.
	in.field(&r->food, 0xc);
	return in.finish();
}

// write(file): the record (civ3/include/civ3/game/biq/writer.h), its fields
// in the reader's order, the yields as one as it reads them. Returns
// fseek's result.
int32_t civ3::biq::Resource::write(CrtFile* file) {
	biq::Resource* r = this;
	biq::RecordWriter w(file);
	w.fields(r->name, r->civilopedia_entry, r->type, r->appearance_ratio, r->disappearance_probability,
	         r->icon, r->required_tech);
	w.field(&r->food, 0xc);
	return w.finish();
}

bool civ3::biq::Resource::is_tradable() {
	biq::Resource* r = this;
	return r->type == biq::Resource::luxury || r->type == biq::Resource::strategic;
}
bool civ3::biq::Resource::is_luxury() {
	biq::Resource* r = this;
	return r->type == biq::Resource::luxury;
}
bool civ3::biq::Resource::is_strategic() {
	biq::Resource* r = this;
	return r->type == biq::Resource::strategic;
}

