"""Create tiny, original and silent media files for the wallpaper tests."""
from pathlib import Path
import argparse
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument('--ffmpeg', default=r'C:\Lumen\.tools\msys64\ucrt64\bin\ffmpeg.exe')
parser.add_argument('--regenerate', action='store_true')
args = parser.parse_args()
output = Path(__file__).resolve().parents[2] / 'tests/testdata/LumenWallpaper'
output.mkdir(parents=True, exist_ok=True)

# An orange test card with a blinking white square. No external artwork,
# footage or audio; changing pixels let the test prove actual decoding.
source = "color=c=0xce5727:s=160x90:r=8:d=1,drawbox=x=0:y=0:w=30:h=30:color=white:t=fill:enable='lt(mod(t,1),0.5)'"
for name, codec in [('colors.mp4', ['-c:v', 'libx264', '-pix_fmt', 'yuv420p']),
                    ('colors.webm', ['-c:v', 'libvpx-vp9', '-b:v', '100k']),
                    ('colors.gif', ['-loop', '0'])]:
    target = output / name
    if target.exists() and not args.regenerate:
        continue
    subprocess.run([args.ffmpeg, '-hide_banner', '-loglevel', 'error', '-nostdin',
                    '-f', 'lavfi', '-i', source, '-an', *codec, '-y' if args.regenerate else '-n', str(target)], check=True)
    print(f'Created {target.name}: {target.stat().st_size} bytes (silent)')

target = output / 'scenes.mp4'
if not target.exists() or args.regenerate:
    scenes = ('color=c=0xce5727:s=160x90:r=8:d=2[a];'
              'color=c=0x2764ce:s=160x90:r=8:d=2[b];'
              '[a][b]concat=n=2:v=1:a=0')
    subprocess.run([args.ffmpeg, '-hide_banner', '-loglevel', 'error', '-nostdin',
                    '-f', 'lavfi', '-i', scenes, '-an', '-c:v', 'libx264',
                    '-pix_fmt', 'yuv420p', '-y' if args.regenerate else '-n', str(target)], check=True)
    print(f'Created {target.name}: {target.stat().st_size} bytes (silent)')
