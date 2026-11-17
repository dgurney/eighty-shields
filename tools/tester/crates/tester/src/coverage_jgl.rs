//! The blocks of jgl.dll's functions' originals that no state can reach, with the evidence
//! (coverage.rs): apart from the exe's table.

use super::Unreachable;

pub static JGL_EXCEPTIONS: &[Unreachable] = &[
    Unreachable {
        name: "sprite_object_make_8",
        blocks: &[
            0x1000AAD5, 0x1000AADE, 0x1000AAEA, 0x1000AAF6, 0x1000AB17, 0x1000AB2D, 0x1000AB46, 0x1000AB48, 0x1000AB52, 0x1000AB55,
            0x1000AB5E, 0x1000AB67, 0x1000AB83, 0x1000AB85, 0x1000AB89, 0x1000AB95, 0x1000AB9A, 0x1000AB9E, 0x1000ABB0, 0x1000ABC1,
            0x1000AC12, 0x1000AC29, 0x1000AC2F, 0x1000AC7F, 0x1000AC86, 0x1000AC8F,
        ],
        reason: "the trim of the new pixels' rows: behind the test of 0x10070d94 (0x1000aac8), which the image holds as 0 and nothing writes, nor holds its address (jgl::sprite_flag::trimmed)",
    },
    Unreachable {
        name: "sprite_object_make_16",
        blocks: &[
            0x10009FC8, 0x10009FD1, 0x10009FDD, 0x10009FE9, 0x1000A00A, 0x1000A020, 0x1000A039, 0x1000A043, 0x1000A054, 0x1000A05D,
            0x1000A061, 0x1000A07B, 0x1000A08C, 0x1000A091, 0x1000A099, 0x1000A0AB, 0x1000A0BD, 0x1000A110, 0x1000A128, 0x1000A12C,
            0x1000A17E, 0x1000A185, 0x1000A18E,
        ],
        reason: "the trim of the new pixels' rows: behind the test of 0x10070d94 (0x10009fbb), which the image holds as 0 and nothing writes, nor holds its address (jgl::sprite_flag::trimmed)",
    },
    Unreachable {
        name: "sprite_object_free",
        blocks: &[0x10007F51, 0x10007FA1],
        reason: "a trimmed sprite's: its count of saved bytes (flags bit 0, 0x10007f4b) and its rows' runs (+0x1c, 0x10007f9a), which only the makes' trims set and no sprite has (jgl::sprite_flag::trimmed)",
    },
    Unreachable {
        name: "sprite_object_copy",
        blocks: &[0x10009F18],
        reason: "a trimmed sprite's rows' runs copied (+0x1c, 0x10009f11), which only the makes' trims set and no sprite has (jgl::sprite_flag::trimmed)",
    },
    Unreachable {
        name: "jgl_surface_replace",
        blocks: &[0x1000209C],
        reason: "a surface of neither 8 nor 16 bits (0x10002097): create (0x10001800) makes them of 8, 16 or the display's bits, 16 (graphsy slot 0xb0; hle/src/gdi32.cpp's CreateDIBSection takes only 8 and 16), and the exe releases a surface whose create failed (civ3/engine/surface.cpp, surface_init): jgl::SurfaceFormat",
    },
    Unreachable {
        name: "jgl_surface_draw_behind_8_to_16",
        blocks: &[0x10006BCC, 0x10006BCF, 0x10006BDD],
        reason: "an RGB565 or other format (the format's +4 not 0, 0x10006bca): create (0x10001800) sets every surface's RGB555, whatever its bits (jgl::SurfaceFormat, #378)",
    },
    Unreachable {
        name: "jgl_surface_stretch_to",
        blocks: &[0x10001EFE, 0x10001F1B],
        reason: "a surface without a DC (slot 0x28 gives null, 0x10001efc and 0x10001f19): create (0x10001800) gives each surface its DC or fails, and the exe releases a surface whose create failed (civ3/engine/surface.cpp, surface_init), whose callers of slot 0x40 test its jgl surface (civ3/engine/surface_drawing.cpp); slot 0x08 takes the DC only in create, before it makes another, and in the destructor",
    },
    Unreachable {
        name: "jgl_surface_tint_16",
        blocks: &[0x10004100, 0x10004103, 0x10004112, 0x10004213, 0x10004254, 0x100042EB, 0x10004328, 0x100043A8],
        reason: "an RGB565 or other format (the format's +4 not 0, 0x100040fe) and graphsy's IsRGB565 answering 1 (0x10004211, 0x10004252, 0x100042e9, 0x10004326, 0x100043a6): create (0x10001800) sets every surface's RGB555, whatever its bits, and IsRGB565 (0x1003bf10) is `xor eax,eax; ret` (jgl::SurfaceFormat, #378)",
    },
];
