# Lumen 1.1

## Added

- Microsoft sign-in enabled through Prism Launcher's public application registration.
- Ely.by browser sign-in using Lumen's own public application and S256 PKCE.
- A local PNG skin editor with 3D painting, a 2D texture view, fill, eyedropper,
  undo/redo, and import/export.
- Visibility controls for every body part and each of its layers. Hide a limb
  to paint the surfaces behind it; the underlying PNG stays untouched.
- Optional bundled skin adapters and local-network skin sharing, starting with
  supported Minecraft 1.12.2 loader combinations.
- TTF/OTF font import and a GitHub link next to Telegram.

## Improved

- Skin management now works from both the profile menu and account settings,
  without requiring a default account or a selected account row.
- Closed settings fields no longer change when you scroll past them.
- Clearer font selection and no stuck highlight on the settings button.
- Instance names no longer lose their lower lines to sidebar padding.
- An already-configured launcher opens without requiring an account; sign-in remains available in settings.

## Performance

See the measured startup time and launcher-only RAM usage in the [README](../README.md).

## Download

Use `Lumen-Setup-1.1.exe` for Windows x64. The release also includes
`skin-loaders.zip`, source code and SHA-256 checksums.

Skin adapters are experimental and disabled by default; other skin providers
keep priority. The full game-version matrix and two-computer LAN play have not
been game-tested. [Skin guide and compatibility details](LOCAL-SKINS.md).
The Windows binaries are not code-signed yet.

Microsoft sign-in uses a shared Prism registration, not a Lumen-owned app;
interactive account sign-in has not been end-to-end verified. CurseForge
requires an API key. [Account setup and verification](ACCOUNTS.md).
