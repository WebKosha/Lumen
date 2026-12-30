"""Publish an already-tested installer and corresponding source, never a profile."""

import argparse
import hashlib
import json
import os
import shutil
import stat
import tempfile
import zipfile
from pathlib import Path


def sha256(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def source_files(root):
    excluded_dirs = {".git", "__pycache__", ".opencode", ".idea", ".vscode"}
    private = {"accounts.json", "lumen.cfg", "mcp-access.dat", "access-token", ".env"}
    for directory, dirs, files in os.walk(root, followlinks=False):
        dirs[:] = [name for name in dirs if name not in excluded_dirs]
        for name in (*dirs, *files):
            path = Path(directory) / name
            info = path.lstat()
            if stat.S_ISLNK(info.st_mode) or (getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT):
                raise ValueError(f"Unexpected link in source archive: {path.relative_to(root)}")
            if name.casefold() in private:
                raise ValueError(f"Personal file in source tree; refusing publication: {path.relative_to(root)}")
        for name in sorted(files):
            if not name.endswith((".pyc", ".pyo")):
                yield Path(directory) / name


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--setup", type=Path, required=True)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--ui-report", type=Path, required=True)
    parser.add_argument("--lifecycle-report", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--artifacts", type=Path, required=True)
    args = parser.parse_args()
    args.setup = args.setup.absolute()
    args.source = args.source.absolute()
    payload = json.loads(args.manifest.read_text(encoding="utf-8"))
    version = payload["version"]
    if args.setup.name != f"Lumen-Setup-{version}.exe":
        raise ValueError("Installer filename does not match the audited runtime version")
    lifecycle = json.loads(args.lifecycle_report.read_text(encoding="utf-8"))
    if (Path(lifecycle["setup"]) != args.setup or not lifecycle.get("lifecyclePassed")
            or not lifecycle.get("unownedAndExternalUserDataPreserved")):
        raise ValueError("This exact setup must pass isolated install/reinstall/uninstall tests")
    if lifecycle["payloadFiles"] != len(payload["files"]):
        raise ValueError("Tested payload count differs from the audited runtime")
    ui = json.loads(args.ui_report.read_text(encoding="utf-8"))
    if {item["language"] for item in ui} != {"ru", "en", "uk"}:
        raise ValueError("All three installer languages must be tested")
    if not all(item.get("cancelledWithoutInstalling") and len(item["screens"]) == 3
               and all(screen["pureBlack"] >= 0.55 for screen in item["screens"]) for item in ui):
        raise ValueError("Minimal black UI and safe cancellation have not been verified")
    language_names = {"ru": "Русский", "en": "English", "uk": "Українська"}
    if not all(item.get("localizedTextVerified")
               and item.get("languageSelection", {}).get("selected") == language_names[item["language"]]
               and set(item["languageSelection"]["choices"]) == {"Русский", "English", "Українська"}
               for item in ui):
        raise ValueError("Language selection and translated text must be verified through the interactive UI")
    names = [args.setup.name, f"Lumen-{version}-source.zip", f"Lumen-{version}-README.txt",
             args.setup.name + ".sha256", f"Lumen-{version}-checksums.sha256"]
    if any((args.output / name).exists() for name in names):
        raise ValueError("A release output already exists; existing releases will not be overwritten")
    args.artifacts.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=f"InstallerPublish-{version}-", dir=args.artifacts) as temporary:
        stage = Path(temporary)
        shutil.copy2(args.setup, stage / args.setup.name)
        installer_hash = sha256(args.setup)
        if sha256(stage / args.setup.name) != installer_hash:
            raise ValueError("Copying the tested setup failed its SHA-256 check")
        source_count = 0
        with zipfile.ZipFile(stage / names[1], "x", compression=zipfile.ZIP_DEFLATED, compresslevel=7) as archive:
            for path in source_files(args.source):
                relative = path.relative_to(args.source)
                archive.write(path, (Path(f"Lumen-{version}-source") / relative).as_posix())
                source_count += 1
        shutil.copy2(Path(__file__).with_name("RELEASE-README.txt"), stage / names[2])
        sums = [f"{sha256(stage / name)}  {name}\n" for name in names[:3]]
        (stage / names[3]).write_text(sums[0], encoding="ascii")
        (stage / names[4]).write_text("".join(sums), encoding="ascii")
        args.output.mkdir(parents=True, exist_ok=True)
        entries = []
        for name in names:
            file = stage / name
            entry = {"file": name, "bytes": file.stat().st_size, "sha256": sha256(file)}
            # Same-volume rename exposes only completed files and never overwrites
            # an existing Windows release file.
            file.rename(args.output / name)
            entries.append(entry)
        report = {"version": version, "testedSetup": str(args.setup), "installerSha256": installer_hash,
                  "payloadFiles": len(payload["files"]), "sourceFiles": source_count, "files": entries,
                  "uiReport": str(args.ui_report), "lifecycleReport": str(args.lifecycle_report)}
        (args.artifacts / f"release-{version}.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
        print(f"Published tested minimal AMOLED installer: {args.output / args.setup.name}")
        print(f"SHA-256: {installer_hash}")
        print(f"Clean payload: {len(payload['files'])} files; source archive: {source_count} files.")


if __name__ == "__main__":
    main()
