# Windows installer

`scripts/lumen/installer/Lumen.iss` builds the independent Lumen installer with
Inno Setup 6.7+. This is separate from the inherited NSIS template. The latter
is not used by `scripts/lumen/build-installer.ps1`.

## Behavior

- Black (`#000000`) AMOLED background, the user's existing Lumen logo, dark
  controls and title bar. High-contrast mode keeps the system's accessibility
  styling. Russian, English and Ukrainian translations are included.
- A language selector (`Русский / English / Українська`) appears on every
  interactive start, even when the language matches Windows or a previous
  installation. The previous choice is used only as the default. All wizard
  pages, buttons, shortcut options, safety messages and uninstall messages use
  the selected language. `/LANG=ru`, `/LANG=en` and `/LANG=uk` remain available
  for unattended setup.
- The welcome screen contains only the logo, Lumen and a short Minecraft Java
  subtitle. There are no promotional paragraphs about accounts, test builds,
  administrator privileges or the theme.
- Installation is for the current user, without elevation. The default program
  directory is `%LOCALAPPDATA%\Programs\Lumen`. The directory and optional Start
  menu/desktop shortcuts can be selected in the wizard.
- The installed runtime has **no** `portable.txt` or `UserData` folder. Existing
  application code therefore uses `%APPDATA%\Lumen` for persistent data. Explicit
  `--dir` / `LUMEN_DATA_DIR` overrides remain supported.
- No Minecraft, Java runtime, user mod, account, token, saved world, cache, test
  executable, screenshot or developer log is bundled. Required dependencies and
  license notices **are** bundled. First launch uses the normal setup wizard;
  AMOLED is the default, MCP is off and agent permissions are denied.
- The bundled `skin-loaders.zip` contains Lumen's own experimental local-skin
  adapters, not user mods or skins. They are installed only in opted-in game
  instances; see [LOCAL-SKINS.md](LOCAL-SKINS.md).
- Setup performs no automatic migration, MCP-client reconfiguration, download,
  system-wide registry change or file association. Starting in 1.0.5, the
  launcher itself offers optional daily checks and confirmed updates from
  `WebKosha/Lumen`; see [UPDATES.md](UPDATES.md). Setup alone never checks online.
- A nonempty destination must be a previously installed Lumen runtime marked
  `.lumen-installed`. Portable profiles, profile-data locations, system paths and
  reparse-point destinations are refused instead of being converted or cleaned.
- Uninstall tracks only files and shortcuts installed by this setup. There are
  deliberately no `[InstallDelete]`, `[UninstallDelete]` or recursive-delete code
  sections. User data and unowned files are retained.
- Setup does not forcibly close or restart an open launcher. Close a running
  **installed** Lumen before replacing it. Other portable copies are untouched.
- With `/LUMENWAITPID=<pid>`, Setup first waits up to 30 seconds for the updating
  launcher to exit on its own. It aborts on timeout and never terminates it.
- Telegram in the launcher, setup metadata and installed readme is
  `https://t.me/Project_Lumen`.

## Build

Run from the source root in PowerShell, with the existing build tools available:

```powershell
./scripts/lumen/bootstrap-inno.ps1
./scripts/lumen/build.ps1
# Build program_info/skin-loaders.zip as documented in docs/LOCAL-SKINS.md.
./scripts/lumen/package.ps1 -Destination C:\Lumen\AgentArtifacts\FreshRuntime
./scripts/lumen/build-installer.ps1 `
  -RuntimeRoot C:\Lumen\AgentArtifacts\FreshRuntime `
  -OutputRoot C:\Lumen\Releases
```

The compiler bootstrap checks the official immutable 6.7.4 release's SHA-256
and Authenticode signature, then extracts Inno Setup in its own portable mode.
It does not register the IDE, add shortcuts or request administrator access.
Python dependencies used by the build/test scripts are local `uv run --with`
environments, not runtime requirements for users.

Each build creates a fresh workspace in `AgentArtifacts/InstallerBuild-*`.
`installer/payload.py` rejects user-data names, unrecognized files, reparse points
and missing runtime dependencies **before** copying. It does not modify the
input runtime. Only exact audited files are put in the generated `[Files]`
include; no wildcard profile directory is ever compiled into setup.

The output is `Lumen-Setup-<version>.exe` plus its `.sha256` file. Existing output
files are not overwritten. Neither the launcher nor setup is code-signed unless
a release maintainer separately supplies a signing certificate; Windows may
therefore show its standard unknown-publisher / SmartScreen notice. Do not claim
this build is signed just because its compiler download was signature-checked.

The original GPL-3.0-only source and all relevant notices must accompany any
public distribution under their licenses. Local corresponding source is this
tree, including these installer/build scripts.

## Isolated validation

```powershell
uv run --no-project python -m unittest discover `
  -s scripts/lumen/installer -p test_payload.py -v

uv run --no-project --with pywinauto --with psutil --with pillow python `
  scripts/lumen/installer/test-ui.py `
  --setup <setup.exe> --output <new-screenshot-directory>

uv run --no-project --with pywinauto --with psutil --with pillow python `
  scripts/lumen/installer/test-lifecycle.py `
  --setup <setup.exe> --manifest <payload.sha256.json> `
  --artifacts C:\Lumen\AgentArtifacts
```

The UI test targets only its own setup window handles, without global mouse or
keyboard input. Without passing `/LANG`, it selects each language in the real
dropdown, checks localized text/buttons and the black background of the three
pre-install screens, exercises the translated unsafe-destination warning and
cancels without installing. The lifecycle test also accepts `--language en` or
`--language uk` and checks that the choice is saved for the uninstaller.

The lifecycle test refuses to run if an installed copy already has this
installer's AppId. Otherwise it uses a new sandbox with a Unicode/spaced path,
checks every installed payload hash, starts the actual installed runtime with a
separate empty `LUMEN_DATA_DIR`, reinstalls, uninstalls and verifies synthetic
world/unowned-file canaries remain. No game is launched. The temporary HKCU
uninstall entry is removed by the tested uninstaller, not by broad registry
cleanup. Test evidence is kept outside both the release and the working profile.

`installer/publish-release.py` checks successful UI and lifecycle reports for the
chosen setup before publishing it. It also creates a separate corresponding
source ZIP, a brief release readme and SHA-256 checksums. Source and test evidence
are not embedded in the end-user installer. Existing release files are never
replaced by this helper.
