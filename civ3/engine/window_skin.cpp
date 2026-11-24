// The frame's default sprite pointers, copied in the caller's order.
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/window_skin.h"

namespace civ3::engine {

void window_frame_set_defaults(rc::Cpu& c, gaddr<const uint32_t> source) {
	if (!source.addr) return;
	const Array<Field<uint32_t>, 11> input = Bytes(c, source).at<uint32_t[11]>(0);
	const Array<Field<uint32_t>, 11> output = window_frame_defaults(c);
	// Keep the assignment order as well as the permutation: callers pass
	// a guest array and a later load can observe an earlier aliased store.
	output[0] = input[0];
	output[2] = input[1];
	output[1] = input[2];
	output[3] = input[3];
	output[4] = input[4];
	output[6] = input[5];
	output[7] = input[6];
	output[5] = input[7];
	output[9] = input[9];
	output[8] = input[10];
	output[10] = input[8];
}

} // namespace civ3::engine

CIV3_ADAPTER(window_frame_set_defaults, civ3::engine::window_frame_set_defaults);
