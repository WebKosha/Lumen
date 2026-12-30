"""Collect installed MSYS2 package notices for the DLLs we actually deploy."""
from pathlib import Path
import argparse
import json
import shutil
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument('--sdk', required=True, type=Path)
parser.add_argument('--package', required=True, type=Path)
args = parser.parse_args()
prefix = args.sdk / 'ucrt64'
target = args.package / 'licenses'
target.mkdir(exist_ok=True)
needed = {file.name.lower() for file in args.package.rglob('*.dll')}
packages = []
for entry in sorted((args.sdk / 'var/lib/pacman/local').iterdir()):
    filelist = entry / 'files'
    desc = entry / 'desc'
    if not filelist.is_file() or not desc.is_file():
        continue
    files = filelist.read_text('utf-8').splitlines()
    matches = sorted({Path(name).name for name in files if name.lower().endswith('.dll')
                      and Path(name).name.lower() in needed})
    if not matches:
        continue
    sections = {}
    key = ''
    for line in desc.read_text('utf-8').splitlines():
        if line.startswith('%') and line.endswith('%'):
            key = line.strip('%')
            sections[key] = []
        elif line and key:
            sections[key].append(line)
    package = {key.lower(): sections.get(key, []) for key in ('NAME', 'VERSION', 'LICENSE', 'URL')}
    package['dlls'] = matches
    packages.append(package)
    for file in files:
        if not file.startswith('ucrt64/share/licenses/') or file.endswith('/'):
            continue
        source = args.sdk / file
        if source.is_file():
            output = target / Path(file).relative_to('ucrt64/share/licenses')
            output.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, output)

if not any('qt6-multimedia' in name for item in packages for name in item['name']):
    raise RuntimeError('No deployed Qt Multimedia library found in the package index')
(target / 'runtime-packages.json').write_text(json.dumps(packages, ensure_ascii=False, indent=2) + '\n', 'utf-8')
for option, name in [('-L', 'FFmpeg-LICENSE.txt'), ('-buildconf', 'FFmpeg-buildconf.txt')]:
    result = subprocess.run([str(prefix / 'bin/ffmpeg.exe'), option], capture_output=True, check=True)
    (target / name).write_bytes(result.stdout + result.stderr)
common = args.sdk / 'usr/share/licenses/common'
if common.is_dir():
    for name in ('GPL', 'GPL2', 'GPL3', 'LGPL', 'LGPL2.1', 'LGPL3'):
        source = common / name
        if source.is_dir():
            shutil.copytree(source, target / 'common' / name, dirs_exist_ok=True)
print(f'Collected runtime notices for {len(packages)} dynamically linked packages')
