#include "platform/terrain_art.h"
#include "platform/vfs.h"
#include "platform/log.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
#include <libavutil/pixfmt.h>
}

#include <cstring>
#include <fstream>
#include <limits>
#include <memory>
#include <vector>

namespace platform::terrain_art {

namespace {

std::vector<uint8_t> load_fog() {
	constexpr std::string_view name = "C:\\Civ3\\Art\\Terrain\\FogOfWar.pcx";
	const auto path = vfs::to_install(name);
	std::ifstream file;
	if (path) file.open(*path, std::ios::binary | std::ios::ate);
	const auto size = file.tellg();
	if (size <= 0 || size > std::numeric_limits<int>::max())
		platform::fatal("cannot open base terrain art %s", name.data());

	const auto free_packet = [](AVPacket* packet) { av_packet_free(&packet); };
	const auto free_context = [](AVCodecContext* context) { avcodec_free_context(&context); };
	const auto free_frame = [](AVFrame* frame) { av_frame_free(&frame); };
	const std::unique_ptr<AVPacket, decltype(free_packet)> packet(av_packet_alloc());
	const AVCodec* codec = avcodec_find_decoder(AV_CODEC_ID_PCX);
	if (!codec) platform::fatal("FFmpeg PCX decoder is unavailable");
	const std::unique_ptr<AVCodecContext, decltype(free_context)> context(avcodec_alloc_context3(codec));
	const std::unique_ptr<AVFrame, decltype(free_frame)> frame(av_frame_alloc());
	file.seekg(0);
	if (!packet || !context || !frame || av_new_packet(packet.get(), static_cast<int>(size)) < 0 ||
	    !file.read(reinterpret_cast<char*>(packet->data), packet->size) ||
	    avcodec_open2(context.get(), codec, nullptr) < 0 ||
	    avcodec_send_packet(context.get(), packet.get()) < 0 ||
	    avcodec_receive_frame(context.get(), frame.get()) < 0)
		platform::fatal("cannot decode base terrain art %s", name.data());

	if (frame->format != AV_PIX_FMT_PAL8 || frame->width != fog_width || frame->height != fog_height)
		platform::fatal("unexpected dimensions or pixel format in %s", name.data());
	std::vector<uint8_t> indices(fog_width * fog_height);
	for (int y = 0; y < fog_height; ++y)
		std::memcpy(indices.data() + y * fog_width, frame->data[0] + y * frame->linesize[0], fog_width);
	return indices;
}

} // namespace

std::span<const uint8_t> fog_indices() {
	static const auto indices = load_fog();
	return indices;
}

} // namespace platform::terrain_art
