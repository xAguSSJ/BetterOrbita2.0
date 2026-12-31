#!/usr/bin/env python3
# Makes the two video packs the launcher plays (ps4/video/*.pack) from the PS5's clips. Usage:
#   python3 tools/video/make_packs.py LOOP.mp4 START.mp4 OUTDIR
# LOOP is the 7 minute background, 8 frames a second. START is the PS5 background with its particles, from 12.5 s for
# 2.4 s: before it the PlayStation logo and the photosensitivity warning, after it the home screen fades in. 24 frames a
# second. Each frame is a 960 x 540 JPEG, quality 80, 4:2:0: the launcher doubles it to 1920 x 1080 when it plays it.
# The layout is written by ps4/video.h.
import io
import os
import struct
import subprocess
import sys
from PIL import Image

W, H = 960, 540
MAGIC = b'BOVIDEO1'


def frames(src, fps, start=None, length=None):
    cmd = ['ffmpeg', '-v', 'error']
    if start is not None:
        cmd += ['-ss', str(start)]
    cmd += ['-i', src]
    if length is not None:
        cmd += ['-t', str(length)]
    cmd += ['-vf', f'fps={fps},scale={W}:{H}:flags=lanczos', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-']
    p = subprocess.Popen(cmd, stdout=subprocess.PIPE)
    size = W * H * 3
    while True:
        raw = p.stdout.read(size)
        if len(raw) < size:
            break
        yield Image.frombytes('RGB', (W, H), raw)
    if p.wait() != 0:
        raise SystemExit('ffmpeg failed on ' + src)


def pack(out, fps, images):
    blobs = []
    for im in images:
        b = io.BytesIO()
        im.save(b, 'JPEG', quality=80, subsampling=2)
        blobs.append(b.getvalue())
    count = len(blobs)
    head = MAGIC + struct.pack('<4I', W, H, fps, count)
    offsets = []
    at = len(head) + 4 * (count + 1)
    for b in blobs:
        offsets.append(at)
        at += len(b)
    offsets.append(at)
    with open(out, 'wb') as f:
        f.write(head)
        f.write(struct.pack('<%dI' % (count + 1), *offsets))
        for b in blobs:
            f.write(b)
    print(out, count, 'frames,', round(os.path.getsize(out) / 2 ** 20, 1), 'MB')


if __name__ == '__main__':
    loop_mp4, start_mp4, outdir = sys.argv[1:4]
    os.makedirs(outdir, exist_ok=True)
    pack(os.path.join(outdir, 'loop.pack'), 8, frames(loop_mp4, 8))
    pack(os.path.join(outdir, 'start.pack'), 24, frames(start_mp4, 24, start=12.5, length=2.4))
