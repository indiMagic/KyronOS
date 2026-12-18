#!/usr/bin/env python3
"""Turn a video (MP4 or anything ffmpeg reads) into a .emv movie for the Movie Player Pod.

  python tools/movie.py holiday.mp4 [holiday.emv] [--quality 6] [--fps 24]

Copy the .emv file to the top folder or the "movies" folder of an SD card or USB drive (FAT32).
Needs ffmpeg.

The file: a 32-byte header, then for every frame its sound and its picture. The sound runs a
little ahead of the pictures, so that the player can queue it in time.
"""
import argparse
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile

WIDTH, HEIGHT = 768, 432    # the largest 16:9 picture that fits below the title bar
RATE = 48000                # sound: 16-bit stereo
FRAME_BYTES = 4             # one left and right sample
LEAD = 0.4                  # seconds of sound ahead of its picture
JPEG_MAX = 512 * 1024       # the player's buffer for one picture
HEADER = struct.Struct("<4sHHHHIIIII")


def ffmpeg():
    found = shutil.which("ffmpeg")
    if not found:  # installed by winget, but this terminal is older than that
        link = pathlib.Path(os.environ.get("LOCALAPPDATA", "")) / "Microsoft/WinGet/Links/ffmpeg.exe"
        found = str(link) if link.is_file() else None
    if not found:
        sys.exit("ffmpeg was not found. Install it with: winget install Gyan.FFmpeg")
    return found


def pictures(stream):
    """Splits a stream of JPEG files. Inside one, FF D9 only ever marks its end."""
    data = b""
    while True:
        end = data.find(b"\xff\xd9")
        if end >= 0:
            yield data[:end + 2]
            data = data[end + 2:]
            continue
        more = stream.read(65536)
        if not more:
            return
        data += more


def pack(out, frames, sound, fps):
    """Writes the movie; returns the number of frames."""
    out.write(bytes(HEADER.size))
    total = os.fstat(sound.fileno()).st_size // FRAME_BYTES
    count = given = largest = 0
    for jpeg in frames:
        if len(jpeg) > JPEG_MAX:
            sys.exit("A picture is too large; use a higher --quality number")
        until = min(total, int((count + 1) * RATE / fps + LEAD * RATE))
        audio = sound.read((until - given) * FRAME_BYTES)
        given = until
        out.write(struct.pack("<II", len(audio), len(jpeg)))
        out.write(audio)
        out.write(jpeg)
        out.write(bytes(-len(jpeg) % 4))
        largest = max(largest, len(jpeg))
        count += 1
    out.seek(0)
    out.write(HEADER.pack(b"EMV1", WIDTH, HEIGHT, fps, 1, count, RATE, given, largest, 0))
    return count


def main():
    args = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    args.add_argument("video")
    args.add_argument("movie", nargs="?")
    args.add_argument("--quality", type=int, default=6, help="2 (best, big) to 31 (small); 6")
    args.add_argument("--fps", type=int, default=24, choices=range(10, 31), metavar="10-30")
    a = args.parse_args()
    source = pathlib.Path(a.video)
    if not source.is_file():
        sys.exit(f"No such file: {source}")
    target = pathlib.Path(a.movie) if a.movie else source.with_suffix(".emv")
    tool = ffmpeg()

    with tempfile.TemporaryDirectory() as folder:
        raw = pathlib.Path(folder) / "sound.raw"
        sound_args = [tool, "-v", "error", "-i", str(source), "-vn", "-ac", "2", "-ar", str(RATE),
                      "-f", "s16le", str(raw)]
        if subprocess.run(sound_args, stderr=subprocess.DEVNULL).returncode != 0:
            raw.write_bytes(b"")  # the video has no sound
            print("No sound in this video")
        fit = (f"fps={a.fps},scale={WIDTH}:{HEIGHT}:force_original_aspect_ratio=decrease,"
               f"pad={WIDTH}:{HEIGHT}:(ow-iw)/2:(oh-ih)/2,format=yuvj420p")
        video_args = [tool, "-v", "error", "-i", str(source), "-an", "-vf", fit,
                      "-c:v", "mjpeg", "-q:v", str(a.quality), "-f", "image2pipe", "-"]
        with subprocess.Popen(video_args, stdout=subprocess.PIPE) as video, \
                open(raw, "rb") as sound, open(target, "wb") as out:
            count = pack(out, pictures(video.stdout), sound, a.fps)
        if video.returncode != 0 or count == 0:
            target.unlink(missing_ok=True)
            sys.exit("ffmpeg could not read the pictures of this video")

    seconds = count / a.fps
    size = target.stat().st_size
    print(f"{target}: {int(seconds // 60)}:{int(seconds % 60):02d}, {size / 1e6:.1f} MB, "
          f"{size / seconds / 1e3:.0f} KB/s")
    if size / seconds > 900e3:
        print("That is a lot for a USB drive; use an SD card or a higher --quality number")


if __name__ == "__main__":
    main()
