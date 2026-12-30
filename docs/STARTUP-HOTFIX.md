# Lumen 1.0.4 startup hotfix

## Failure and fix

The crash reported on 2026-12-30 was an access violation at EXE RVA `0xed016`.
The original release's symbols resolve this exactly to
`InstanceView::updateGeometries()`, at `model()->rowCount()`.

An initial adaptive GIF frame can apply a new application palette while the
`InstanceView` constructor is still running. Qt then asks the view to update its
geometry before `MainWindow` assigns its model. A null model is legitimate at
that point, but the old code dereferenced it. This is independent of account
authentication or network connectivity; losing connectivity coincided with a
restart that exposed the existing startup bug.

The hotfix treats an absent model as an empty list. It does not disable offline
play, remove auto colors, skip authentication checks, reset a profile, delete a
world or change network settings. The same guard is present in 1.0.5.

The emergency recovery temporarily disabled `LauncherBackgroundAutoTheme` in
the user's config after making a byte-for-byte backup, allowing the unpatched
1.0.4 to open. The real fix is the rebuilt EXE, not a permanent reset of that
setting. After installing the patched EXE, the user can turn auto colors back on.

## Reproduction and regression

`scripts/lumen/test-startup.py` creates a new synthetic data directory and uses
the included generated GIF/video fixtures. All launcher requests go through an
intentionally unavailable loopback HTTP proxy; no Windows adapter or real user
profile is changed. An offscreen Qt platform prevents disruptive crash dialogs.

Example (adjust paths):

```powershell
uv run --offline --no-project python scripts/lumen/test-startup.py `
  --exe C:\Lumen\Lumen-1.0.4-hotfix\lumen.exe `
  --plugins C:\Lumen\AgentArtifacts\TestRuntime-1.0.4 `
  --artifacts C:\Lumen\AgentArtifacts --mode gif
```

The original EXE reproduces `0xc0000005` with `--expect-crash`. The patched EXE
must survive the test window with auto colors still enabled. `--mode video`
and `--mode theme` exercise other startup configurations. Only processes owned
by the test are terminated. No Minecraft process is launched.
