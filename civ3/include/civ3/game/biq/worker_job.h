// The scenario's TFRM records, the workers' jobs: mines, roads, airfields
// and the others.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

struct WorkerJobLayout {
	uint32_t unread;                   // 0x00, of the record's length, the bytes not read
	char name[32];                     // 0x04
	char civilopedia_entry[32];        // 0x24
	int32_t turns;                     // 0x44, 1 from the constructor
	int32_t required_tech;             // 0x48, a TECH index or -1
	int32_t required_resources[2];     // 0x4c, GOOD indices or -1, one field of the reader's
	char order[32];                    // 0x54
};
static_assert(offsetof(WorkerJobLayout, name) == 0x04);
static_assert(offsetof(WorkerJobLayout, civilopedia_entry) == 0x24);
static_assert(offsetof(WorkerJobLayout, turns) == 0x44);
static_assert(offsetof(WorkerJobLayout, required_tech) == 0x48);
static_assert(offsetof(WorkerJobLayout, required_resources) == 0x4c);
static_assert(offsetof(WorkerJobLayout, order) == 0x54);
static_assert(sizeof(WorkerJobLayout) == 0x74);

struct WorkerJob : View<WorkerJob, WorkerJobLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("TFRM");
	CIV3_FIELDS(unread, name, civilopedia_entry, turns, required_tech, required_resources, order)

	// The jobs the loader allocates, whatever the file's count: more than
	// that only reports an error, and the reader reads them past the array.
	static constexpr int32_t count = 13;
	// The jobs of a file before 11.15 whose three the loader adds.
	static constexpr int32_t count_before_11_15 = 10;
	enum Job : int32_t {
		mine, irrigation, fortress, road, railroad, plant_forest, clear_forest, clear_wetlands, clear_damage,
		airfield, radar_tower, outpost, barricade,
	};
};

namespace worker_job {

WorkerJob construct(rc::Cpu& c, WorkerJob r);
int32_t read(rc::Cpu& c, WorkerJob r, gaddr<CrtFile> file);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(rc::Cpu& c, WorkerJob r, gaddr<CrtFile> file);

} // namespace worker_job

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::worker_job::write, biq_worker_job_write);
CIV3_NATIVE(thiscall, civ3::biq::worker_job::construct, biq_worker_job_construct);
CIV3_NATIVE(thiscall, civ3::biq::worker_job::read, biq_worker_job_read);
