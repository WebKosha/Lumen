# Accounts in Lumen 1.1.1

## Ely.by

This build uses Lumen's own public Desktop application, client ID `lumen`.
There is no client secret in the executable or source. Sign-in uses Qt's
authorization-code flow with S256 PKCE and a temporary callback on
`127.0.0.1`. The password is entered only on `https://account.ely.by` in the
user's browser; Lumen does not ask for it.

Open **Settings → Accounts → Add Ely.by**, then **Sign in with Ely.by**.
Check that the consent page names **Lumen**, approve it, and return to the
launcher. Cancellation closes the local callback. The sign-in attempt expires
after five minutes. The launcher requests `account_info`, `offline_access`
and `minecraft_server_session`; it does not request permission to change skins.

After sign-in, the account's existing skin is retrieved with its profile.
**Manage skins** opens Ely.by's skin page. Changes there are managed by Ely.by,
not uploaded by the local PNG editor. The game's Ely.by skin integration is
separate from the optional offline PNG fallback adapter.

The provider accepted the `lumen` registration, scopes, loopback redirect and
S256 parameters in a no-login preflight. That is not the same as a completed
user sign-in; real login, profile retrieval and refresh need the user's
interactive check before being described as end-to-end verified.

## Microsoft

Microsoft sign-in is enabled with the public client ID
`c36a9fb6-4f2a-41ff-90bd-ae7cc92031eb`, the application registration used by
Prism Launcher and Freesm. This is not a client secret or a Lumen-owned
registration. The consent page may display **Prism Launcher**. Lumen is not
affiliated with or endorsed by Prism Launcher.

Open **Settings → Accounts → Add Microsoft** and use the browser or device code.
Enter credentials only on Microsoft's website. The normal Xbox/Minecraft
authentication and ownership checks remain in place; a Minecraft Java license
is required. Access depends on the availability of the shared registration.

Synthetic tests cover PKCE, a real local callback and refresh-request formatting.
These tests are not a completed user login: Microsoft consent, Xbox authorization
and Minecraft profile retrieval need an interactive account check.

Both upstream projects ask rebranded builds to change application credentials:
[Freesm's build configuration](https://github.com/FreesmTeam/FreesmLauncher/blob/8dc1f1051f8268a6161f4d9a24f18eb508068417/CMakeLists.txt#L268-L279).
No separate permission to use the registration in Lumen has been obtained.
The shared ID is included by the Lumen maintainer's explicit choice. A future
Lumen-owned registration can replace it through `Launcher_MSA_CLIENT_ID` at build
time, or `MSAClientIDOverride` in the launcher's API settings.

## Offline

Offline profiles and the local PNG skin editor do not require an OAuth
application or an online account. They do not authenticate to Microsoft,
Ely.by or servers that require those accounts.
