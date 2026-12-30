"""Install/reinstall/uninstall in a new sandbox, with no game or user profile."""

import argparse
import hashlib
import json
import os
import runpy
import subprocess
import uuid
import winreg
from pathlib import Path

from pywinauto.timings import wait_until_passes

UNINSTALL_KEY = r"Software\Microsoft\Windows\CurrentVersion\Uninstall\{33C87056-1A6A-49C8-BFEF-C7B07C525FA3}_is1"


def registry_value(hive, name):
    try:
        with winreg.OpenKey(hive, UNINSTALL_KEY, 0, winreg.KEY_READ | winreg.KEY_WOW64_64KEY) as key:
            return winreg.QueryValueEx(key, name)[0]
    except FileNotFoundError:
        return None


def run_setup(setup, target, log, expect_success=True, language="ru"):
    command = [str(setup), "/SP-", "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART", f"/LANG={language}",
               f"/DIR={target}", "/TASKS=", "/MERGETASKS=!startmenuicon,!desktopicon", f"/LOG={log}"]
    result = subprocess.run(command, timeout=180, check=False)
    if expect_success and result.returncode != 0:
        raise AssertionError(f"Setup failed ({result.returncode}); see {log}")
    if not expect_success and result.returncode == 0:
        raise AssertionError(f"Setup accepted an unsafe destination: {target}")
    return result.returncode


def verify_payload(target, entries):
    for entry in entries:
        file = target / entry["path"]
        if not file.is_file() or hashlib.sha256(file.read_bytes()).hexdigest() != entry["sha256"]:
            raise AssertionError(f"Installed file differs from audited payload: {entry['path']}")
    for name in ("portable.txt", "UserData", "lumen.cfg", "accounts.json", "mcp-access.dat", "instances", "logs", "LauncherTests.exe"):
        if (target / name).exists():
            raise AssertionError(f"Non-runtime file in installed program: {name}")


def first_run(target, output):
    ui = runpy.run_path(str(Path(__file__).with_name("test-ui.py")))
    profile = output / "isolated-first-run-data"
    env = os.environ.copy()
    env["LUMEN_DATA_DIR"] = str(profile)
    env.pop("QT_QPA_PLATFORM", None)
    env.pop("QT_PLUGIN_PATH", None)
    process = subprocess.Popen([str(target / "lumen.exe")], cwd=target, env=env)
    try:
        def find_window():
            candidates = [w for w in ui["owned_windows"](process)
                          if w.class_name().startswith("Qt") and w.rectangle().width() > 400]
            if not candidates:
                raise RuntimeError("Waiting for first-run window")
            return max(candidates, key=lambda w: w.rectangle().width() * w.rectangle().height())

        window = wait_until_passes(35, 0.2, find_window)
        result = ui["capture"](window, output / "installed-launcher-first-run.png")
        result["title"] = window.window_text()
        result["usesIsolatedData"] = profile.is_dir()
        if not profile.is_dir():
            raise AssertionError("First-run sandbox was not created")
        window.close()
        print("PASS first launch: installed runtime opens a black first-run window with isolated data", flush=True)
        return result
    finally:
        ui["stop_owned"](process)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--setup", type=Path, required=True)
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--artifacts", type=Path, required=True)
    parser.add_argument("--language", choices=("ru", "en", "uk"), default="ru")
    args = parser.parse_args()
    args.setup = args.setup.absolute()
    for hive in (winreg.HKEY_CURRENT_USER, winreg.HKEY_LOCAL_MACHINE):
        if registry_value(hive, "DisplayName") is not None:
            raise RuntimeError("An installed Lumen already exists. Refusing to touch its installer registration.")
    output = args.artifacts.absolute() / ("InstallerSmoke-" + uuid.uuid4().hex[:8])
    output.mkdir(parents=True, exist_ok=False)
    manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
    target = output / "Программа Lumen"
    external_data = output / "fake-user-data" / "saves" / "example-world.dat"
    external_data.parent.mkdir(parents=True)
    external_data.write_bytes(b"preserve this synthetic world\n")
    external_hash = hashlib.sha256(external_data.read_bytes()).hexdigest()
    report = {"setup": str(args.setup), "language": args.language,
              "payloadFiles": len(manifest["files"]), "sandbox": str(output)}
    uninstalled = False
    try:
        for index, private in enumerate(("accounts.json", "portable.txt", "lumen.cfg", "unrelated.txt")):
            unsafe = output / f"refuse-{index}"
            unsafe.mkdir()
            canary = unsafe / private
            canary.write_bytes(b"never overwrite or delete this\n")
            report[f"unsafe-{private}"] = run_setup(args.setup, unsafe, output / f"refusal-{index}.log",
                                                   expect_success=False, language=args.language)
            if list(unsafe.iterdir()) != [canary] or canary.read_bytes() != b"never overwrite or delete this\n":
                raise AssertionError("Refusing an unsafe folder changed its contents")
        print("PASS accounts, portable profiles, settings and nonempty unrelated folders are refused without changes", flush=True)
        run_setup(args.setup, target, output / "install.log", language=args.language)
        verify_payload(target, manifest["files"])
        if registry_value(winreg.HKEY_CURRENT_USER, "DisplayVersion") != manifest["version"]:
            raise AssertionError("Per-user uninstall registration is missing or has the wrong version")
        if registry_value(winreg.HKEY_CURRENT_USER, "Inno Setup: Language") != args.language:
            raise AssertionError("The selected language was not saved for the uninstaller")
        if registry_value(winreg.HKEY_LOCAL_MACHINE, "DisplayName") is not None:
            raise AssertionError("The installer wrote a machine-wide registration")
        print(f"PASS per-user installation into a Unicode/spaced path; all {len(manifest['files'])} file hashes match", flush=True)
        report["firstRun"] = first_run(target, output)
        # The launcher was directed outside the program tree. Its normal first
        # launch must not turn the program folder back into a portable profile.
        verify_payload(target, manifest["files"])
        extra = target / "user-owned.txt"
        extra.write_bytes(b"a file not owned by the installer\n")
        run_setup(args.setup, target, output / "reinstall.log", language=args.language)
        verify_payload(target, manifest["files"])
        if extra.read_bytes() != b"a file not owned by the installer\n":
            raise AssertionError("Reinstall removed an unowned file")
        print("PASS reinstall/update preserves unowned files and restores the audited program payload", flush=True)
        uninstaller = target / "unins000.exe"
        if not uninstaller.is_file():
            raise AssertionError("Uninstaller is missing")
        result = subprocess.run([str(uninstaller), "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART",
                                 f"/LOG={output / 'uninstall.log'}"], timeout=120, check=False)
        if result.returncode != 0:
            raise AssertionError(f"Uninstall failed ({result.returncode})")
        uninstalled = True
        for entry in manifest["files"]:
            if (target / entry["path"]).exists():
                raise AssertionError(f"Uninstall left an installed program file: {entry['path']}")
        if extra.read_bytes() != b"a file not owned by the installer\n":
            raise AssertionError("Uninstall removed an unowned file")
        if hashlib.sha256(external_data.read_bytes()).hexdigest() != external_hash:
            raise AssertionError("Uninstall changed the synthetic external user data")
        if registry_value(winreg.HKEY_CURRENT_USER, "DisplayName") is not None:
            raise AssertionError("Uninstall registration was not removed")
        report["lifecyclePassed"] = True
        report["unownedAndExternalUserDataPreserved"] = True
        print("PASS uninstall removes only registered program files, removes its HKCU entry and preserves all canaries", flush=True)
    finally:
        if not uninstalled and (target / "unins000.exe").is_file() and (target / ".lumen-installed").is_file():
            subprocess.run([str(target / "unins000.exe"), "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART"],
                           timeout=120, check=False)
        (output / "lifecycle-report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
        print(f"Isolated installer test evidence: {output}", flush=True)


if __name__ == "__main__":
    main()
