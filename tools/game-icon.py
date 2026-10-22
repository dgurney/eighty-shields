"""Writes the game's icon as a PNG, for the Linux desktop entry
(tools/install-linux.sh). GOG's install has an .ico with a 256x256 PNG in it;
Steam's has only the executable's own icon, a 32x32 256-colour bitmap.

    game-icon.py <install directory> <out.png>
"""

import struct
import sys
import zlib
from pathlib import Path

import pefile

RT_ICON = 3
RT_GROUP_ICON = 14
PNG_MAGIC = b"\x89PNG\r\n\x1a\n"


def png(width: int, height: int, rgba: bytes) -> bytes:
	def chunk(kind: bytes, data: bytes) -> bytes:
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

	rows = b"".join(b"\0" + rgba[y * width * 4 : (y + 1) * width * 4] for y in range(height))
	return (
		PNG_MAGIC
		+ chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
		+ chunk(b"IDAT", zlib.compress(rows, 9))
		+ chunk(b"IEND", b"")
	)


def dib_to_png(dib: bytes) -> bytes:
	"""An icon image as a DIB: the colour bitmap, then the 1-bit transparency
	mask, both bottom-up and at twice the icon's height in the header."""
	header_size, width, height2, _, bpp = struct.unpack_from("<IiiHH", dib)
	height = height2 // 2
	if bpp != 8:
		raise SystemExit(f"game-icon.py: {bpp}-bit icons are not supported")
	palette = dib[header_size : header_size + 256 * 4]
	pixels = header_size + 256 * 4
	stride = (width + 3) & ~3
	mask = pixels + stride * height
	mask_stride = ((width + 31) // 32) * 4
	rgba = bytearray()
	for y in reversed(range(height)):
		for x in range(width):
			b, g, r, _ = palette[dib[pixels + y * stride + x] * 4 : dib[pixels + y * stride + x] * 4 + 4]
			clear = dib[mask + y * mask_stride + x // 8] >> (7 - x % 8) & 1
			rgba += bytes((r, g, b, 0 if clear else 255))
	return png(width, height, bytes(rgba))


def from_ico(path: Path) -> bytes | None:
	data = path.read_bytes()
	best = None
	for i in range(struct.unpack_from("<HHH", data)[2]):
		w, _, _, _, _, _, size, offset = struct.unpack_from("<BBBBHHII", data, 6 + 16 * i)
		image = data[offset : offset + size]
		w = w or 256
		if image.startswith(PNG_MAGIC) and (best is None or w > best[0]):
			best = (w, image)
	return best[1] if best else None


def from_exe(path: Path) -> bytes:
	pe = pefile.PE(str(path), fast_load=True)
	pe.parse_data_directories([pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_RESOURCE"]])

	def resources(kind: int) -> dict[int, bytes]:
		out = {}
		for t in pe.DIRECTORY_ENTRY_RESOURCE.entries:
			if t.id == kind:
				for e in t.directory.entries:
					d = e.directory.entries[0].data.struct
					out[e.id] = pe.get_data(d.OffsetToData, d.Size)
		return out

	icons = resources(RT_ICON)
	group = next(iter(resources(RT_GROUP_ICON).values()))
	entries = [struct.unpack_from("<BBBBHHIH", group, 6 + 14 * i) for i in range(struct.unpack_from("<HHH", group)[2])]
	largest = max(entries, key=lambda e: e[0] or 256)
	return dib_to_png(icons[largest[7]])


def main() -> None:
	if len(sys.argv) != 3:
		raise SystemExit(__doc__.strip().splitlines()[-1].strip())
	game, out = Path(sys.argv[1]), Path(sys.argv[2])
	image = None
	for ico in sorted(game.glob("goggame-*.ico")):
		image = from_ico(ico)
		break
	out.write_bytes(image or from_exe(game / "Conquests" / "Civ3Conquests.exe"))


if __name__ == "__main__":
	main()
