#!/usr/bin/env python3
"""Compares the Bink decoder in platform/movie with the system ffmpeg.

Usage: tools/tests/bink-oracle.py <movie.bik>...

Builds platform/movie's bink_dump example and, for each movie, streams its
decoded video and audio side by side with ffmpeg's (used only as a black box)
without storing either. A movie passes when every frame's Y, U, and V planes
are byte-identical, and the audio agrees to within 1e-4 over the decoder's
whole output, with ffmpeg's longer by less than one block: ffmpeg emits the
last block whole, where binkw32.dll and the decoder cut it to the packet's
decoded size. Exits 1 if any movie fails.
"""
import array
import os
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOLERANCE = 1e-4
CHUNK = 1 << 20


def build():
    subprocess.run(
        ["cargo", "build", "--quiet", "--release", "--locked", "-p", "civ3-movie", "--example", "bink_dump"],
        cwd=ROOT,
        check=True,
    )
    target = os.environ.get("CARGO_TARGET_DIR", os.path.join(ROOT, "target"))
    return os.path.join(target, "release", "examples", "bink_dump")


def header(path):
    with open(path, "rb") as f:
        data = f.read(44 + 12)
    width, height = struct.unpack_from("<2I", data, 20)
    tracks = struct.unpack_from("<I", data, 40)[0]
    rate_flags = struct.unpack_from("<I", data, 44 + 4 * tracks)[0] if tracks else 0
    return width, height, rate_flags


def read_exactly(stream, size):
    parts = []
    while size:
        part = stream.read(size)
        if not part:
            break
        parts.append(part)
        size -= len(part)
    return b"".join(parts)


class Streams:
    """Our dump and ffmpeg's output of one movie, read side by side."""

    def __init__(self, tool, mode, path, ffmpeg_args):
        self.errors = tempfile.TemporaryFile()
        self.ours = subprocess.Popen([tool, mode, path], stdout=subprocess.PIPE, stderr=self.errors)
        self.theirs = subprocess.Popen(
            ["ffmpeg", "-nostdin", "-v", "error", "-i", path, *ffmpeg_args, "-"],
            stdout=subprocess.PIPE,
        )

    def close(self):
        for process in (self.ours, self.theirs):
            process.stdout.close()
            process.wait()
        self.errors.seek(0)
        errors = self.errors.read().decode(errors="replace")
        self.errors.close()
        problems = []
        if self.ours.returncode != 0:
            problems.append(f"bink_dump exited with {self.ours.returncode}")
        if self.theirs.returncode != 0:
            problems.append(f"ffmpeg exited with {self.theirs.returncode}")
        if errors:
            problems.append("bink_dump reported: " + errors.strip())
        return problems


def compare_video(tool, path):
    width, height, _ = header(path)
    chroma = ((width + 1) // 2) * ((height + 1) // 2)
    planes = [("Y", width, width * height), ("U", (width + 1) // 2, chroma), ("V", (width + 1) // 2, chroma)]
    frame_size = width * height + 2 * chroma
    streams = Streams(tool, "video", path, ["-f", "rawvideo", "-pix_fmt", "yuv420p"])
    frames = 0
    mismatch = None
    while True:
        ours = read_exactly(streams.ours.stdout, frame_size)
        theirs = read_exactly(streams.theirs.stdout, frame_size)
        if not ours and not theirs:
            break
        if len(ours) != frame_size or len(theirs) != frame_size:
            mismatch = f"frame {frames}: {len(ours)} bytes from bink_dump, {len(theirs)} from ffmpeg"
            break
        if ours != theirs and mismatch is None:
            start = 0
            for name, stride, size in planes:
                decoded, reference = ours[start : start + size], theirs[start : start + size]
                if decoded != reference:
                    i = next(i for i in range(size) if decoded[i] != reference[i])
                    mismatch = (
                        f"frame {frames} plane {name} at ({i % stride}, {i // stride}): "
                        f"{decoded[i]} instead of {reference[i]}"
                    )
                    break
                start += size
        frames += 1
    problems = streams.close()
    if mismatch:
        problems.insert(0, mismatch)
    print(f"  video: {frames} frames compared, {'identical' if not mismatch else 'DIFFERENT'}")
    return problems


def block_values(rate_flags):
    rate = rate_flags & 0xFFFF
    channels = 2 if rate_flags & 0x20000000 else 1
    block_size = 2048 if rate >= 44100 else 1024 if rate >= 22050 else 512
    return block_size * channels * 15 // 16


def compare_audio(tool, path):
    _, _, rate_flags = header(path)
    streams = Streams(tool, "audio", path, ["-vn", "-f", "f32le", "-acodec", "pcm_f32le"])
    counts = [0, 0]
    worst = (0.0, 0)
    pending = [b"", b""]
    done = [False, False]
    while not all(done):
        for side, stream in enumerate((streams.ours.stdout, streams.theirs.stdout)):
            if not done[side]:
                chunk = stream.read(CHUNK)
                if chunk:
                    pending[side] += chunk
                else:
                    done[side] = True
        common = min(len(pending[0]), len(pending[1])) // 4 * 4
        if common:
            decoded = array.array("f", pending[0][:common])
            reference = array.array("f", pending[1][:common])
            for i, (x, y) in enumerate(zip(decoded, reference)):
                difference = abs(x - y)
                if difference > worst[0] or difference != difference:
                    worst = (difference, counts[0] + i)
            counts[0] += len(decoded)
            counts[1] += len(reference)
            pending = [pending[0][common:], pending[1][common:]]
    ours = counts[0] + len(pending[0]) // 4
    theirs = counts[1] + len(pending[1]) // 4
    surplus = theirs - ours
    block = block_values(rate_flags)
    print(
        f"  audio: {ours} values from bink_dump, {theirs} from ffmpeg (ffmpeg +{surplus}); "
        f"max difference {worst[0]:.3g} at value {worst[1]}"
    )
    problems = streams.close()
    if not worst[0] <= TOLERANCE:
        problems.append(f"audio differs by {worst[0]:.3g} at value {worst[1]}")
    if not 0 <= surplus < block:
        problems.append(f"ffmpeg's audio is longer by {surplus} values, not 0 to {block - 1}")
    return problems


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    tool = build()
    failed = 0
    for path in sys.argv[1:]:
        print(path)
        problems = compare_video(tool, path) + compare_audio(tool, path)
        for problem in problems:
            print(f"  FAIL: {problem}")
        failed += bool(problems)
    print(f"{len(sys.argv) - 1 - failed} of {len(sys.argv) - 1} movies match")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
