"""Offline adaptive-wallpaper startup regression, using synthetic isolated data.

Never opens a real account, changes an adapter, or terminates an existing process.
Requires a deployed Windows runtime and a directory containing qoffscreen.dll.
"""

import argparse
import ctypes
import json
import os
from pathlib import Path
import subprocess
import uuid


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--plugins', type=Path, required=True)
    parser.add_argument('--artifacts', type=Path, required=True)
    parser.add_argument('--mode', choices=('theme', 'gif', 'video'), default='gif')
    parser.add_argument('--expect-crash', action='store_true', help='Confirm reproduction with the original unpatched EXE')
    parser.add_argument('--seconds', type=int, default=8)
    parser.add_argument('--native', action='store_true', help='Also verify a real visible Windows main window')
    args = parser.parse_args()
    source = Path(__file__).resolve().parents[2]
    fixture = source / 'tests/testdata/LumenWallpaper' / ('colors.mp4' if args.mode == 'video' else 'colors.gif')
    exe = args.exe.resolve(strict=True)
    plugins = args.plugins.resolve(strict=True)
    if not (plugins / 'platforms/qoffscreen.dll').is_file():
        raise RuntimeError('The isolated offscreen platform plugin is required.')
    if not 3 <= args.seconds <= 30:
        raise ValueError('Test duration must be between 3 and 30 seconds.')
    root = args.artifacts.absolute() / ('StartupRegression-' + uuid.uuid4().hex[:8])
    root.mkdir(parents=True, exist_ok=False)
    config = '\n'.join([
        '[General]', 'Language=ru', 'UseSystemLocale=false', 'IgnoreJavaWizard=true',
        'ApplicationTheme=lumen', 'IconTheme=flat_white', 'AutomaticJavaDownload=true',
        'AutomaticJavaSwitch=true', 'UserAskedAboutAutomaticJavaDownload=true',
        'LauncherBackgroundMode=' + args.mode, 'LauncherBackgroundImage=' + fixture.as_posix(),
        'LauncherBackgroundAutoTheme=true', 'LauncherBackgroundOpacity=100', 'LauncherBackgroundDim=0',
        'BackgroundAnimations=true', 'EnableCat=false', 'TheCat=false', 'McpServerEnabled=false',
        # Reject all launcher HTTP requests locally, without modifying Windows networking.
        'ProxyType=HTTP', 'ProxyAddr=127.0.0.1', 'ProxyPort=1', 'LumenCheckUpdates=false', '',
    ])
    (root / 'lumen.cfg').write_text(config, encoding='utf-8')
    (root / 'accounts.json').write_text('{"accounts": [], "formatVersion": 3}', encoding='utf-8')
    environment = os.environ.copy()
    environment['LUMEN_DATA_DIR'] = str(root)
    environment['QT_QPA_PLATFORM'] = 'windows' if args.native else 'offscreen'
    environment['QT_PLUGIN_PATH'] = str(plugins)
    environment['QT_MEDIA_BACKEND'] = 'ffmpeg'
    environment['QT_FFMPEG_DECODING_HW_DEVICE_TYPES'] = ','
    previous = ctypes.windll.kernel32.SetErrorMode(0x8003)
    process = None
    try:
        process = subprocess.Popen([str(exe)], cwd=exe.parent, env=environment,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            code = process.wait(timeout=args.seconds)
            survived = False
        except subprocess.TimeoutExpired:
            code = None
            survived = True
        report = {'exe': str(exe), 'isolatedData': str(root), 'mode': args.mode, 'autoTheme': True,
                  'offlineProxy': '127.0.0.1:1', 'survived': survived, 'seconds': args.seconds,
                  'exitCode': code, 'statusHex': hex(code & 0xffffffff) if code is not None else None}
        if args.native and survived:
            windows = []
            callback_type = ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
            def collect(handle, _):
                pid = ctypes.c_ulong()
                ctypes.windll.user32.GetWindowThreadProcessId(ctypes.c_void_p(handle), ctypes.byref(pid))
                if pid.value == process.pid and ctypes.windll.user32.IsWindowVisible(ctypes.c_void_p(handle)):
                    title = ctypes.create_unicode_buffer(512)
                    ctypes.windll.user32.GetWindowTextW(ctypes.c_void_p(handle), title, len(title))
                    windows.append(title.value)
                return True
            ctypes.windll.user32.EnumWindows(callback_type(collect), 0)
            report['visibleWindowTitles'] = windows
        (root / 'regression-report.json').write_text(json.dumps(report, indent=2))
        print(json.dumps(report, indent=2), flush=True)
        if args.expect_crash:
            assert not survived and (code & 0xffffffff) == 0xc0000005, 'Expected the original null-model crash'
        else:
            assert survived, 'The fixed launcher failed the offline startup regression'
            if args.native:
                assert any(title.startswith('Lumen  ') for title in windows), 'No visible main launcher window'
            log = (root / 'logs/Lumen-0.log').read_text(encoding='utf-8')
            assert '<> Application theme set.' in log, 'Startup did not reach theme initialization'
            assert 'Setup wizard was not completed' not in log
    finally:
        if process and process.poll() is None:
            # Only the synthetic test process owned by this invocation is closed.
            process.terminate()
            process.wait(timeout=10)
        ctypes.windll.kernel32.SetErrorMode(previous)


if __name__ == '__main__':
    main()
