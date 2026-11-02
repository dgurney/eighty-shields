"""Writes the game's icon as a PNG, for the Linux desktop entry
(tools/install-linux.sh): the 256x256 PNG in the install's .ico.

    game-icon.py <install directory> <out.png>
"""

import struct
import sys
from pathlib import Path

PNG_MAGIC = b"\x89PNG\r\n\x1a\n"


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


def main() -> None:
	if len(sys.argv) != 3:
		raise SystemExit(__doc__.strip().splitlines()[-1].strip())
	game, out = Path(sys.argv[1]), Path(sys.argv[2])
	image = None
	for ico in sorted(game.glob("goggame-*.ico")):
		image = from_ico(ico)
		break
	if image is None:
		raise SystemExit(f"game-icon.py: no goggame-*.ico with a PNG icon in {game}")
	out.write_bytes(image)


if __name__ == "__main__":
	main()
