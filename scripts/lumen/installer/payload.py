"""Build a clean installed payload, never by cleaning a user's live profile."""

import argparse
import hashlib
import json
import os
import re
import shutil
import stat
from pathlib import Path

ROOT_FILES = {
    ".lumen-package", "portable.txt", "lumen.exe", "lumen_filelink.exe", "qt.conf",
    "qtlogging.ini", "README.txt", "LICENSE", "COPYING.md", "Lumen.png", "MCP.md",
    "BRAND-ASSETS-NOTICE.md", "COMPONENT-METADATA-NOTICE.md", "MULTIMEDIA-NOTICE.md",
    "TRANSLATIONS-LICENSE.txt", "TRANSLATIONS-NOTICE.md",
    "MINECRAFT-COMMON-OPTIONS.md",
    "skin-loaders.zip", "LOCAL-SKINS.md", "ACCOUNTS.md",
}
PLUGIN_DIRS = {"iconengines", "imageformats", "multimedia", "platforms", "styles", "tls"}
JARS = {"JavaCheck.jar", "NewLaunch.jar", "NewLaunchLegacy.jar"}
PRIVATE_NAMES = {
    "accounts.json", "lumen.cfg", "freesmlauncher.cfg", "mcp-access.dat", "access-token",
    "instances", "userdata", "saves", ".minecraft", "mods", "resourcepacks", "shaderpacks",
    "screenshots", "logs", "crash-reports", "cache", "metacache", "themes", "catpacks",
    "launchertests.exe", "testruntime", "api-keys.json", "lastlogin", "launcher_accounts.json", "local-skins",
}
OMIT = {".lumen-package", "portable.txt", "README.txt"}


def is_link(path: Path) -> bool:
    info = path.lstat()
    return stat.S_ISLNK(info.st_mode) or bool(
        getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT
    )


def validate_runtime(root: Path) -> list[Path]:
    if not root.is_dir() or not (root / ".lumen-package").is_file():
        raise ValueError("Source must be a fresh package made by package.ps1, not a user profile")
    for parent in (root, *root.parents):
        if is_link(parent):
            raise ValueError(f"Reparse points are not allowed: {parent}")
    result = []
    for directory, dirs, files in os.walk(root, followlinks=False):
        for name in (*dirs, *files):
            path = Path(directory) / name
            relative = path.relative_to(root)
            if is_link(path):
                raise ValueError(f"Reparse points are not allowed: {relative}")
            if any(part.casefold() in PRIVATE_NAMES for part in relative.parts):
                raise ValueError(f"User data or test artifact in package: {relative}")
            if any(char in name for char in '\";\r\n'):
                raise ValueError(f"Unsafe package filename: {relative}")
            if path.is_dir():
                if relative.parts[0] not in PLUGIN_DIRS | {"licenses", "jars"}:
                    raise ValueError(f"Unexpected runtime directory: {relative}")
                continue
            parts = relative.parts
            if len(parts) == 1:
                if name not in ROOT_FILES and not name.endswith(".dll"):
                    raise ValueError(f"Unexpected root file: {relative}")
            elif parts[0] in PLUGIN_DIRS:
                if len(parts) != 2 or path.suffix != ".dll":
                    raise ValueError(f"Unexpected plugin file: {relative}")
            elif parts[0] == "jars":
                if len(parts) != 2 or name not in JARS:
                    raise ValueError(f"Unexpected Java runtime file: {relative}")
            elif parts[0] != "licenses":
                raise ValueError(f"Unexpected runtime file: {relative}")
            result.append(relative)
    required = {Path(name) for name in ROOT_FILES - {"Lumen.png", "MINECRAFT-COMMON-OPTIONS.md"}}
    required |= {Path("jars") / name for name in JARS}
    required |= {Path("platforms/qwindows.dll"), Path("tls/qschannelbackend.dll"), Path("Qt6Core.dll")}
    missing = required - set(result)
    if missing:
        raise ValueError(f"Missing required runtime files: {sorted(map(str, missing))}")
    if not any(path.parts[0] == "licenses" for path in result):
        raise ValueError("Runtime license notices must be included")
    return sorted(result, key=lambda path: path.as_posix().casefold())


def make_payload(runtime: Path, output: Path, version: str, manifest: Path, include: Path) -> None:
    if not re.fullmatch(r"(?:0|[1-9][0-9]{0,5})\.(?:0|[1-9][0-9]{0,5})(?:\.(?:0|[1-9][0-9]{0,5}))?", version):
        raise ValueError("Invalid release version")
    files = validate_runtime(runtime)
    if output.exists() and (not output.is_dir() or any(output.iterdir())):
        raise ValueError("Payload destination must be empty; no existing files were changed")
    # Inspect existing ancestors before even creating an empty directory in a
    # redirected destination. A missing leaf is fine; an existing junction isn't.
    for parent in (output, *output.parents):
        if parent.exists() and is_link(parent):
            raise ValueError(f"Reparse points are not allowed in output: {parent}")
    output.mkdir(parents=True, exist_ok=True)
    for relative in files:
        if relative.as_posix() in OMIT:
            continue
        destination = output / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(runtime / relative, destination)
    shutil.copy2(Path(__file__).with_name("README.txt"), output / "README.txt")
    (output / ".lumen-installed").write_text(f"Lumen installed runtime {version}\n", encoding="utf-8")
    entries = []
    lines = ["; Generated from the audited clean runtime. No profile directories or wildcard sources."]
    for path in sorted(output.rglob("*")):
        if not path.is_file():
            continue
        relative = path.relative_to(output)
        entries.append({"path": relative.as_posix(), "bytes": path.stat().st_size,
                        "sha256": hashlib.sha256(path.read_bytes()).hexdigest()})
        folder = "{app}" if relative.parent == Path(".") else "{app}\\" + str(relative.parent)
        lines.append(f'Source: "{path.absolute()}"; DestDir: "{folder}"; Flags: ignoreversion')
    manifest.parent.mkdir(parents=True, exist_ok=True)
    include.parent.mkdir(parents=True, exist_ok=True)
    manifest.write_text(json.dumps({"version": version, "files": entries}, indent=2) + "\n", encoding="utf-8")
    include.write_text("\n".join(lines) + "\n", encoding="utf-8-sig")
    print(f"Clean installed payload: {len(entries)} files; no portable marker, user data or test tools.")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--runtime", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--version", required=True)
    parser.add_argument("--manifest", required=True, type=Path)
    parser.add_argument("--include", required=True, type=Path)
    args = parser.parse_args()
    make_payload(args.runtime.absolute(), args.output.absolute(), args.version, args.manifest, args.include)


if __name__ == "__main__":
    main()
