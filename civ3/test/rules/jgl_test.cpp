#include "civ3/test/rules/harness.h"

#include "civ3/engine/pcx.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/flc.h"
#include "civ3/engine/native/engine_statics.h"
#include "civ3/engine/native/pcx.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "jgl/graphsy.h"
#include "jgl/sprite.h"
#include "jgl/surface.h"

#include <array>
#include <bit>
#include <string>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

constexpr int32_t width = 7, height = 5;

class TestSurface {
public:
	TestSurface() : storage_{} {
		jgl::surface::construct(view(), jgl::EngineSurface::none());
	}
	~TestSurface() { jgl::surface::destruct(view()); }

	jgl::Surface view() const { return storage_.view(); }

private:
	ScratchView<jgl::Surface> storage_;
};

class TestSprite {
public:
	TestSprite() : storage_{} {
		jgl::sprite::construct(view(), nullptr);
	}
	~TestSprite() { jgl::sprite::destruct(view()); }

	jgl::Sprite view() const { return storage_.view(); }

private:
	ScratchView<jgl::Sprite> storage_;
};

void test_file_icon_fallback(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	// The file browser asks for blank 16-by-16 icons if jackal.pcx
	// cannot be read (0x00629126, 0x0062913e, 0x00629152). The original
	// passes the screen format's zero to JGL (0x005f8c1d).
	const ScratchView<Sprite> storage{};
	const Sprite icon = engine::sprite_construct(storage.view());
	const uint32_t status = engine::sprite_create_screen(icon, 16u, 16u);
	const JglSprite drawable = drawing_sprite(icon);
	h.require(static_cast<bool>(drawable), "The fallback creates a JGL sprite");
	const gaddr<const uint32_t> format = engine::screen_pixel_format();
	h.check("screen_pixel_format", "0x0062f2d0", "icon_format", Record().add("format", deref(format).get()));
	h.check("blank_file_icon", Record().add("status", status).add("outer_width", icon.width().get())
	        .add("outer_height", icon.height().get()).add("width", drawable.width())
	        .add("height", drawable.height()).add("pitch", drawable.pitch()));
	engine::sprite_destruct(icon);
}

CIV3_RULE_TEST("jgl", "sprite_create_screen", "0x005f8be0", test_file_icon_fallback);

std::string pixels(jgl::Surface surface) {
	const Array<Field<uint8_t>, 0> indices = elements(surface.pixels().get().as<uint8_t>());
	std::string result;
	for (int32_t y = 0; y < height; ++y) {
		if (y) result += '/';
		for (int32_t x = 0; x < width; ++x) {
			const uint8_t index = indices[static_cast<uint32_t>(y * surface.pitch() + x)];
			constexpr char digits[] = "0123456789abcdef";
			result += digits[index >> 4];
			result += digits[index & 15];
		}
	}
	return result;
}

void test_indexed_surface(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	const TestSurface source{}, destination{};
	const jgl::Surface src = source.view(), dst = destination.view();
	h.require(jgl::surface::create(src, width, height, 8, 0u) == 0,
	          "Graphsy created the source DIB");
	h.require(jgl::surface::create(dst, width, height, 8, 0u) == 0,
	          "Graphsy created the destination DIB");
	const auto snapshot = [&](std::string_view function, std::string_view address, std::string_view name) {
		h.check(function, address, name, Record().add("pixels", pixels(dst)));
	};

	// The null rectangle reaches the indexed full fill. A nondefault clip
	// sends it back through the rectangular fill (0x10006440).
	dst.fill(jgl::Rect::none(), 2);
	snapshot("jgl_surface_fill_all_8", "0x10006440", "whole_surface");
	const ScratchView<jgl::Rect> clip{};
	clip->left() = 1;
	clip->top() = 1;
	clip->right() = 6;
	clip->bottom() = 4;
	h.require(dst.set_clip(clip.view()) == 0, "The interior clip is valid");
	dst.fill(jgl::Rect::none(), 4);
	snapshot("jgl_surface_fill_all_8", "0x10006440", "clipped_fill");

	// The indexed line dispatch routes straight lines to its horizontal
	// and vertical kernels. Reverse the endpoints and cross the clip.
	dst.line(6, 2, 0, 2, 7, 1u);
	snapshot("jgl_surface_hline_8", "0x10005650", "reversed_clipped");
	dst.line(5, 4, 5, 0, 8, 1u);
	snapshot("jgl_surface_vline_8", "0x10005740", "reversed_clipped");
	dst.line(0, 0, 6, 4, 9, 1u);
	snapshot("jgl_surface_line_8", "0x10005190", "clipped_diagonal");

	// Remap the palette indices within the clip (0x10002110 and
	// 0x100050a0). The rectangle extends across the whole DIB.
	std::array<char, 256> table{};
	for (uint32_t i = 0; i < table.size(); ++i) table[i] = static_cast<char>(i + 16);
	const ScratchString map(std::string_view(table.data(), table.size()));
	const jgl::Rect bounds = dst.bounds_rect();
	const uint32_t result = dst.remap(bounds, map.ptr().as<const uint8_t>());
	h.check("jgl_surface_remap", "0x10002110", "clipped_indices",
	        Record().add("status", result).add("pixels", pixels(dst)));

	// Indexed draw-behind replaces only the target's key pixels. Try each
	// width remainder to reach all four row entries at 0x10007597.
	src.fill(jgl::Rect::none(), 5);
	h.require(dst.set_clip(dst.bounds_rect()) == 0, "The original clip is restored");
	for (int32_t columns = 4; columns <= width; ++columns) {
		dst.fill(jgl::Rect::none(), 20);
		dst.line(2, 0, 2, height - 1, 9, 1u);
		const uint32_t drawn = jgl::surface::draw_behind(src, dst, 0, 0, 0, 0, columns, height, 20u);
		h.check("jgl_surface_draw_behind_8_to_8", "0x10007340", "width_" + std::to_string(columns),
		        Record().add("status", drawn).add("pixels", pixels(dst)));
	}

	// The exe's copy-keyed slot 0x88 points to the four-argument stub
	// (0x1003be40), which leaves the destination alone.
	const JglSurface engine_src = src.as<JglSurface>(), engine_dst = dst.as<JglSurface>();
	const uint32_t copied = engine_src.copy_keyed(engine_dst, 0, 0, 5);
	h.check("unimplemented_4", "0x1003be40", "keyed_copy_status",
	        Record().add("status", copied).add("pixels", pixels(dst)));

	// The rectangular indexed fill (0x10006510) has a byte tail after
	// its four-pixel bulk stores. These clips leave two and three bytes.
	for (int32_t columns : {6, 7}) {
		h.require(dst.set_clip(dst.bounds_rect()) == 0, "The full destination is writable");
		dst.fill(jgl::Rect::none(), 3);
		clip->left() = 0;
		clip->right() = columns;
		h.require(dst.set_clip(clip.view()) == 0, "The row-tail clip is valid");
		dst.fill(jgl::Rect::none(), 5);
		snapshot("jgl_surface_fill_8", "0x10006510", columns == 6 ? "two_tail_pixels" : "three_tail_pixels");
	}
}

CIV3_RULE_TEST("jgl", "jgl_surface_line_8", "0x10005190", test_indexed_surface);

void test_sprite_copy_and_blit(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	const TestSprite source{}, destination{};
	const jgl::Sprite src = source.view(), dst = destination.view();
	const jgl::Palette no_palette = jgl::Palette::none();
	const ScratchString indices(std::string_view("\x01\xfe\xff\x04\x05\xff\xfe\x08", 8));
	h.require(src.create(indices.ptr().as<const uint8_t>(), 4, 2, 8, 0, no_palette) == 0,
	          "The source sprite has two indexed rows");
	h.require(dst.create(indices.ptr().as<const uint8_t>(), 2, 1, 8, 0, no_palette) == 0,
	          "The destination owns a smaller image before the copy");
	// Slot 0x0c frees the destination's old image and copies the pixels
	// as well as the dimensions (sprite_object_copy, 0x10009eb0).
	const jgl::Sprite copied = dst.copy_from(src);
	const Array<Field<uint8_t>, 0> contents = elements(dst.pixels().get().as<uint8_t>());
	h.check("sprite_object_copy", "0x10009eb0", "replace_image",
	        Record().add("returned_self", copied == dst).add("distinct_pixels", dst.pixels().get() != src.pixels().get())
	            .add("width", dst.width().get()).add("height", dst.height().get())
	            .add("pitch", dst.pitch().get()).add("bytes", dst.bytes().get())
	            .add("first", contents[0].get()).add("last", contents[7].get()));

	const TestSurface target{};
	const jgl::Surface surface = target.view();
	h.require(jgl::surface::create(surface, width, height, 8, 0u) == 0,
	          "Graphsy created the indexed target DIB");
	// The direct blit keeps index 0xfe and leaves 0xff transparent
	// (0x10036210). A negative left edge also clips a column of each row.
	for (const int32_t x : {1, -1}) {
		surface.fill(jgl::Rect::none(), 3);
		const uint32_t status = jgl::sprite::draw_direct(dst, surface, x, 1, gaddr<jgl::Palette>{});
		h.check("sprite_blit_direct_8_to_8", "0x10036210", x < 0 ? "clip_left" : "preserve_fe",
		        Record().add("status", status).add("pixels", pixels(surface)));
	}
}

CIV3_RULE_TEST("jgl", "sprite_object_copy", "0x10009eb0", test_sprite_copy_and_blit);

void test_indexed_sprite_on_rgb555(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	const TestSprite source{}, alpha{};
	const jgl::Sprite sprite = source.view(), mask = alpha.view();
	const jgl::PaletteHolder holder = *jgl::global_palette_holder();
	h.require(holder && holder.palette(), "Graphsy has an initialized global palette");
	const jgl::Palette palette = *holder.palette();
	const ScratchString indices(std::string_view("\x80\xfe\xff\x40", 4));
	const ScratchString mask_bytes(std::string_view("\x80\xff\x00\x00", 4));
	h.require(sprite.create(indices.ptr().as<const uint8_t>(), 4, 1, 8, 0, palette) == 0,
	          "The sprite has both high key indices and opaque pixels");
	h.require(mask.create(mask_bytes.ptr().as<const uint8_t>(), 4, 1, 8, 0, palette) == 0,
	          "The mask has a coefficient per sprite pixel");
	const TestSurface target{};
	const jgl::Surface surface = target.view();
	h.require(jgl::surface::create(surface, 8, 3, 16, 0u) == 0, "Graphsy created the RGB555 target");
	const Array<Field<uint16_t>, 0> drawn = elements(surface.pixels().get().as<uint16_t>());
	const uint32_t first = static_cast<uint32_t>(surface.pitch().get()) + 1;
	const auto row = [&](uint32_t status) {
		return Record().add("status", status).add("grey", drawn[first].get())
		    .add("fe", drawn[first + 1].get()).add("ff", drawn[first + 2].get()).add("dark", drawn[first + 3].get());
	};
	constexpr int32_t background = std::bit_cast<int32_t>(0x80001234u);
	surface.fill(jgl::Rect::none(), background);
	// Both normal and solid-colour draws leave 0xfe and 0xff alone
	// (0x1000ada0 and 0x1000d120).
	h.check("both_key_indices", row(jgl::sprite::draw(sprite, surface, 1, 1, gaddr<jgl::Palette>{})));
	surface.fill(jgl::Rect::none(), background);
	constexpr int32_t key_colour = std::bit_cast<int32_t>(0x80004210u);
	h.check("sprite_blit_keyed_8_to_16", "0x1000d120", "solid_colour",
	        row(jgl::sprite::draw_keyed(sprite, surface, 1, 1, key_colour, gaddr<jgl::Palette>{})));

	// Half opacity selects the eight-sixteenths RGB555 kernel at
	// 0x10015f90. Use a background different from every palette sample.
	surface.fill(jgl::Rect::none(), background);
	h.check("sprite_blit_translucent_555_8", "0x10015f90", "half_opacity",
	        row(jgl::sprite::draw_translucent(sprite, surface, 1, 1, std::bit_cast<uint32_t>(0.5f), gaddr<jgl::Palette>{}, 0u)));

	// At mask 128 over black, adding one to the mask changes the first
	// grey pixel after RGB555 quantization (0x10009b20).
	surface.fill(jgl::Rect::none(), 0);
	h.check("sprite_blit_masked", "0x10009b20", "mask_rounding",
	        row(jgl::sprite::draw_masked(sprite, mask, surface, 1, 1, gaddr<jgl::Palette>{})));
}

CIV3_RULE_TEST("jgl", "sprite_blit_8_to_16", "0x1000ada0", test_indexed_sprite_on_rgb555);

void test_rgb555_sprite(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	const TestSprite source{};
	const jgl::Sprite sprite = source.view();
	const ScratchString rgb555(std::string_view("\x01\x00\xff\x00\x02\x00\x03\x00", 8));
	const uint32_t made = sprite.create(rgb555.ptr().as<const uint8_t>(), 4, 1, 16, 0, jgl::Palette::none());
	h.require(made == 0, "Graphsy created the RGB555 sprite");
	// 0x10009f50 allocates eight bytes for four RGB555 pixels but copies
	// four bytes from the supplied image. Inspect only those first two pixels.
	const Array<Field<uint16_t>, 0> sprite_pixels = elements(sprite.pixels().get().as<uint16_t>());
	h.check("rgb555_copied_prefix",
	        Record().add("bits", sprite.bits().get()).add("pitch", sprite.pitch().get())
	            .add("bytes", sprite.bytes().get()).add("first", sprite_pixels[0].get()).add("second", sprite_pixels[1].get()));

	const TestSurface target{};
	const jgl::Surface surface = target.view();
	h.require(jgl::surface::create(surface, 2, 1, 16, 0u) == 0,
	          "Graphsy created the RGB555 target DIB");
	surface.fill(jgl::Rect::none(), 0);
	const Array<Field<uint16_t>, 0> drawn = elements(surface.pixels().get().as<uint16_t>());
	// The shade table uses byte offset (source << 16) | target (0x1000a740).
	// The destination clips the sprite to its two initialized source pixels.
	constexpr uint32_t shade_one_over_zero = (1u << 16) / sizeof(uint16_t);
	const ScratchString table((shade_one_over_zero + 1) * sizeof(uint16_t));
	const gaddr<uint16_t> shades = table.mut_ptr().as<uint16_t>();
	elements(shades)[shade_one_over_zero] = 0x1234;
	const uint32_t shaded = jgl::sprite::draw_shaded(sprite, surface, 0, 0, shades.as<const uint16_t>(), gaddr<jgl::Palette>{});
	h.check("sprite_blit_shaded_16", "0x1000a740", "table_lookup_and_key",
	        Record().add("status", shaded).add("first", drawn[0].get()).add("second", drawn[1].get()));

	// The 16-bit filter (0x1000aa40) leaves the shaded pixels alone.
	const uint32_t filtered = jgl::sprite::draw_filtered(sprite, surface, 0, 0, shades.as<const uint16_t>(), gaddr<jgl::Palette>{});
	h.check("sprite_blit_unsupported_16", "0x1000aa40", "preserve_pixels",
	        Record().add("status", filtered).add("first", drawn[0].get()).add("second", drawn[1].get()));
}

CIV3_RULE_TEST("jgl", "sprite_object_make_16", "0x10009f50", test_rgb555_sprite);

void test_rgb565_table(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	const jgl::PaletteHolder holder = *jgl::global_palette_holder();
	h.require(holder && holder.palette(), "Graphsy has an initialized global palette");
	const jgl::Palette palette = *holder.palette();
	// The RGB565 lookup comes through slot 0x1c (0x1003d420). Use the live
	// palette, which has separate RGB555 and RGB565 tables (0x1003d190).
	const Array<Field<uint16_t>, 0> rgb565 = elements(palette.rgb565_table());
	const Array<Field<uint16_t>, 0> rgb555 = elements(palette.rgb555_table());
	h.check("live_palette",
	        Record().add("565_42", rgb565[42].get()).add("565_100", rgb565[100].get()).add("565_255", rgb565[255].get())
	            .add("555_42", rgb555[42].get()).add("555_100", rgb555[100].get()).add("555_255", rgb555[255].get()));
}

CIV3_RULE_TEST("jgl", "palette_rgb565_table", "0x1003d420", test_rgb565_table);

void test_window_messages(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	const jgl::Graphsy graphsy = *jgl::graphsy_object();
	const uint32_t window = graphsy.window();
	h.require(window != 0, "Graphsy owns the game window");
	// hit_test forwards a screen point to the live event sink (0x1003cde0).
	constexpr uint32_t center_point = (240u << 16) | 320u;
	const uint32_t hit = jgl::window::procedure(window, jgl::message::hit_test, 0, center_point);
	h.check("client_point", Record().add("part", hit));

	// The window ignores WM_COPYDATA in the game, whose constructor
	// leaves Graphsy's copy callback unset (0x1003c720, 0x1003cec0).
	const platform::window::CopyData payload{};
	platform::window::Message message{window, jgl::message::copy_data, window};
	message.copy_data = &payload;
	const uint32_t copied = jgl::window::dispatch(message);
	h.check("graphsy_on_copy_data", "0x1003cec0", "no_callback", Record().add("status", copied));

	// WM_PALETTECHANGED carries the window that realized the palette.
	// 0x1003cc50 returns immediately when it is Graphsy's own window.
	const uint32_t result = jgl::window::on_palette_changed(window, window);
	h.check("graphsy_on_palette_changed", "0x1003cc50", "own_window",
	        Record().add("returned_window", result == window));
}

CIV3_RULE_TEST("jgl", "graphsy_on_hit_test", "0x1003cde0", test_window_messages);

class TestDrawingSurface {
public:
	explicit TestDrawingSurface() : storage_() {
		engine::surface_construct(view());
	}
	~TestDrawingSurface() { engine::surface_destruct(view()); }

	Surface view() const { return storage_.view(); }

private:
		ScratchView<Surface> storage_;
};

std::string drawing_pixels(Surface surface, uint32_t bits) {
	constexpr char digits[] = "0123456789abcdef";
	std::string result;
	for (uint32_t y = 0; y < static_cast<uint32_t>(height); ++y) {
		if (y) result += '/';
		for (uint32_t x = 0; x < static_cast<uint32_t>(width); ++x) {
			const uint32_t pixel = engine::surface_get_pixel(surface, x, y);
			for (uint32_t shift = bits; shift != 0; shift -= 4) result += digits[(pixel >> (shift - 4)) & 15u];
		}
	}
	return result;
}

void test_dotted_frames(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	const ScratchView<Clip> rectangle{};
	rectangle->left() = 1;
	rectangle->top() = 1;
	rectangle->right() = 6;
	rectangle->bottom() = 4;
	for (const uint32_t bits : {8u, 16u}) {
		const TestDrawingSurface fixture;
		const Surface surface = fixture.view();
		h.require(engine::surface_create(surface, width, height, bits) == 0,
		          "Civ3 created the drawing surface");
		engine::surface_fill(surface, 0u, 0u, width, height, 0u);
		// A radio-list row calls the rectangle wrapper at 0x00600b00,
		// whose frame dispatches dotted horizontal and vertical lines.
		const uint32_t status = engine::surface_draw_dotted_frame_rect(surface, rectangle.view(), 0x2au);
		h.check("bits_" + std::to_string(bits), Record().add("status", status)
		        .add("pixels", drawing_pixels(surface, bits)));
	}
}

void test_engine_clip(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	const TestDrawingSurface fixture;
	const Surface surface = fixture.view();
	h.require(engine::surface_create(surface, width, height, 8u) == 0,
	          "Civ3 created the indexed drawing surface");
	engine::surface_clear(surface, 1u);
	// The Foreign Advisor sets a clip by origin and size (0x005fcad0).
	// Filling a larger rectangle preserves the pixels immediately outside.
	const uint32_t clipped = engine::surface_set_clip_size(surface, 1u, 1u, 4u, 2u);
	const uint32_t filled = engine::surface_fill(surface, 0u, 0u, width, height, 2u);
	h.check("interior_clip", Record().add("clip_status", clipped).add("fill_status", filled)
	        .add("pixels", drawing_pixels(surface, 8u)));
}

void test_engine_keyed_copy(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	const TestDrawingSurface source{}, destination{};
	const Surface src = source.view(), dst = destination.view();
	h.require(engine::surface_create(src, 2u, 2u, 16u) == 0 &&
	          engine::surface_create(dst, width, height, 16u) == 0,
	          "Civ3 created the source and destination RGB555 surfaces");
	engine::surface_fill(src, 0u, 0u, 2u, 2u, 0u);
	engine::surface_fill(dst, 0u, 0u, width, height, 0x21u);
	engine::surface_fill(src, 1u, 1u, 1u, 1u, 0x3e0u);
	// sprite_draw_keyed forwards its temporary surface through this
	// entry (0x005f8570). Graphsy's keyed slot returns status 24.
	const uint32_t status = engine::surface_copy_keyed(src, dst, 2u, 1u, 0u);
	h.check("unsupported_copy", Record().add("status", status).add("pixels", drawing_pixels(dst, 16u)));
}

CIV3_RULE_TEST("jgl", "surface_draw_dotted_frame_rect", "0x00600b00", test_dotted_frames);
CIV3_RULE_TEST("jgl", "surface_set_clip_size", "0x005fcad0", test_engine_clip);
CIV3_RULE_TEST("jgl", "surface_copy_keyed", "0x005fcb50", test_engine_keyed_copy);

void test_popup_picture_size(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	struct Case {
		const char* name;
		const char* file;
	};
	// 0x0061134d reads the popup script's picture path. With no
	// extension the original tries the language's default. A script may
	// also name missing files or files without a PCX header.
	for (const Case example : {
	         Case{"explicit_extension", "Art\\file.pcx"},
	         Case{"default_extension", "Art\\file"},
	         Case{"malformed_picture", "Text\\labels.txt"},
	         Case{"missing_picture", "Art\\rule-test-missing-picture.pcx"},
	     }) {
		const ScratchString path(example.file);
		Scratch<uint32_t> width(1111u), height(2222u);
		const uint32_t status = engine::pcx_image_size(path.ptr(), width.ptr(), height.ptr());
		h.check(example.name, Record().add("status", status).add("width", width.get()).add("height", height.get()));
	}
}

CIV3_RULE_TEST("jgl", "pcx_image_size", "0x006003f0", test_popup_picture_size);

// The LC chunk's packet describes four copies of one palette index.
struct FliLineLayout {
	embed<FlcChunk> header;
	uint16_t lines;
	uint8_t packets;
	uint8_t skip_pixels;
	int8_t run;
	uint8_t colour;
};
static_assert(sizeof(FliLineLayout) == 14);

struct FliLine : View<FliLine, FliLineLayout> {
	using View::View;
	CIV3_FIELDS(header, lines, packets, skip_pixels, run, colour)
};

void test_fli_and_black_chunks(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const ScratchView<Flc> storage{};
	const Flc flc = engine::flc_construct(storage.view());
	const FlcPlayer player = flc.as<FlcPlayer>();
	const Sprite sprite = player.sprite();
	constexpr uint32_t width = 4, height = 2;
	h.require(engine::sprite_create8(sprite, width, height) == 0,
	          "The animation has an indexed sprite");
	const JglSprite drawable = drawing_sprite(sprite);
	h.require(drawable && drawable.width() == width && drawable.height() == height &&
	          drawable.pitch() == width, "The four-pixel rows are contiguous");
	const Array<Field<uint8_t>, 0> pixels = elements(drawable.pixels());
	for (uint32_t i = 0; i < width * height; ++i) pixels[i] = static_cast<uint8_t>(i + 1);
	const auto indices = [&] {
		constexpr char digits[] = "0123456789abcdef";
		std::string result;
		for (uint32_t i = 0; i < width * height; ++i) {
			const uint8_t p = pixels[i];
			result += digits[p >> 4];
			result += digits[p & 15];
		}
		return result;
	};
	const ScratchView<FliLine> line{};
	const FlcChunk chunk = line->header();
	chunk.size() = sizeof(FliLineLayout);
	chunk.type() = FlcChunk::delta_fli;
	chunk.count() = 0;
	line->lines() = 1;
	line->packets() = 1;
	line->skip_pixels() = 0;
	line->run() = -4;
	line->colour() = 9;
	// The original animation dispatcher (0x00601690) calls the
	// FLI delta entry at 0x00601705 for this line packet.
	const uint32_t delta = engine::flc_chunk(flc, chunk, player, Sprite::none());
	h.check("fli_delta_keeps_frame", Record().add("status", delta).add("pixels", indices()));

	// A black chunk has only its header. The original BLACK handler
	// clears the sprite that the animation would otherwise keep.
	chunk.size() = FlcChunk::data;
	chunk.type() = FlcChunk::black;
	const uint32_t black = engine::flc_chunk(flc, chunk, player, Sprite::none());
	h.check("flc_black", "0x00601b10", "black_chunk_clears_frame",
	        Record().add("status", black).add("pixels", indices()));
	engine::flc_destruct(player);
}

CIV3_RULE_TEST("jgl", "flc_delta_fli", "0x005f9870", test_fli_and_black_chunks);

// The default font's metrics (font_object_create, 0x1003c270, writes them
// into the exe's font when the start-up makes its fonts): the baseline is
// the ascent less the internal leading.
void test_font_metrics(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const DrawingFont font = *default_font_ptr();
	h.require(font != 0, "The start-up made the default font");
	h.check("default_font", Record().add("line", font.line_height().get()).add("baseline", font.baseline_height().get())
	        .add("internal", font.internal_leading().get()).add("ascent", font.ascent().get())
	        .add("descent", font.descent().get()));
}

CIV3_RULE_TEST("jgl", "font_object_create", "0x1003c270", test_font_metrics);

} // namespace
