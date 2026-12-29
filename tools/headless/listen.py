#!/usr/bin/env python3
"""Put recordings one after another in a labelled video, at matched loudness, to compare by ear.

    python3 tools/headless/listen.py workspace/idle.mp4 \\
        "Real car=workspace/real.wav@15-22" "Simulated=workspace/recordings/s197-mustang/v6/idle.wav"

Runs on the host, since it needs ffmpeg, which ./sim's container lacks. Loudness is matched by
gain alone (EBU R128), so levels within a clip stay as they are.
"""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path


def ffmpeg(*arguments):
    result = subprocess.run(['ffmpeg', '-hide_banner', '-nostdin', *map(str, arguments)],
                            capture_output=True, text=True)
    if result.returncode:
        raise SystemExit(f'ffmpeg failed:\n{result.stderr[-1500:]}')
    return result.stderr


def clip(text):
    label, _, source = text.partition('=')
    match = re.fullmatch(r'(.+?)(?:@([\d.]+)-([\d.]+))?', source)
    if not label or not match or not Path(match[1]).is_file():
        raise argparse.ArgumentTypeError(f'expected LABEL=FILE[@START-END] with an existing file, not {text!r}')
    seconds = ['-ss', match[2], '-to', match[3]] if match[2] else []
    return label, [*seconds, '-i', match[1]]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('out', type=Path, help='the video to write; must not exist yet')
    parser.add_argument('clips', type=clip, nargs='+', metavar='LABEL=FILE[@START-END]')
    options = parser.parse_args()
    if options.out.exists():
        parser.error(f'{options.out} exists already')

    measured = []
    for label, source in options.clips:
        report = ffmpeg(*source, '-vn', '-af', 'ebur128=peak=sample', '-f', 'null', '-').rpartition('Summary:')[2]
        values = [re.search(pattern, report) for pattern in (r'I:\s+(-?[\d.]+) LUFS', r'Peak:\s+(-?[\d.]+) dBFS')]
        if not all(values) or float(values[0][1]) <= -70:
            raise SystemExit(f'{label}: silent, or shorter than 0.4 s')
        measured.append([float(value[1]) for value in values])
    # The loudest level at which no clip exceeds -1 dBFS
    target = min(loudness - peak - 1 for loudness, peak in measured)

    with tempfile.TemporaryDirectory() as folder:
        parts = []
        for number, ((label, source), (loudness, _)) in enumerate(zip(options.clips, measured), 1):
            text, part = Path(folder, f'{number}.txt'), Path(folder, f'{number}.mkv')
            text.write_text(label)
            ffmpeg('-f', 'lavfi', '-i', 'color=c=0x181818:s=1280x360:r=25', *source, '-map', '0:v', '-map', '1:a',
                   '-vf', f'drawtext=textfile={text}:expansion=none:fontcolor=white:fontsize=34:x=(w-tw)/2:y=(h-th)/2',
                   '-af', f'volume={target - loudness:.2f}dB', '-ar', '44100', '-ac', '2',
                   '-c:v', 'libx264', '-pix_fmt', 'yuv420p', '-c:a', 'pcm_s16le', '-shortest', part)
            parts.append(f"file '{part}'\n")
            print(f'{label}: {target - loudness:+.1f} dB')
        listing = Path(folder, 'parts.txt')
        listing.write_text(''.join(parts))
        ffmpeg('-f', 'concat', '-safe', '0', '-i', listing, '-c:v', 'copy', '-c:a', 'aac', '-b:a', '256k', options.out)
    print(options.out)


if __name__ == '__main__':
    main()
