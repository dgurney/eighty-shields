# jgl.dll — reverse-engineering notes (OS boundary + exe interface)

All addresses are jgl.dll VAs (image base 0x10000000) unless written `exe:0x...` (Civ3Conquests.exe, base 0x400000).
"slot N / +0xNN" = vtable index N at byte offset 0xNN. "(guess)" marks inferences that are not proven by the code.

## 0. Sources, tooling, and a warning about the existing Ghidra export

- `re/exports/jgl.dll.c` (725 functions) is **missing the functions** that are only reachable through vtables:
  among others the DIB-surface `Create` (0x10001800, the only `CreateDIBSection` call), the frame
  `Present` (0x1003baa0, the only `BitBlt`), `StretchBlt` (0x10001ec0), all font methods, all message-pump
  methods and the whole display-mode code. Everything below was derived from a re-decompile with those entry
  points created: `tools/ghidra/Decompile.java <out.c> <entries.txt>` (run with `-readOnly`, so
  the project is untouched). The entry list is simply "every slot target of the vtables listed in §2 plus every
  16-byte-aligned code range that is not inside a function". The recompiler finds these
  functions itself (from jgl.dll's relocations), so its metadata needs no change.
- Build facts: linked 2004-03-17, MSVC6-era code, **static debug CRT** (`dbgheap.c`,
  `_CrtDbgReport`, `_BLOCK_TYPE_IS_VALID` asserts, 0xCD fill of fresh allocations), libpng 1.0.x + zlib 1.1.3
  inflate statically linked. jgl has its own CRT heap, separate from the exe's.
- No DirectDraw/Direct3D. Everything goes through GDI DIB sections. Window class name is `"JackalClass"`
  (internal codename "Jackal").

## 1. Architecture overview

jgl.dll exports a single factory, `get_graphsy_object_ptr()` (0x1003b290, no args, returns the object in EAX;
Ghidra types it `void`). It allocates the 0x14c-byte **graphsy** object, constructs it (0x1003b2e0) and also
stores it in two globals (`DAT_10070f30`, `DAT_10070d30`); jgl-internal code calls back into the object through
`DAT_10070d30` (e.g. surfaces ask it for the pixel format).

Subsystems (all inside jgl):

| Subsystem | Where | Notes |
|---|---|---|
| Window + message pump | graphsy slots 1-14, 72-86; WndProc 0x1003c730 | one WS_POPUP window, input forwarded to an exe "event sink" object |
| Display modes | graphsy slots 20-28 | `EnumDisplaySettingsA` list + `ChangeDisplaySettingsA(CDS_FULLSCREEN)` |
| Presentation | graphsy slot 41 (0x1003baa0) | one `BitBlt(SRCCOPY)` from the primary DIB section to the window's own DC |
| DIB surfaces | object 0x4d4 bytes, vtable 0x10068238 | `CreateDIBSection` 8/16(/24/32) bpp, top-down, BI_RGB; software drawing in 8 and 16 bpp |
| Sprites | object 0x50 bytes, vtable 0x10068440 | plain (not RLE) 8-bit-index or 16-bit pixel arrays with many special draw modes, software-only, §2.5 |
| Palettes | object 0x820 bytes, vtable 0x10068938; global `HPALETTE` | 256-entry palette + RGB555 and RGB565 lookup tables |
| Fonts/text | object 0x24 bytes, vtable 0x100688ac; surface slots 42-46 | TrueType via `CreateScalableFontResourceA`/`AddFontResourceA`, `TextOutA` on the DIB DC |
| PNG loading | surface slot 29 (0x10007bb0) | libpng, `setjmp`/`longjmp` error handling |
| PCX writing | surface slot 30 (0x100025d0 -> 0x10006700) | 8 bpp only, via a memory-mapped file (screenshots, guess) |
| Object registry | global list `DAT_10070d34` | every surface/sprite/palette/font registers itself; graphsy slot 3 destroys all of them |

There is **no PCX decoder** in jgl (only a PCX writer). Civ3's PCX art must be decoded by the exe itself.
There are **no threads** in jgl. Critical sections are initialised in surfaces, sprites and DllMain but never
entered (only CRT-internal locks are used).

### 1.1 graphsy object (0x14c bytes)

| Offset | Type | Meaning |
|---|---|---|
| +0x000 | vtable | final vtable **0x100685f8** (86 slots). The constructor first stores 0x10068750, which is the abstract base-class vtable (almost all slots are `_purecall` 0x1004deb0); the object handed to the exe ends up with 0x100685f8. |
| +0x004 | DEVMODEA (0x94) | "mode before last SetModeByIndex": filled by `EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS)` in slot 25 right before switching; restored by slot 2 (shutdown). Not initialised by the ctor (debug heap 0xCD fill) if slot 25 never ran. |
| +0x098 | DEVMODEA (0x94) | "mode before temporary switch": filled by slot 27, restored by slot 28 |
| +0x12c | int | logical width (screen width at Init, then the mode's width) |
| +0x130 | int | logical height |
| +0x134 | int | bits per pixel (8 at Init, 16 after the exe sets its mode) |
| +0x138 | HDC | window DC from `GetDC(hwnd)` (class has CS_OWNDC, never released) |
| +0x13c | - | unused |
| +0x140 | HINSTANCE | `GetModuleHandleA(NULL)` = the **exe** module (used for the class and the icon) |
| +0x144 | HWND | the main window |
| +0x148 | ptr | exe "screen" object (exe 0xcad030): vt[0] = (re)create primary surface, +4 = jgl primary surface |

jgl's `DEVMODEA` is 148 bytes (0x94), its size before Windows 2000, which Windows accepts; §3.4 has what that
means for the HLE.

Related globals: `DAT_10070f3c` = exe event-sink object (Init arg 1), `DAT_10070f34` = global memory DC
(slot 46), `DAT_10070f44` = global HPALETTE, `DAT_10070f48`/`DAT_10070f4c` = exe palette holder objects passed
to slot 48 (`*(DAT_10070f48+4)` is the default jgl palette object), `DAT_10070f38` = WM_COPYDATA hook (slot 85),
`DAT_1006c0fc/100/104` = global sprite scale (xnum, ynum, denom), default (1,1,1).

### 1.2 Display-mode lists (static objects)

- `DAT_10070ef4` (vtable 0x100685f0): +4 array, +8 capacity, +0xc count, +0x10 growth. Each entry is 5 dwords:
  `{dmPelsWidth, dmPelsHeight, dmPelsWidth (duplicated, apparently a bug), dmBitsPerPel, dmDisplayFrequency}`.
- `DAT_10070f1c` (vtable 0x100685f4): parallel array of full 0x94-byte DEVMODEA records, same indices.
- `DAT_10070f08` (vtable 0x100685ec): a third list object, unused as far as seen.

### 1.3 Error codes used across the interface

0 = OK, 1 = generic failure / not found, 2 = mode change failed or DC creation failed, 3 = bad argument /
empty clip, 4 = out of memory, 6 = file open failed, 7 = no DC / no pixel pointer, 0xd = font creation failed,
0x10 = NULL argument, 0x17 = unsupported bit depth, 0x18 = not implemented (all the `mov eax,0x18; ret N`
stubs), 0x19 = library load failed (exe side), 0x1c = `AddFontResourceA` failed.

## 2. Interfaces

### 2.1 How the exe gets and stores the object

- `exe:0x006343d0(path)`: `LoadLibraryA(path)` -> `GetProcAddress(h, "get_graphsy_object_ptr")` -> call it;
  on NULL it frees the library. Module handle in `exe:DAT_00ccd5e0`, object pointer in **`exe:DAT_00cab2cc`**.
- `exe:0x00620310("jgl.dll", "Sid Meier's Civilization III: Complete", 0x9a87, 0x8b)` loads it and, because
  flag 0x8000 is set, calls slot 1 `Init(&exe:DAT_00cacd70 /*event sink*/, title, &exe:DAT_00cad030 /*screen object*/, 0x8b /*icon resource id*/)`.
- Unload `exe:0x00634390`: slot 3 (destroy everything + delete object), then `FreeLibrary`.
- All exe calls are `call [vtbl+off]` with ECX = object (`__thiscall`, callee pops). Ghidra's exe decompile
  sometimes drops or invents arguments (e.g. it shows slot 8 called with `(2)`, slot 10 with 3 args); the `ret N`
  of the jgl implementation is authoritative and is used below.

### 2.2 graphsy vtable 0x100685f8 (86 slots)

"exe uses" = number of direct call sites `(*DAT_00cab2cc)[off]` in the exe export (calls through copies of the
pointer would be missed, none were seen). Stubs: `R0` = returns 0, `R18` = returns 0x18 (not implemented),
`nop` = returns nothing.

| # | Off | Target | Args | Function | exe uses |
|---|---|---|---|---|---|
| 0 | 0x00 | 1003b360 | 1 | scalar deleting dtor (resets vptr to base 0x10068750, frees if bit0) | 0 |
| 1 | 0x04 | 1003b400 | 4 | `Init(sink, title, screenObj, iconId)` - registers class, creates window, see §3. Returns 0 OK / 1 fail | 1 |
| 2 | 0x08 | 1003b390 | 0 | `Shutdown()`: `ChangeDisplaySettingsA(this+4, 0)`, `DestroyWindow`, `screenObj->vt[2]()`, `UnregisterClassA("JackalClass", hInst)` | 1 |
| 3 | 0x0c | 1003b2c0 | 0 | `Release()`: deletes every registered jgl object (FUN_10001410), then `delete DAT_10070f30` | 1 |
| 4 | 0x10 | 1003bea0 | 0 | `ShowWindow(hwnd, SW_SHOWNORMAL)` | 1 |
| 5 | 0x14 | 1003beb0 | 0 | `ShowWindow(hwnd, SW_HIDE)` | 0 |
| 6 | 0x18 | 1003bec0 | 0 | `ShowWindow(hwnd, SW_MINIMIZE)` | 0 |
| 7 | 0x1c | 1003bed0 | 0 | `ShowWindow(hwnd, SW_MAXIMIZE)` | 0 |
| 8 | 0x20 | 1003be80 | 0 | `GetHWND()` -> +0x144 | 20 |
| 9 | 0x24 | 1003be90 | 0 | `GetHINSTANCE()` -> +0x140 | 3 |
| 10 | 0x28 | 1003bc10 | 4 | `SetWindowPos(hwnd, NULL, x, y, cx, cy, 0)` | 1 |
| 11 | 0x2c | 1003bbd0 | 2 | `GetCursorPos` + `ScreenToClient(hwnd)` -> `*px, *py` | 2 |
| 12 | 0x30 | 1003bbb0 | 1 | `InvalidateRect(hwnd, rect /*may be NULL*/, FALSE)` | 5 |
| 13 | 0x34 | 1003bb90 | 2 | `GetLogicalSize(&w, &h)` (+0x12c, +0x130) | 0 |
| 14 | 0x38 | 1003bb70 | 1 | `GetWindowRect(hwnd, rect)` | 1 |
| 15 | 0x3c | 1003b7a0 | 0 | `GetWindowDC()` -> +0x138 | 0 |
| 16, 17 | 0x40, 0x44 | 1003be20 | 1 | R18 | 0 |
| 18 | 0x48 | 1003bf10 | 0 | R0 | 0 |
| 19 | 0x4c | 1003c6b0 | 0 | nop | 0 |
| 20 | 0x50 | 1003b7b0 | 3 | `SetModeHighestRefresh(w,h,bpp)`; always returns 0. If no match it calls slot 25 with -1, which indexes the arrays at -1 (latent bug, exe never calls this) | 0 |
| 21 | 0x54 | 1003b9b0 | 1 | `SetDesktopResMode(bpp)` = slot 22(`GetSystemMetrics(SM_CXSCREEN)`, `SM_CYSCREEN`, bpp) | 0 |
| 22 | 0x58 | 1003b870 | 3 | `SetMode(w,h,bpp)`: picks a refresh rate (rule in §3.4) and calls slot 25; 1 if no such mode | 1 |
| 23 | 0x5c | 1003b900 | 5 | `SetModeRefresh(w,h,bpp, bool noModeChange, hz)`: if `noModeChange` -> slot 24; else exact `hz` match or highest refresh; 1 if none | 1 |
| 24 | 0x60 | 1003b810 | 4 | `SetLogicalMode(w,h,bpp, bool noModeChange)`: false -> slot 22(w,h,current bpp); true -> just store w/h/bpp and call `screenObj->vt[0](w,h,bpp,1)`, **no display change** | 1 |
| 25 | 0x64 | 1003b9e0 | 1 | `SetModeByIndex(i)`: save current mode to +4, `ChangeDisplaySettingsA(&modes[i], CDS_FULLSCREEN)`, store w/h/bpp, return `screenObj->vt[0](w,h,bpp,1)`. 3 = bad index, 2 = CDS failed | 0 |
| 26 | 0x68 | 1003b560 | 0 | `EnumModes()`: rebuilds both mode lists with `EnumDisplaySettingsA(NULL, 0..n)`; returns `&DAT_10070ef4` | 0 |
| 27 | 0x6c | 1003bc40 | 2 | `PushTempMode(w,h)`: save current mode to +0x98, change to w x h at current bpp/refresh (`dmFields = DM_BITSPERPEL\|DM_PELSWIDTH\|DM_PELSHEIGHT`), CDS_FULLSCREEN. 0 OK / 2 fail. Used with (640,480) for the intro movie | 2 |
| 28 | 0x70 | 1003bcb0 | 0 | `PopTempMode()`: `ChangeDisplaySettingsA(this+0x98, CDS_FULLSCREEN)`. 0/2 | 2 |
| 29 | 0x74 | 1003bf20 | 1 | `new Font(owner)` (0x24 bytes) | 2 |
| 30 | 0x78 | 1003bf80 | 1 | `new Palette(owner)` (0x820 bytes) | 1 |
| 31 | 0x7c | 1003bff0 | 2 | `new Surface(owner, unused)` (0x4d4 bytes) | 1 |
| 32 | 0x80 | 1003c060 | 2 | `new Sprite(owner, unused)` (0x50 bytes) | 5 |
| 33 | 0x84 | 1003bde0 | 1 | R0 | 0 |
| 34-37 | 0x88-0x94 | 1003c0c0 | 1 | `Destroy(obj)` = `obj->vt[0](1)` if non-NULL; one identical slot per type, the exe uses 0x88 font, 0x8c surface, 0x90 palette, 0x94 sprite | 1 each |
| 38 | 0x98 | 1003be50 | 1 | nop | 0 |
| 39 | 0x9c | 1003c0e0 | 3 | `SetSpriteScale(xnum, ynum, denom)` -> globals 0x1006c0fc.. | 26 |
| 40 | 0xa0 | 1003c100 | 3 | `GetSpriteScale(&xnum, &ynum, &denom)` | 6 |
| 41 | 0xa4 | 1003baa0 | 1 | **`Present(RECT* r /*NULL = all*/)`** - see §4 | 1 |
| 42 | 0xa8 | 1003bee0 | 0 | `GetWidth()` +0x12c | 16 |
| 43 | 0xac | 1003bef0 | 0 | `GetHeight()` +0x130 | 9 |
| 44 | 0xb0 | 1003bf00 | 0 | `GetBpp()` +0x134 (used by surface Create when bpp = 0) | 0 |
| 45 | 0xb4 | 1003bf10 | 0 | **`IsRGB565()` -> always 0**. The exe decides 555 vs 565 with this everywhere | 759 |
| 46 | 0xb8 | 1003c130 | 0 | `CreateMemDC()`: `DAT_10070f34 = CreateCompatibleDC(NULL)`; 0 OK / 2 fail (used for font metrics) | 1 |
| 47 | 0xbc | 1003c140 | 0 | `DeleteMemDC()` | 1 |
| 48 | 0xc0 | 1003c150 | 2 | `CreateGlobalPalette(holderA, holderB)` -> FUN_1003d220, §4.5 | 1 |
| 49 | 0xc4 | 1003c170 | 0 | `DeleteGlobalPalette()`: `DeleteObject(DAT_10070f44)` | 1 |
| 50-52 | 0xc8-0xd0 | 1003bdf0 | 0 | R18 | 0 |
| 53 | 0xd4 | 1003be10 | 2 | R18 | 0 |
| 54-56 | 0xd8-0xe0 | 1003be20 | 1 | R18 | 0 |
| 57 | 0xe4 | 1003be00 | 3 | R18 | 0 |
| 58 | 0xe8 | 1003be20 | 1 | R18 | 0 |
| 59 | 0xec | 1003be10 | 2 | R18 | 0 |
| 60-63 | 0xf0-0xfc | 1003be20 | 1 | R18 | 0 |
| 64 | 0x100 | 1003be30 | 6 | R18 | 0 |
| 65 | 0x104 | 1003be40 | 4 | R18 | 0 |
| 66 | 0x108 | 1003be10 | 2 | R18 | 0 |
| 67-71 | 0x10c-0x11c | 1003be20 | 1 | R18 | 0 |
| 72 | 0x120 | 1003d850 | 0 | pump one 0x401 message (PM_REMOVE, Translate+Dispatch); 1 if one was handled | 0 |
| 73 | 0x124 | 1003d430 | 0 | `WaitIdle()`: if slot 74 returned 0, tail-jumps to `WaitMessage()` | 1 |
| 74 | 0x128 | 1003d450 | 0 | **`PumpOne()`**: `PeekMessageA(NULL,0,0,PM_REMOVE)`; msg 0x402 -> `sink->vt[13]()` (not dispatched), else Translate+Dispatch. 1 if a message was handled | 1 |
| 75 | 0x12c | 1003d4c0 | 0 | pump one *non-input* message: first hit of `PeekMessage` ranges [0,0xff], [0x109,0x1ff], [0x20b,0xffff] (PM_NOREMOVE), then removes that one | 1 |
| 76 | 0x130 | 1003d5a0 | 0 | pump one WM_PAINT | 1 |
| 77 | 0x134 | 1003d5e0 | 0 | pump one keyboard message (0x100-0x108) | 1 |
| 78 | 0x138 | 1003d750 | 0 | pump one WM_CHAR | 0 (used by WndProc) |
| 79 | 0x13c | 1003d7a0 | 0 | pump one mouse message (0x200-0x20a) | 1 |
| 80 | 0x140 | 1003d630 | 0 | pump one WM_MOUSEMOVE | 0 |
| 81 | 0x144 | 1003d680 | 0 | pump one mouse message; if it was L/RBUTTONDOWN also pump an already-queued matching BUTTONUP for the same hwnd | 0 |
| 82 | 0x148 | 1003d7f0 | 0 | discard all keyboard messages (0x100-0x108) | 1 |
| 83 | 0x14c | 1003d820 | 0 | discard all mouse messages (0x200-0x20a) | 1 |
| 84 | 0x150 | 1003d8a0 | 0 | pump all queued 0x401 messages | 1 |
| 85 | 0x154 | 1003c180 | 1 | set WM_COPYDATA hook `DAT_10070f38 = fn(wParam, lParam)` | 0 |

The abstract base vtable 0x10068750, right after it, has the same 86-slot layout; its non-pure entries are the trivial stubs.

### 2.3 Exe-side objects that jgl calls back

**Event sink** `exe:DAT_00cacd70`, vtable `exe:0x0067138c` (14 slots, all `__thiscall`):

| # | Off | exe fn | Called from (jgl) | Args |
|---|---|---|---|---|
| 0 | 0x00 | 0x6300c0 | WM_SIZE | (cx, cy) - signed 16-bit from lParam |
| 1 | 0x04 | 0x6300e0 | WM_PAINT | (RECT* rcPaint) -> exe redraws overlays, then calls graphsy `Present(rcPaint)` |
| 2 | 0x08 | 0x630100 | WM_NCHITTEST | (x, y) screen coords; **return value is returned from the WndProc** (HTCLIENT=1, HTCAPTION=2, ...) |
| 3 | 0x0c | 0x630280 | WM_KEYDOWN/SYSKEYDOWN (down=1), WM_KEYUP/SYSKEYUP (down=0) | (vk, down); exe adds shift/ctrl/alt bits from `GetKeyState` |
| 4 | 0x10 | 0x630300 | WM_CHAR | (char) |
| 5 | 0x14 | 0x630320 | WM_MOUSEMOVE | (x, y) client coords |
| 6 | 0x18 | 0x6303c0 | WM_MOUSEWHEEL | (delta, x, y) - **x,y are screen coords** (raw lParam) |
| 7 | 0x1c | 0x630410 | WM_LBUTTONDOWN (dbl=0) / WM_LBUTTONDBLCLK (dbl=1) | (dbl, x, y) |
| 8 | 0x20 | 0x630500 | WM_LBUTTONUP | (x, y) |
| 9 | 0x24 | 0x630540 | WM_RBUTTONDOWN / WM_RBUTTONDBLCLK | (dbl, x, y) |
| 10 | 0x28 | 0x6305a0 | WM_RBUTTONUP | (x, y) |
| 11 | 0x2c | 0x6305e0 | WM_ACTIVATE | (LOWORD(wParam) state, HIWORD(wParam) minimized); exe does ClipCursor on/off |
| 12 | 0x30 | 0x630620 | message 0x401 (WM_USER+1) | (wParam = exe timer/event record) |
| 13 | 0x34 | 0x630690 | message 0x402 retrieved by slot 74 | () |

**Screen object** `exe:DAT_00cad030`, vtable `exe:0x006711d0`: vt[0] `(w,h,bpp,flag)` = (re)create the primary
surface (it calls graphsy slot 31 then jgl `surface->Create(w,h,bpp,1)` and stores the jgl surface at **+4**),
vt[2] = destroy it. jgl reads `*(screenObj+4)` in `Present`.

**Ownership convention**: each jgl object stores an `owner` pointer given by the exe at creation (surface +0x80,
sprite +0xc, palette +0x80c, font +4). Destructors clear the exe's back pointer (`*(owner+4) = 0` for
surfaces/palettes). Surface PNG loading calls `owner->vt[1](w,h,bpp)` to make the exe recreate the surface.

### 2.4 Surface vtable 0x10068238 (60 slots; abstract base 0x10068328)

Surface layout (0x4d4 bytes):

| Off | Meaning |
|---|---|
| +0x00 | vtable; base-class part (object registry) |
| +0x0c | CRITICAL_SECTION (never entered) |
| +0x24 | bpp (8/16/24/32) - "pixel format" struct starts here (slot 57 returns its address) |
| +0x28 | 0 (format id: 0 = RGB555, 1 = RGB565) |
| +0x2c..+0x30 | u16 shifts R=10, G=5, B=0 |
| +0x32..+0x36 | u16 masks R=0x7c00, G=0x03e0, B=0x001f |
| +0x38, +0x3c | width, height |
| +0x40 | pitch **in pixels**: 8bpp `(w+3)&~3`, 16bpp `(w+1)&~1`, 24bpp `w+(w&1)` (wrong for a DIB, unused), 32bpp `w` |
| +0x44..+0x50 | current clip RECT (= bounds ∩ requested) |
| +0x54..+0x60 | bounds RECT {0,0,w,h} |
| +0x74, +0x78 | flag byte; palette serial last applied to the DIB colour table |
| +0x7c | palette object |
| +0x80 | owner (exe wrapper) |
| +0x84 | BITMAPINFOHEADER: biSize=0x28, biWidth=w, biHeight=**-h**, biPlanes=1, biBitCount=bpp, biCompression=BI_RGB, biClrUsed=0 (set to 0x100 in ctor, zeroed in Create) |
| +0xac | RGBQUAD[256] colour table part of the BITMAPINFO (not initialised by jgl; 0xCD debug fill) |
| +0x4ac | HRGN clip region (NULL when clip == bounds) |
| +0x4b0 | previously selected bitmap |
| +0x4b4 | HBITMAP (DIB section) |
| +0x4b8 | HDC while "DC-locked" (copy of +0x4bc) |
| +0x4bc | memory HDC (`CreateCompatibleDC(NULL)`) |
| +0x4c0 | DIB bits pointer |
| +0x4c4 | DC lock count; +0x4c8 bits lock count; +0x4cc bits pointer while locked |
| +0x4d0 | colour key, `0x80007c1f` (magenta 555 with the "direct colour" bit 31) |

| # | Off | Target | Args | Function |
|---|---|---|---|---|
| 0 | 0x00 | 100015d0 | 1 | scalar deleting dtor (releases GDI objects, unregisters) |
| 1 | 0x04 | 10001800 | 4 | **`Create(w, h, bpp /*0 = graphsy GetBpp()*/, unused)`** - §4.1 |
| 2 | 0x08 | 10001780 | 0 | `Destroy()`: reselect old bitmap, `DeleteDC`, `DeleteObject(hbm)`, `DeleteObject(hrgn)` |
| 3 | 0x0c | 10001bc0 | 2 | `PixelAddr(x, y)` (lock + address; NULL if out of range) |
| 4 | 0x10 | 10001b70 | 0 | `LockBits()` -> bits, ++count |
| 5, 7 | 0x14, 0x1c | 10002630 | 2 | aliases of slot 3 |
| 6, 8 | 0x18, 0x20 | 10002620 | 0 | aliases of slot 4 |
| 9 | 0x24 | 10001b90 | 1 | `UnlockBits(n)` |
| 10 | 0x28 | 10001b20 | 0 | **`GetDC()`** -> memory HDC, ++count (the exe also calls this and uses the HDC directly, §7) |
| 11 | 0x2c | 10001b40 | 1 | `ReleaseDC(n)` |
| 12 | 0x30 | 1003be50 | 1 | nop |
| 13 | 0x34 | 10001a40 | 1 | `SetClip(RECT*)`: clip = bounds ∩ r; `SelectClipRgn(hdc, CreateRectRgnIndirect(clip))` or `SelectClipRgn(hdc, NULL)` when clip == bounds. 3 = NULL rect, 1 = empty |
| 16 | 0x40 | 10001ec0 | 3 | **`StretchTo(dstSurf, RECT* src, RECT* dst)`**: `StretchBlt(dstDC, dst, srcDC, src, SRCCOPY)` |
| 26-28, 31, 32, 34, 36-41 | | stubs | | R18 |
| 29 | 0x74 | 10007bb0 | 4 | `LoadPNG(path, paletteObj, palStart, palCount)` - §6 setjmp |
| 30 | 0x78 | 100025d0 | 1 | `SavePCX(basename)` (appends ".pcx"; 8 bpp only, else 0x17) |
| 42 | 0xa8 | 10001d10 | 1 | `SelectFont(fontHandle)`: `SelectObject(hdc, (*fontHandle)->hfont)` |
| 43 | 0xac | 10001d40 | 0 | `SelectObject(hdc, GetStockObject(SYSTEM_FONT))` |
| 44 | 0xb0 | 10001db0 | 1 | `SetTextColor(hdc, 0x10ff0000 \| (c & 0xffff))` = `DIBINDEX(c)` (palette-index colour, for 8 bpp DIBs; the exe also uses it on 16-bpp DIBs, where GDI draws pixel 0, black, §5.3) |
| 45 | 0xb4 | 10001d70 | 3 | `SetTextColor(hdc, RGB(r, g, b))` (bytes) |
| 46 | 0xb8 | 10001de0 | 4 | `TextOutA(hdc, x, y, str, len)` |
| 47 | 0xbc | 10002600 | 1 | set colour key (+0x4d0) |
| 48 | 0xc0 | 10002610 | 0 | get colour key |
| 49 | 0xc4 | 10002640 | 0 | reset clip to bounds |
| 50 | 0xc8 | 10002650 | 1 | copy clip RECT out |
| 51 | 0xcc | 10002670 | 0 | -> &clip |
| 52 | 0xd0 | 10002680 | 1 | copy bounds RECT out |
| 53 | 0xd4 | 100026a0 | 0 | -> &bounds |
| 54 | 0xd8 | 100026b0 | 0 | width |
| 55 | 0xdc | 100026c0 | 0 | height |
| 56 | 0xe0 | 100026d0 | 0 | pitch (pixels) |
| 57 | 0xe4 | 100026e0 | 0 | -> &format (+0x24) |
| 58 | 0xe8 | 100026f0 | 0 | palette object |
| 59 | 0xec | 10001ca0 | 1 | **`SetPalette(pal)`**: if the palette serial changed, `SetDIBColorTable(dc, 0, 256, rgbquads)` |

Colour arguments of the drawing slots: bit 31 set -> low 16 bits are a raw pixel; bit 31 clear -> low 8 bits
are a palette index mapped through the surface's palette (or the global default palette) LUT: RGB555 if the
format id is 0, RGB565 if 1.

### 2.5 Software drawing (surface slots 14-25, 33, 35; sprite object)

Pure CPU code on the DIB bits. The only Win32 calls are `IntersectRect`/`EqualRect` (clipping) and the
sprite's `Initialize/DeleteCriticalSection`. The blitters keep their loop state in static globals
(`DAT_1006bdxx`/`bexx`, a row-step table at 0x1006c108), so they are **not reentrant**. That is fine because jgl is
single-threaded. Many 16-bit paths hard-code 555 (0x7c1f key, 15-bit LUT indices, 0x7c00/0x03e0 masks). Colour
arguments follow the bit-31 rule of §2.4. Arg counts come from `ret N`; Ghidra is wrong for several of them.

Surface drawing slots (`this` = surface):

| # | Off | Target | Args | Function |
|---|---|---|---|---|
| 14 | 0x38 | 10001e20 | 8 | `UnderlayBlit(dst, sx, sy, dx, dy, w, h, u8 keyIdx)`: `this` (source) must be 8 bpp. Writes the source pixel only where the dst pixel == key (16-bit dst: key = LUT[keyIdx]). 8->16 is 10006a90, 8->8 is 10007340 |
| 15 | 0x3c | 10001fa0 | 7 | `Blit(dst, sx, sy, dx, dy, w, h)`: opaque rect copy `this` -> dst, overlap-safe when dst == this. 16->16 is 10004960; 8->8 is 10007620; 8->16 through the palette LUT is 10006d20 |
| 17 | 0x44 | 10002270 | 2 | `Fill(RECT*/NULL, colour)`: solid fill (NULL = whole surface; `EqualRect(clip, bounds)` fast path) |
| 18 | 0x48 | 10002320 | 3 | `TintFill(RECT*/NULL, colour, pct)`: 16 bpp only. Per channel `dst*pct/100 + colour*(1-pct/100)`. Asks graphsy slot 45 for 565 per pixel |
| 19 | 0x4c | 10002360 | 2 | `StippleFill(RECT*/NULL, colour)`: 50% checkerboard |
| 20 | 0x50 | 100023d0 | 3 | checkerboard version of slot 18 (16 bpp) |
| 21 | 0x54 | 100022c0 | 4 | `Shade(RECT*, bgSurf, pct, u16 lut[16][32768])`: both 16 bpp. level = (int)(pct*0.01*15); p = (px == 0x7c1f ? bg px : px); px = lut[(15-level)<<15 \| p]. Clips to bounds, never unlocks (lock-count leak) |
| 22 | 0x58 | 10002070 | 3 | `ReplaceColour(RECT*, from, to)` |
| 23 | 0x5c | 10002110 | 2 | `Remap(RECT*, u8 remap[256])`: 8 bpp in-place index remap (16 bpp: silent no-op, returns 0) |
| 24 | 0x60 | 100021e0 | 9 | `DashedLine(x1, y1, x2, y2, colA, colB, lenA, lenB, phase)`: Bresenham. In 16 bpp colB is always translated with the 565 LUT (bug) |
| 25 | 0x64 | 10002160 | 6 | `Line(x1, y1, x2, y2, colour, unused)`: Bresenham, endpoints inclusive, clipped |
| 33 | 0x84 | 10002410 | 3 | `DrawAsSprite(dst, x, y)`: wraps `this` in a temporary Sprite (key = +0x4d0) and calls sprite slot 17 (keyed, globally scaled) |
| 35 | 0x8c | 100024f0 | 4 | `DrawAsSpriteShadow(dst, x, y, u16* shadeLUT)`: same wrapper, sprite slot 27 |

**Sprite object** (0x50 bytes, vtable 0x10068440, base 0x100684e8). Fields: +0x0c owner, +0x10 palette, +0x14
pixel data, +0x18 flags (bit0 = row-trimmed), +0x1c row table, +0x20 bpp, +0x24 data size, +0x28 key (0xff),
+0x2c pitch (= width), +0x30 width, +0x34 height, +0x38 CRITICAL_SECTION (never entered).

- **Not RLE.** The data is a plain w x h array of 8-bit palette indices or 16-bit pixels. A "row-trim" format
  exists (per-row u32 `{u8 leftSkip, u8 spanLen, u16 offset}`), but it is gated on the global `DAT_10070d94`. That
  global is only ever read, so it stays 0 and trimming never happens.
- Reserved indices in 8-bit sprites are hard-coded and ignore +0x28:
  - 0xff is always transparent.
  - 0xfe is transparent in the standard draws and is the "outline" pixel for slot 39.
  - 0xf8 is shadow (`dst = shadeLUT[dst]`).
  - 0xf8..0xfe are 7 shadow levels in slot 30.
  - 0xe0..0xfe are 31 shade levels in slots 34/35.
  - 0..15 are light levels in slot 33.
- Only 16-bit sprites use the +0x28 key.
- Global scale (graphsy slot 39) is used by most draws:
  - |xnum| == |ynum| == |denom| selects the fast unscaled path; negative values mirror.
  - Otherwise the scaling is nearest-neighbour 16.16 stepping. The size is computed with x87 and `_ftol`, which
    sets the FPU control word on every call.

| # | Target | Args | Function |
|---|---|---|---|
| 0 | 10007e60 | 1 | dtor |
| 1 | 10007fc0 | 6 | `Create(pixels/NULL, w, h, bpp, unused, pal)` |
| 2 | 10007f40 | 0 | free data |
| 3 | 10009eb0 | 1 | deep copy from another sprite |
| 4/5, 6/7 | | 1/0 | Set/GetPalette, Set/GetKey |
| 8, 10-13 | | 0 | data pointer, bpp, pitch, width, height |
| 14 | 10008030 | 2 | replace index `from` -> `to` (8 bpp) |
| 15 | 10008b10 | 5 | `(dst, x, y, u16 lut[65536], pal)`: 8->16, px = lut[palLUT[i]] |
| 16 | 100089d0 | 5 | `(dst, x, y, u8 remap[256], pal)` |
| 17 | 10008180 | 4 | **standard keyed draw** `(dst, x, y, pal)` (8->16, 8->8, 16->16 with key) |
| 18 | 10009950 | 6 | 50% average with a 555 tint |
| 19 | 100099c0 | 6 | colourise (brightness x tint) |
| 20 | 10009aa0 | 6 | `(maskSprite, bg, out, x, y, pal)` premultiplied mask blend |
| 21 | 10009a30 | 5 | same as 20, in place |
| 22 | 10009b20 | 5 | `(alphaSprite, dst, x, y, pal)` true alpha blend `src*(255-a)/256 + dst*(a+1)/256`; no clipping, only an overflow check (returns 0x1b) |
| 23 | 10008050 | 4 | like 17, but only 0xff is transparent |
| 24 | 10008db0 | 6 | stub, draws nothing |
| 25 / 26 | 10008ca0 / 10008be0 | 6 | remap + 0xf8 shadow (8->16 / 8->8; the 8->8 version reads an unset global table, broken) |
| 27 / 28 | 10008860 / 10008750 | 5 | colour + 0xf8 shadow (shadeLUT u16 / u8 remap) |
| 29 | 10008600 | 5 | silhouette in one colour |
| 30 | 100098f0 | 5 | colour + 7 shadow levels (lut[16][32768]) |
| 31 | 10008ee0 | 5 | shadow-only sprite |
| 32 | 10008e30 | 5 | 8->8 translucency table `blend[i<<8 \| dst]` |
| 33 | 10008fc0 | 5 | light/fog map |
| 34 | 100090e0 | 9 | scaled variant of 35 (guess: half size only) |
| 35 | 100090a0 | 6 | `(bg, out, x, y, lut, pal)` colour + 31 shade levels |
| 36 | 10009140 | 5 | broken wrapper of 35 (always returns 3) |
| 37 | 10009220 | 6 | `(dst, x, y, float alpha, pal, char skipSpecial)` translucent draw. Alpha is quantised to 1/16 with dedicated routines for 555/565. Because of a bug in the top threshold, alpha > ~0.906 draws at 15/16 |
| 38 | 10009750 | 5 | `(dst, x, y, pct, pal)`: 100 -> slot 17, 50/25 -> ordered stipple, otherwise returns 3 |
| 39 | 10008310 | 7 | `(dst, x, y, mask8Surf, u8 depth, u16 colour, pal)`: depth-masked draw with outline (guess: occlusion outline) |
| 40 | 10008490 | 6 | depth-masked draw without outline |

### 2.6 Palette object vtable 0x10068938 (9 slots; base 0x1006895c)

Layout (0x820 bytes): +0x0c `PALETTEENTRY[256]` (R,G,B,flags); +0x40c `u16[256]` RGB555 LUT; +0x60c `u16[256]`
RGB565 LUT; +0x80c owner; +0x810 serial number (random non-zero 16-bit value, regenerated on every change from
an LCG seeded with `QueryPerformanceCounter`); +0x814 serial the LUTs were built for; +0x818 LARGE_INTEGER.

Each new serial is one LCG step from the counter's low dword (1003cfb0), and the LUTs are rebuilt (1003d010) only
when the serial differs from +0x814. Two changes within one counter tick therefore keep the first change's LUTs.
The exe hits this for every map border edge: it constructs a temporary palette (`InitDefault`, the grey ramp) and
then `SetRGB`s the civilization's colours into it. With the same count both times the edge draws its colour
pixels through the grey ramp, as greys like (64,64,64). The HLE's counter is strictly increasing for this
reason.

| # | Off | Target | Args | Function |
|---|---|---|---|---|
| 0 | 0x00 | 1003cf10 | 1 | dtor |
| 1 | 0x04 | 1003d090 | 0 | `InitDefault()`: 20 Windows static colours at 0-9 / 246-255 (flag PC_NOCOLLAPSE), grey ramp `i,i,i` with flags PC_RESERVED\|PC_NOCOLLAPSE for 10..245, entries 8, 9, 246, 247 then overwritten with PC_EXPLICIT index entries (as in the HPALETTE), then new serial + LUTs |
| 2 | 0x08 | 1003cfa0 | 0 | clear serials |
| 3 | 0x0c | 1003d170 | 0 | `Animate()`: `AnimatePalette(DAT_10070f44, 10, 236, &entries[10])` (no-op if no HPALETTE) |
| 4 | 0x10 | 1003d190 | 3 | `GetRGB(dst rgb[3*n], start, n)` |
| 5 | 0x14 | 1003d1d0 | 3 | `SetRGB(src rgb[3*n], start, n)` -> new serial, rebuild LUTs |
| 6 | 0x18 | 1003d410 | 0 | -> RGB555 LUT: `(r>>3)<<10 \| (g>>3)<<5 \| b>>3` |
| 7 | 0x1c | 1003d420 | 0 | -> RGB565 LUT: `(r>>3)<<11 \| (g>>2)<<5 \| b>>3` |
| 8 | 0x20 | 1003d370 | 1 | `GetEntry(i)` -> pointer to static 3-byte RGB |

### 2.7 Font object vtable 0x100688ac (5 slots; base 0x100688c4)

Layout (0x24 bytes): +4 owner (pointer to the exe's font record; jgl writes metrics into it), +8 embedded
registry node (vtable 0x100688c0), +0x14 flags (bit0 = font file was added), +0x18 HFONT, +0x20 malloc'd ".fot"
path.

| # | Off | Target | Args | Function |
|---|---|---|---|---|
| 0 | 0x00 | 1003c6f0 | 1 | dtor |
| 1 | 0x04 | 1003c3e0 | 4 | `CreateFromFile(ttfName, faceName, height, style)` - §5 |
| 2 | 0x08 | 1003c270 | 3 | `Create(faceName, height, style)` - §5 |
| 3 | 0x0c | 1003c5b0 | 0 | `Release()`: `DeleteObject(hfont)`; if a file was added: `RemoveFontResourceA(fot)`, broadcast WM_FONTCHANGE |
| 4 | 0x10 | 1003c600 | 2 | `TextWidth(str, len)` -> `GetTextExtentPoint32A(memDC, ...).cx` (0 if str NULL) |

## 3. Window, input and display modes

### 3.1 Window class and creation (graphsy slot 1, 0x1003b400)

```
hInst = GetModuleHandleA(NULL)                         // the exe
DAT_10070f3c = sink; this->screenObj = screenObj
WNDCLASSA { style = CS_VREDRAW|CS_HREDRAW|CS_DBLCLKS|CS_OWNDC (0x2b),
            lpfnWndProc = 0x1003c730, cbClsExtra = cbWndExtra = 0, hInstance = hInst,
            hIcon = LoadIconA(hInst, MAKEINTRESOURCE(iconId /*0x8b*/)) or LoadIconA(NULL, IDI_APPLICATION),
            hCursor = NULL, hbrBackground = GetStockObject(BLACK_BRUSH), lpszMenuName = NULL,
            lpszClassName = "JackalClass" }
RegisterClassA -> 0 => return 1
hwnd = CreateWindowExA(WS_EX_APPWINDOW (0x40000), "JackalClass", title,
                       WS_POPUP|WS_CLIPSIBLINGS|WS_CLIPCHILDREN (0x86000000),   // not WS_VISIBLE
                       0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
                       NULL, NULL, hInst, NULL)           -> NULL => return 1
w = SM_CXSCREEN, h = SM_CYSCREEN, bpp = 8
hdc = GetDC(hwnd)  (kept forever; CS_OWNDC) ; SetBkMode(hdc, TRANSPARENT)
screenObj->vt[0](w, h, 8, 1)      // exe creates a first 8-bpp primary surface at desktop size
return 0
```

- No title bar, no border, no menu; `hCursor = NULL` (the exe manages the cursor itself with
  `SetCursor`/`ShowCursor`/`ClipCursor`).
- The window is never resized by jgl after a mode change. The exe later calls slot 10 (`SetWindowPos(hwnd, NULL,
  x, y, cx, cy, 0)` with its logical screen rect, `exe:0x00609d90`), and slot 4 (`ShowWindow(SW_SHOWNORMAL)`) once
  the mode is set.

### 3.2 Window procedure 0x1003c730

Coordinates are `(short)LOWORD(lParam)`, `(short)HIWORD(lParam)`. "sink[n]" = `DAT_10070f3c->vt[n]`.

| Message | Handling | Returns |
|---|---|---|
| WM_SIZE (0x05) | sink[0](cx, cy) | 0 |
| WM_ACTIVATE (0x06) | `InvalidateRect(hwnd, NULL, FALSE)`; if active and not minimised: realize palette (as WM_QUERYNEWPALETTE); sink[11](LOWORD(wParam), HIWORD(wParam)); then `DefWindowProcA(hwnd, WM_ACTIVATE, MAKELONG(state, minimized), (LPARAM)hwnd)` (note: lParam replaced by hwnd) | 0 |
| WM_PAINT (0x0f) | `BeginPaint`; if hdc != NULL: sink[1](&ps.rcPaint); `EndPaint`. The BeginPaint DC is not used for drawing; Present draws into the CS_OWNDC DC, which is the same DC with the update-region clip | 0 |
| WM_COPYDATA (0x4a) | if hook set: `return hook(wParam, lParam)` else 0 | hook result |
| WM_NCHITTEST (0x84) | `return sink[2](x, y)` (screen coords) | sink result |
| WM_KEYDOWN (0x100), WM_SYSKEYDOWN (0x104) | sink[3](vk, 1); then if `VK_NUMPAD0 <= vk <= VK_DIVIDE` (0x60-0x6f) **remove and drop** all queued WM_CHAR for this hwnd, else **dispatch** all queued WM_CHAR now (slot 78 loop). Not passed to DefWindowProc, so Alt+F4/F10/Alt menu do nothing | 0 |
| WM_KEYUP (0x101), WM_SYSKEYUP (0x105) | sink[3](vk, 0) | 0 |
| WM_CHAR (0x102) | sink[4](ch) | 0 |
| WM_SYSCOMMAND (0x112) | wParam == SC_SCREENSAVE (0xf140) or SC_MONITORPOWER (0xf170): swallowed (no masking of the low 4 bits); else DefWindowProc | 0 / DWP |
| WM_MOUSEMOVE (0x200) | sink[5](x, y) | 0 |
| WM_LBUTTONDOWN (0x201) / WM_LBUTTONDBLCLK (0x203) | sink[7](0 / 1, x, y) | 0 |
| WM_LBUTTONUP (0x202) | sink[8](x, y) | 0 |
| WM_RBUTTONDOWN (0x204) / WM_RBUTTONDBLCLK (0x206) | sink[9](0 / 1, x, y) | 0 |
| WM_RBUTTONUP (0x205) | sink[10](x, y) | 0 |
| WM_MOUSEWHEEL (0x20a) | sink[6]((short)HIWORD(wParam), x, y) with x,y **screen** coords; then also DefWindowProc | DWP |
| WM_POWERBROADCAST (0x218) | wParam == 0 (PBT_APMQUERYSUSPEND): return `BROADCAST_QUERY_DENY` (0x424d5144); otherwise same check as WM_SYSCOMMAND, then DefWindowProc | |
| WM_QUERYNEWPALETTE (0x30f) | `GetDC; SelectPalette(dc, DAT_10070f44, FALSE); RealizePalette; ReleaseDC` | 1 |
| WM_PALETTECHANGED (0x311) | if wParam != hwnd: same as above | 0 |
| 0x401 (WM_USER+1) | sink[12](wParam), then DefWindowProc | DWP |
| everything else | DefWindowProcA (WM_CLOSE -> DestroyWindow, WM_ERASEBKGND -> black brush, WM_SETCURSOR -> class cursor NULL, middle/X buttons ignored) | |

No WM_DESTROY/PostQuitMessage handling: quitting is entirely up to the exe. Message 0x402 is never seen by the
WndProc: `PumpOne` (slot 74) intercepts it after `PeekMessage` and calls sink[13]() directly.
The exe posts 0x401 (`exe:0x00620830`, `0x006207e0`, wParam = an exe event record; guess: deferred timer/async callbacks) and also posts
synthetic WM_KEYDOWN to this hwnd (`exe:0x00421b20` and others).

So, for an HLE: input reaches the exe only through these sink callbacks (plus the exe's own `GetKeyState`,
`GetAsyncKeyState`, `GetCursorPos` via slot 11). Focus/activation reaches it only via sink[11].

### 3.3 Message pumping

The exe drives the queue exclusively through slots 72-84 (`exe:0x00626830`..`0x00626a80` are thin wrappers;
most first run `exe:0x0063a5a0`, exe-side housekeeping). Main idle loop: slot 74 `PumpOne`
repeatedly, slot 73 `WaitIdle` (= `WaitMessage` when nothing was pumped). `PeekMessageA` is always called with
`hWnd = NULL` (thread messages included) except the WM_CHAR flush in the key handler and the button-up pairing
in slot 81. Every pumped message goes through `TranslateMessage` + `DispatchMessageA`. The selective pumps
(paint only, keyboard only, mouse only, "everything but input") mean the HLE's queue must support
`PeekMessage` range filters and `PM_NOREMOVE` with correct FIFO order and per-message `time`.

### 3.4 Display modes, fullscreen vs. "KeepRes"

jgl itself is always a full-screen-sized popup window; there is no windowed mode with a frame. The exe startup
(`exe:0x0056bf90`) reads `KeepRes`, `Video Mode`, `Refresh` (via `exe:FUN_00585b00`, ini-style config) and then:

| KeepRes | Video Mode | exe call | Effect |
|---|---|---|---|
| 0 | any | `Refresh == 0` ? slot 22 `SetMode(1024, 768, 16)` : slot 23 `SetModeRefresh(1024, 768, 16, 0, Refresh)` | real display mode change to 1024x768x16 |
| != 0 | 0 | same calls with (desktop w clamped to 1024..8192, desktop h clamped to 768..8192, 16) | display mode change to desktop res at 16 bpp |
| != 0 | != 0 | slot 24 `SetLogicalMode(w, h, 16, 1)` with w x h = 1024x768 (VM < 1152), 1152x864 (< 1280), 1280x1024 (< 1600) or 1600x1200 | **no** display change; desktop stays at its depth, logical screen w x h at 16 bpp |

If jgl loading/Init or this call returns non-zero, the exe silently returns from its startup routine (no error message): e.g. a missing 1024x768x16 mode means the game just exits. After success the exe queries slot 45 (`IsRGB565`, always
0 -> its colour key becomes `0x80007c1f`), gets the HWND (slot 8) for sound / force-feedback init, calls slot 4
(show) and enters its main loop.

Mode selection details:
- slots 20/22/23 re-run `EnumModes` (slot 26: `EnumDisplaySettingsA(NULL, i, &dm)` for i = 0,1,2,... until it
  fails, `dm.dmSize = 0x94`, `dmDriverExtra = 0`) and match `width`, `height`, `bpp` exactly.
- slot 22 refresh rule (enumeration order matters): walk the matching modes; a mode becomes the candidate if its
  frequency is higher than the current candidate's, except that when a mode with frequency **> 75 Hz** is found
  and a candidate already exists, the existing candidate is taken immediately. In practice: the highest rate
  <= 75 Hz if modes are enumerated in ascending frequency order, else the first (highest-so-far) match.
- slot 23: exact `hz` match if present, else highest.
- slot 25 performs the switch: `EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, this+4)` (saves the current
  mode), copies the enumerated DEVMODE, sets `dmSize = 0x94`, `dmFields = DM_BITSPERPEL|DM_PELSWIDTH|
  DM_PELSHEIGHT|DM_DISPLAYFREQUENCY` (0x5b16f2), `ChangeDisplaySettingsA(&dm, CDS_FULLSCREEN)`; non-zero
  result -> return 2. Then `screenObj->vt[0](w, h, bpp, 1)` recreates the primary surface.
- Shutdown (slot 2) calls `ChangeDisplaySettingsA(this+4, 0)`: restores the mode saved before the switch
  (dynamic, not registry). In the KeepRes+VideoMode path that DEVMODE was never filled (0xCD garbage, invalid
  dmSize), so the call fails harmlessly; an HLE should treat it as "restore desktop mode / no-op".
- The 148-byte `DEVMODEA`: slot 25 passes one with `dmSize = 148` to `ChangeDisplaySettingsA`, which the HLE
  accepts as it does 156 (any other size it takes for an unfilled `DEVMODEA` and keeps the desktop mode). Slot 27
  saves the current mode with `EnumDisplaySettingsA` into the 148 bytes at +0x98 without setting `dmSize`: the
  HLE's `EnumDisplaySettingsA` writes no further than the size the caller declares, or the fields up to
  `dmDisplayFrequency` (124 bytes, as in Wine) when it declares none. A 156-byte write would clear the logical
  width and height at +0x12c, on which the exe centres every popup (`GetWidth()`/`GetHeight()`).
- Intro movie (`exe:0x004e26a0`): slot 27 `PushTempMode(640, 480)` (same bpp/refresh, `dmFields =
  DM_BITSPERPEL|DM_PELSWIDTH|DM_PELSHEIGHT`), Bink plays into the HWND, slot 28 restores. If the switch fails the
  movie is centred in the current screen instead.
- `GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN)` is only read at Init and in slot 21 (unused by the exe), i.e. jgl
  never re-reads the desktop size after a mode change.

## 4. Rendering path at the OS boundary

### 4.1 DIB sections (surface slot 1, 0x10001800)

```
if (w < 0 || h < 0) return 3
if (w == cur.w && h == cur.h && (bpp == cur.bpp || bpp == 0)) return 0      // no-op
Destroy()
bpp = bpp ? bpp : graphsy->GetBpp() (16 after SetMode; 8 before) ; 0 -> 8
hdc = CreateCompatibleDC(NULL)                  ; NULL -> return 1
bmi.bmiHeader = {biSize 40, biWidth w, biHeight -h /*top-down*/, biPlanes 1, biBitCount bpp,
                 biCompression BI_RGB, biSizeImage 0, ppm 0/0, biClrUsed 0, biClrImportant 0}
bmi.bmiColors = 256 RGBQUADs at +0xac (whatever is there; only meaningful for 8 bpp)
hbm = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0)
   NULL -> GetLastError, FormatMessageA(...), MessageBoxA(NULL, "Unable to allocate draw-buffer; terminating program.",
           "FATAL ERROR", MB_ICONEXCLAMATION) and exit(4)  (FUN_1004df00 = CRT exit)
old = SelectObject(hdc, hbm)
pitch = see layout (8: (w+3)&~3, 16: (w+1)&~1, i.e. DWORD-aligned rows like the DIB); other bpp -> return 0x17
format = {bpp, id 0, shifts 10/5/0, masks 0x7c00/0x03e0/0x001f}           // RGB555
SetBkMode(hdc, TRANSPARENT); SetTextAlign(hdc, TA_BASELINE /*0x18; TA_LEFT|TA_NOUPDATECP*/)
bounds = clip = {0,0,w,h}; SetClip(&bounds)  -> SelectClipRgn(hdc, NULL)
```

- **16 bpp = BI_RGB = X1R5G5B5**, never BI_BITFIELDS, never 565. jgl reports 555 to the exe (slot 45 = 0) and the
  exe builds all its colour tables for 555.
- **8 bpp** surfaces are also created by the exe (e.g. `exe` creates 1024x768x8 and screen-sized x8 surfaces,
  and 128x128 / 32x32 with bpp 0). Their DIB colour table is set by `SetDIBColorTable(hdc, 0, 256, ...)` from a
  jgl palette object (surface slot 59) whenever the palette serial changed; RGBQUAD order B,G,R,0 converted from
  the palette's R,G,B.
- All surfaces are memory DCs with their own DIB; there is no shared back buffer other than the exe's primary
  surface. Pixel memory is accessed directly through `bits` (software renderer) **and** through GDI on the same
  DC (TextOutA, StretchBlt, the exe's own OpenGL and StretchBlt calls). jgl never calls `GdiFlush`; an HLE that
  renders GDI ops synchronously into the same memory is correct.
- Pitch in bytes = `pitch_pixels * bpp/8`, equal to the DIB stride for 8 and 16 bpp.

### 4.2 Presentation (graphsy slot 41 `Present(RECT* r)`, 0x1003baa0)

```
dst  = this->hdcWindow                      // GetDC(hwnd) from Init, CS_OWNDC
surf = *(screenObj + 4)                     // exe's primary surface (16 bpp after SetMode)
src  = surf->GetDC()
surf->SetPalette(*(DAT_10070f48 + 4))       // SetDIBColorTable only if the palette changed; no effect on 16 bpp
if (r == NULL)  BitBlt(dst, 0, 0, bounds.w, bounds.h, src, 0, 0, SRCCOPY)
else if (IntersectRect(&i, r, &bounds))
                BitBlt(dst, i.left, i.top, i.w, i.h, src, i.left, i.top, SRCCOPY)
surf->ReleaseDC(1)
return 0
```

- 1:1 copy, same coordinates in source and destination, ROP 0x00CC0020 (SRCCOPY), no stretching, no
  `StretchBlt` to the window, no `SetDIBitsToDevice`, no vsync/wait.
- The only exe call site of slot 41 is `exe:0x00606780(RECT*)` ("flush rect": draws last-moment overlays into
  the primary surface - software cursor / drag image via `exe:0x005f82e0`, a '^'-separated text banner - then
  calls `Present(rect)`). That routine is reached two ways, so frames reach the screen on **two paths**:
  1. **Synchronous**: 7 direct exe calls, e.g. `exe:0x00602540(x, y, w, h)` (update rect now),
     `0x00606aa0`, `0x00606b70`, `0x00609430`, `0x00609bd0`, `0x00609bf0`, `0x00609d60`. The BitBlt then
     happens immediately on the CS_OWNDC DC outside any BeginPaint (no update-region clip).
  2. **Deferred**: the exe calls slot 12 `InvalidateRect(hwnd, rect, FALSE)` (5 call sites, e.g.
     `exe:0x00602650` full screen, `0x006026e0` sub-rect); the pump dispatches WM_PAINT (slot 74 or the
     paint-only slot 76); the WndProc does `BeginPaint`, sink[1](&rcPaint) -> `exe:0x006300e0` ->
     `0x00606780(&rcPaint)` -> `Present`, then `EndPaint`. Here the BitBlt is clipped to the update region.
  An HLE should therefore treat every `BitBlt` to the window DC as "present this rect now" (it is always
  followed by more drawing, never by a flip), and coalesce for vsync if desired.
- With KeepRes + Video Mode (no display change) the window is desktop-sized (until the exe's `SetWindowPos`),
  the primary DIB is w x h x 16 and is blitted unscaled at (0,0); GDI converts 555 -> desktop format. The rest of
  the window is painted black by WM_ERASEBKGND (class brush).
- WM_ACTIVATE always invalidates the whole window, causing a full Present.
- An HLE can implement Present as "upload the 555 rect to a texture and present". The 5->8 bit expansion
  GDI uses when blitting 555 to a 32-bpp desktop is not visible in jgl; bit replication `(c5 << 3) | (c5 >> 2)`
  is the usual choice (guess: verify against a real Windows screenshot if exact colours matter).

### 4.3 Other blits

- Surface slot 16 `StretchTo(dst, srcRect, dstRect)` (0x10001ec0): `StretchBlt(dstDC, d.l, d.t, d.w, d.h,
  srcDC, s.l, s.t, s.w, s.h, SRCCOPY)` between two DIB-section memory DCs. jgl never calls `SetStretchBltMode`,
  so the DC default **BLACKONWHITE** applies (when shrinking, GDI ANDs the eliminated pixels together; when
  enlarging it replicates). Returns 0x10 for NULL args, 7 if a DC is missing. Note: the src DC is released via a
  register Ghidra could not track; the asm releases both.
- The exe itself also calls `StretchBlt(surfDC, dx, dy, w, h, surfDC2, 0, 0, w, h, SRCCOPY)` on HDCs obtained
  through surface slot 10 (screen-shake effect, `exe:0x004f0660`).
- Everything else (sprite drawing, fills, lines, colour-keyed copies, 8->16 conversion) is jgl software code
  operating on the DIB bits; it will be recompiled and needs no HLE beyond the memory itself.

### 4.4 Palettes (mostly irrelevant at 16 bpp)

- Slot 48 `CreateGlobalPalette(holderA, holderB)` (0x1003d220): deletes the old HPALETTE, mallocs a LOGPALETTE
  (`palVersion 0x300`, 256 entries): entries 0-9 and 246-255 = the 20 Windows static colours (flags 0), entries
  10-245 flags `PC_RESERVED|PC_NOCOLLAPSE` (5) with **uninitialised RGB** (debug-heap 0xCD), entries 8, 9, 246,
  247 overwritten with `PC_EXPLICIT` (2) references. `CreatePalette`; failure -> 1. Then `holderA->vt[0]()`,
  `holderB->vt[0]()` (exe callbacks), stores holderA as the default palette holder.
- The HPALETTE is only selected/realized into a temporary `GetDC(hwnd)` on WM_QUERYNEWPALETTE,
  WM_PALETTECHANGED and activation; it is never selected into the CS_OWNDC DC used by Present.
- `AnimatePalette(hpal, 10, 236, entries+10)` is palette slot 3. On a 16/32-bpp display palettes and palette
  animation have no visible effect; an HLE can make `CreatePalette`/`SelectPalette`/`RealizePalette`/
  `AnimatePalette` no-ops returning success. Any colour cycling visible in the game must therefore come from
  re-rendering through the RGB555 LUT (palette slot 6) on the CPU.

## 5. Text rendering

### 5.1 Font loading (font slot 1 `CreateFromFile(ttf, face, height, style)`, 0x1003c3e0)

```
Release()
if (!ttf || !face) return 0x10
fot = strdup(ttf); fot[strlen-4] = 0; strcat(fot, ".fot")        // "LSANS.TTF" -> "LSANS.fot"
full = GetCurrentDirectoryA(260) + "\\" + ttf                       // absolute path of the .ttf
if (!CreateScalableFontResourceA(0 /*not hidden*/, fot, full, NULL)
    && GetLastError() not in {0, ERROR_FILE_EXISTS (0x50)})  -> return 0xd
if (!AddFontResourceA(fot)) -> return 0x1c
PostMessageA(HWND_BROADCAST, WM_FONTCHANGE, 0, 0)
flags |= 1
return Create(face, height, style)
```

The exe (`exe:0x0054d3e0`) first `_chmod("LSANS.fot", 0x180)` + `_unlink`s the stale file,
then builds a font table with `exe:0x0062bbb0("LSANS.TTF", "Lucida Sans", 6, 42, 1)`: **every size 6..42 px
times every style 0..7** = 296 font objects, each via `CreateFromFile` (so `AddFontResourceA` of the same .fot
296 times, and the same number of WM_FONTCHANGE broadcasts). Fallback/default font:
`Create("Times New Roman", 12, 1 /*bold*/)` (`exe:0x006340f0`, after slot 46 created the memory DC).
`LSANS.TTF` is shipped in `Conquests/` (CWD = game dir). The `MainFontSize` config value selects sizes later.

### 5.2 HFONT creation (font slot 2 `Create(face, height, style)`, 0x1003c270)

```
if (!face) return 3
if (flags & 1) { zero owner metrics; DeleteObject(hfont) }  else Release()
LOGFONTA { lfHeight = -height        // character (em) height in pixels
           lfWidth = lfEscapement = lfOrientation = 0
           lfWeight = (style & 1) ? FW_BOLD (700) : FW_DONTCARE (0)
           lfItalic = (style >> 1) & 1, lfUnderline = (style >> 2) & 1, lfStrikeOut = 0
           lfCharSet = ANSI_CHARSET (0), lfOutPrecision = OUT_TT_ONLY_PRECIS (7),
           lfClipPrecision = CLIP_DEFAULT_PRECIS (0), lfQuality = DEFAULT_QUALITY (0),
           lfPitchAndFamily = 0, lfFaceName = face }
hfont = CreateFontIndirectA(&lf)        ; NULL -> 0xd
SelectObject(memDC /*DAT_10070f34*/, hfont); GetTextMetricsA(memDC, &tm)
owner[+0x08] = tm.tmHeight + tm.tmExternalLeading      // line height
owner[+0x0c] = tm.tmAscent - tm.tmInternalLeading
owner[+0x10] = tm.tmInternalLeading
owner[+0x14] = tm.tmAscent
owner[+0x18] = tm.tmDescent
SelectObject(memDC, GetStockObject(SYSTEM_FONT))
```

FreeType equivalents: `FT_Set_Pixel_Sizes(face, 0, height)` (negative lfHeight = em size); tmAscent/tmDescent
from the TrueType hhea/OS2 metrics scaled to that size (GDI uses `usWinAscent/usWinDescent`), tmInternalLeading =
tmAscent + tmDescent - height, tmExternalLeading from hhea lineGap (Wine's approximation of GDI: `max(0, hhea.lineGap -
((usWinAscent + usWinDescent) - (hhea.ascender - hhea.descender)))`; guess, not from jgl). Bold/italic are synthesised by GDI if
Lucida Sans has no bold/italic file (only `LSANS.TTF` is shipped): emboldening ~ +1 px advance, italic = shear.
Underline uses the font's post-table underline position/thickness.

### 5.3 Measuring and drawing

- Width: font slot 4 = `GetTextExtentPoint32A(memDC, str, len).cx` with the font selected into the global
  memory DC (then SYSTEM_FONT reselected). Used by the exe for layout and tab stops.
- Drawing is done on the **target surface's DIB DC** (surface slots 42-46):
  1. `SelectFont`: `SelectObject(surfDC, hfont)`,
  2. colour: for 16-bpp targets the exe converts its colour to R,G,B bytes and uses slot 45
     `SetTextColor(RGB(r,g,b))`; slot 44 `SetTextColor(DIBINDEX(i))` is used for 8-bpp targets without a palette
     (the exe's text drawing). It is also used on 16-bpp targets when the exe's palette wrapper
     `exe:0x00b42938` has no jgl palette, which is the usual case in menus and dialogs: `DIBINDEX(0)` for
     headings ("CHOOSE YOUR WORLD", "CIVILOPEDIA"), `DIBINDEX(0xff)` for tooltips. A DIB without a colour table
     has nothing to index, and GDI then draws pixel 0 for any DIBINDEX, so this text is black (Wine's DIB tests,
     whose hashes were recorded on Windows, check this for 16-bpp DIBs),
  3. `TextOutA(surfDC, x, y_baseline, str, len)` - background mode TRANSPARENT and `TA_BASELINE|TA_LEFT` were
     set at surface creation, so (x, y) is the left end of the **baseline**; the clip region from `SetClip`
     applies,
  4. finally `SelectObject(surfDC, GetStockObject(SYSTEM_FONT))` (slot 43).
  The exe draws a shadow/outline pass first (same text at per-style offsets with a second colour), splits on
  '\t' and advances to the next multiple of 30 px, and computes the baseline as `top + ascent`.
- `lfQuality = DEFAULT_QUALITY` means the glyph rasterisation follows the system font-smoothing setting: on
  modern Windows (ClearType/greyscale on) TextOut onto a 555 DIB produces antialiased edges blended with the
  existing pixels (ClearType degrades to greyscale on non-32-bpp targets); with smoothing off it is aliased
  1-bit. A FreeType HLE should rasterise greyscale AA (or mono for a "classic" look), blend over the destination
  in 555 (or index space for 8 bpp) and never fill the background.
- `TextOutA` takes ANSI (cp1252 for the shipped data) bytes; convert to Unicode via the ANSI code page for glyph
  lookup.

## 6. Win32 call sites (complete list for USER32/GDI32, relevant KERNEL32)

Addresses are the containing function. All USER32/GDI32 calls are `call [IAT]` (a few through a register copy);
none are made through `GetProcAddress`.

### USER32
| API | Site(s) | Arguments / behaviour depended on |
|---|---|---|
| RegisterClassA | 1003b400 | class above; 0 -> Init returns 1 |
| UnregisterClassA | 1003b390 | ("JackalClass", exe hInstance); result ignored |
| LoadIconA | 1003b400 | (exe hInst, 0x8b) then (NULL, IDI_APPLICATION 0x7f00) if NULL |
| CreateWindowExA | 1003b400 | (0x40000, "JackalClass", title, 0x86000000, 0, 0, cxScreen, cyScreen, 0, 0, hInst, 0); NULL -> 1 |
| DestroyWindow | 1003b390 | result ignored |
| ShowWindow | 1003bea0/b0/c0/d0 | SW_SHOWNORMAL 1 / SW_HIDE 0 / SW_MINIMIZE 6 / SW_MAXIMIZE 3; result ignored |
| SetWindowPos | 1003bc10 | (hwnd, NULL /*HWND_TOP*/, x, y, cx, cy, 0) |
| GetWindowRect | 1003bb70 | (hwnd, out) |
| GetSystemMetrics | 1003b400 (x4), 1003b9b0 (x2) | SM_CXSCREEN 0, SM_CYSCREEN 1 only |
| GetDC | 1003b400 | window DC kept for the lifetime (CS_OWNDC) |
| GetDC / ReleaseDC | 1003cc10 | temporary DC for palette realisation |
| BeginPaint / EndPaint | 1003cc70 | rcPaint forwarded; returns NULL -> no callback |
| InvalidateRect | 1003bbb0 (rect or NULL), 1003ccd0 (NULL) | bErase = FALSE always |
| GetCursorPos / ScreenToClient | 1003bbd0 | client coords returned to exe |
| PeekMessageA | 1003cd30 (hwnd, WM_CHAR, WM_CHAR, PM_REMOVE); 1003d4c0 (NULL, ranges, PM_NOREMOVE then PM_REMOVE with the found hwnd/msg); 1003d450, d5a0, d5e0, d630, d680, d750, d7a0, d7f0, d820, d850, d8a0 (NULL, filters per §2.2, PM_REMOVE) | BOOL result drives loops |
| TranslateMessage / DispatchMessageA | after every removing peek except the flush slots 82/83 and the numpad WM_CHAR flush | |
| WaitMessage | 1003d430 (tail jump) | |
| DefWindowProcA | 1003c730, 1003ccd0 | see §3.2 |
| PostMessageA | 1003c3e0, 1003c5b0 | (HWND_BROADCAST 0xffff, WM_FONTCHANGE 0x1d, 0, 0) |
| EnumDisplaySettingsA | 1003b560 (NULL, 0..n), 1003b9e0 and 1003bc40 (NULL, ENUM_CURRENT_SETTINGS) | loop ends on FALSE |
| ChangeDisplaySettingsA | 1003b9e0, 1003bc40, 1003bcb0 (CDS_FULLSCREEN 4), 1003b390 (flags 0) | non-zero (not DISP_CHANGE_SUCCESSFUL) -> error 2; shutdown ignores result |
| IntersectRect | ~140 sites (clipping in every drawing routine), 1003baa0 (Present), 10001a40 (SetClip) | result 0 -> skip drawing |
| EqualRect | 10001a40, 10003e90, 10006440 | clip == bounds shortcut (full-surface fill) |
| MessageBoxA | 10001800 | (NULL, "Unable to allocate draw-buffer; terminating program.", "FATAL ERROR", MB_ICONEXCLAMATION) then exit(4). The debug CRT can also show assert/report boxes via a dynamically loaded `MessageBoxA` |

### GDI32
| API | Site(s) | Arguments / behaviour depended on |
|---|---|---|
| CreateCompatibleDC | 10001800 (per surface), 1003c660 (global memory DC, slot 46) | (NULL); NULL -> error |
| CreateDIBSection | 10001800 | (memDC, top-down BI_RGB 8/16 bpp header, DIB_RGB_COLORS, &bits, NULL, 0); NULL -> fatal MessageBox + exit |
| SelectObject | 10001800 (bitmap), 10001780 (restore old bitmap), 10001d10 (HFONT), 10001d40 (SYSTEM_FONT), 1003c270 / 1003c600 (font into / out of the memory DC) | old bitmap kept for restore |
| DeleteDC | 10001780, 1003c680 | |
| DeleteObject | 10001780 (HBITMAP, HRGN), 10001a40 (old HRGN), 1003c270 / 1003c5b0 (HFONT), 1003d350 (HPALETTE) | |
| SetBkMode | 1003b400 (window DC), 10001800 (surface DC) | TRANSPARENT (1) |
| SetTextAlign | 10001800 | TA_BASELINE (0x18) |
| SetTextColor | 10001d70 `RGB(r,g,b)`, 10001db0 `0x10ff0000 \| idx` (DIBINDEX) | |
| TextOutA | 10001de0 | (surfDC, x, baselineY, str, len) |
| GetTextExtentPoint32A | 1003c600 | (memDC, str, len, &size); only cx used |
| GetTextMetricsA | 1003c270 | (memDC); tmHeight, tmAscent, tmDescent, tmInternalLeading, tmExternalLeading used |
| CreateFontIndirectA | 1003c270 | LOGFONT in §5.2 |
| GetStockObject | 1003b400 BLACK_BRUSH (4); 1003c270, 1003c600, 10001d40 SYSTEM_FONT (13) | |
| AddFontResourceA / RemoveFontResourceA | 1003c3e0 / 1003c5b0 | ".fot" path; 0 -> error 0x1c |
| CreateScalableFontResourceA | 1003c3e0 | (0, fot, absolute ttf path, NULL); GetLastError 0x50 (exists) tolerated |
| CreateRectRgnIndirect / SelectClipRgn | 10001a40 | rectangular clip on the surface DC; NULL region when clip == bounds |
| SetDIBColorTable | 10001ca0 | (surfDC, 0, 256, rgbquad[256]) when the palette serial changed; result ignored (fails on 16 bpp) |
| BitBlt | 1003baa0 | (windowDC, x, y, w, h, primaryDC, x, y, SRCCOPY) |
| StretchBlt | 10001ec0 | (dstDC, ..., srcDC, ..., SRCCOPY), default stretch mode |
| CreatePalette / SelectPalette / RealizePalette / AnimatePalette | 1003d220 / 1003cc10 (bForceBackground FALSE) / 1003cc10 / 1003d170 | see §4.4 |

### KERNEL32 (non-CRT behaviour that matters)
- `GetModuleHandleA(NULL)` (Init) - exe module for class/icon.
- `GetCurrentDirectoryA(260, buf)` (font loading) - the .ttf path is CWD-relative.
- `GetLastError`, `FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM|IGNORE_INSERTS, ...)` (CreateDIBSection failure,
  text discarded).
- `QueryPerformanceCounter` (palette serial seed only; not used for timing).
- `CreateFileA(path, GENERIC_READ|GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_FLAG_SEQUENTIAL_SCAN|FILE_ATTRIBUTE_NORMAL (0x08000080; 0x10000080 = RANDOM_ACCESS when the flag arg is 0), NULL)`,
  `SetFilePointer`/`SetEndOfFile` (pre-size), `CreateFileMappingA(PAGE_READWRITE)`,
  `MapViewOfFile(FILE_MAP_ALL_ACCESS)`, `UnmapViewOfFile`, `CloseHandle` - PCX writer only (0x10001050/0x10001170).
- `GetEnvironmentVariableA` and `GetVersionExA`: the C runtime's heap selection (`__MSVCRT_HEAP_SELECT`).
- `InitializeCriticalSection`/`DeleteCriticalSection` in surfaces, sprites and DllMain (never entered).
- `OutputDebugStringA` - libpng error/warning callback (0x10007ba0) and debug CRT.
- `LoadLibraryA`/`GetProcAddress`: only CRT internals - `user32.dll`: `wsprintfA` (debug report),
  `MessageBoxA`/`GetActiveWindow`/`GetLastActivePopup` (CRT message box); `KERNEL32`:
  `IsProcessorFeaturePresent` (Pentium FDIV check `__ms_p5_mp_test_fdiv`). No other DLLs are loaded.
- CRT file I/O: `fopen(path, "rb")`/`fread`/`fclose` for PNG loading.

### CRT features
- **setjmp/longjmp**: only libpng error handling. `LoadPNG` (0x10007bb0) does `setjmp(png_ptr->jmpbuf)`
  (`__setjmp3`); libpng's `png_error` calls the user error function (0x10007ba0 = `OutputDebugStringA(msg)`),
  then the default handler prints to stderr and `longjmp`s back, where LoadPNG frees everything and returns 1.
  `png_create_read_struct` (0x1003d900) has its own setjmp. Only reachable for PNG files (version string passed
  is "1.0.12"). `_longjmp` (0x10050e60) ends in `jmp [edx+14h]` to the code after
  `__setjmp3` in LoadPNG, which is not a function entry: the recompiler makes it a resume point and the runtime
  unwinds the host stack back to LoadPNG (`docs/ARCHITECTURE.md`, "Calls"). Checked by calling LoadPNG on a file
  that is not a PNG: "libpng error: Not a PNG file", then LoadPNG returns 1. The stock assets contain no PNG files.
- **C++ exceptions**: none thrown. The SEH frames in constructors/factories are compiler-generated unwind for
  `new` + ctor; `RaiseException` is only in the CRT FP-exception path. `SetUnhandledExceptionFilter` is CRT.
- **Threads**: none created by jgl, nor by the exe. The exe's timers (`timeSetEvent`) post 0x401 to the jgl
  window.
- **Heap**: debug CRT heap; new allocations are filled with 0xCD, freed with 0xDD; `delete` asserts on corrupt
  blocks (`_CrtDbgReport` -> MessageBox via dynamically loaded user32).
- **FPU**: sprite scaling and blend code use x87 (`__ftol`); the 0x10068b38/0x10068b30 constants are doubles.

## 7. Surprises and things an HLE must not miss

1. **Ghidra's auto-analysis misses the functions** (§0) that are only reachable through
   vtables. Decompile with the extra entries when reverse engineering them; the recompiler
   finds them on its own.
2. **The vtable the exe actually sees is 0x100685f8**, not 0x10068750 (that one is the abstract base installed
   first by the constructor; the destructor reinstalls it).
3. **RGB565 is dead code.** jgl always reports 555 (slot 45 = 0) and always creates BI_RGB 16-bpp DIBs. The
   565 LUT (palette +0x60c), format id 1 and the exe's 565 branches (759 call sites test slot 45) never run.
4. **Debug CRT.** jgl is linked against the static debug runtime: fresh allocations are 0xCD-filled and some
   code depends on that by accident (never-filled DEVMODE restored at shutdown in the KeepRes+VideoMode path; the
   10..245 entries of the HPALETTE; the BITMAPINFO colour table of a new 8-bpp DIB until the first
   `SetPalette`). `delete` validates heap blocks and can raise a debug-CRT MessageBox.
5. **The exe touches jgl's GDI objects directly.** It calls surface slot 10 to get a surface's memory HDC and
   then uses it for `StretchBlt` (`exe:0x004f0660`, screen shake) and for **software OpenGL**:
   `exe:0x0062b1a0` does `ChoosePixelFormat/SetPixelFormat(surfDC, {dwFlags = PFD_DRAW_TO_BITMAP |
   PFD_SUPPORT_OPENGL (0x28), PFD_TYPE_RGBA, cColorBits = 16})`, `wglCreateContext`, `wglMakeCurrent`, then
   `glOrtho`, `glBlendFunc`, `glLineStipple(5, 0xaaaa)`, `glLineWidth`, `glBegin/glVertex2i/glEnd`, `glFlush`
   (stippled/blended lines rendered by Microsoft's generic GDI OpenGL into the DIB). So the HLE needs "OpenGL
   1.1 lines into a 555 DIB section" even though jgl itself never uses GL.
6. **Two presentation paths** (§4.2): BitBlt to the window DC happens both inside WM_PAINT and synchronously
   from game code. There is no page flip, no vsync, no frame pacing in jgl.
7. **No CPU-specific code.** No `cpuid`, `rdtsc`, MMX/SSE instructions, self-modifying code or
   `VirtualProtect`. The only "CPU detection" is the CRT's Pentium-FDIV check (`IsProcessorFeaturePresent(0)`
   via `GetProcAddress`). The only timer API is `QueryPerformanceCounter`, used solely to seed the LCG
   (`x = x*0x41c64e6d + 0x3039`, 0x10001580) that generates palette serial numbers. No busy-wait loops.
8. **Input quirks**: WM_SYSKEYDOWN/UP are swallowed (Alt+F4, F10, Alt menu never reach DefWindowProc);
   numpad keys never produce WM_CHAR (their WM_CHARs are removed from the queue); for all other keys the WM_CHAR
   produced by `TranslateMessage` is dispatched synchronously right after the key-down callback; WM_MOUSEWHEEL
   passes screen, not client, coordinates; WM_NCHITTEST is answered by the exe (`exe:0x00630100` returns HTCLIENT or HTCAPTION depending on
   position; guess: lets the popup be dragged when the display mode is not changed); middle button is ignored; screen
   saver and monitor power-off are blocked; suspend queries are denied.
9. **Mode handling quirks**: the window is created at the *pre-switch* desktop size and jgl never resizes it after
   `ChangeDisplaySettingsA` (the exe does via slot 10); the refresh-rate rule prefers <= 75 Hz (§3.4); every
   `SetMode` re-enumerates all display modes; the saved "original" mode is overwritten by each successful
   `SetModeByIndex`.
10. **Fonts**: the legacy `.fot` route (`CreateScalableFontResourceA` + `AddFontResourceA` of the .fot, not the
   .ttf), done once per font object (296 times for Lucida Sans), each time broadcasting WM_FONTCHANGE to all
   top-level windows. An HLE can map the face name "Lucida Sans" to `LSANS.TTF` once and treat these calls as
   success; the exe deletes `LSANS.fot` before starting so the file must be writable/creatable in the CWD (or
   faked).
11. Small bugs that are harmless in practice: mode-list entries store the width twice; slot 20 indexes the mode
   arrays with -1 when nothing matches; the 24-bpp pitch formula is wrong; WM_SYSCOMMAND compares wParam without
   `& 0xfff0`; Present calls `SetDIBColorTable` on a 16-bpp DIB (fails, ignored).
12. Three copies of the string "monkey sweats on a tuesday" sit in `.data` next to the ".pcx" string
   (0x1006c094, 0x1006c0b8, 0x1006c0d4) with no code or data references (leftover, maybe a former PCX-format
   signature or key).
13. The window class has `CS_OWNDC` and jgl keeps the `GetDC` result forever; Present relies on that DC, and the
   `SetBkMode(TRANSPARENT)` done on it at Init has no effect on anything jgl draws (text is never drawn to it).
