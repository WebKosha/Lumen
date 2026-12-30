# Bundled translation catalogs

Lumen contains exactly English (`en_US`), Russian (`ru`) and Ukrainian (`uk`).
English source strings and Lumen-specific translations are maintained with the
application. Russian and Ukrainian base catalogs are derived from the Prism
Launcher translation community's catalogs, under Apache-2.0. The original files
are retained unmodified in `upstream/`; the license is included in the portable
package as `TRANSLATIONS-LICENSE.txt`.

Source: <https://github.com/PrismLauncher/Translations> (retrieved 2026-12-29).

SHA-256 of the original files:

- `uk.ts`: `63f37a03020eadc8f7cf2f8703fd96f70ecccc774646d996f7879c877e81d7b5`
- `ru.ts`: `6acdbe427ab41756ec4f03c7dff70af408ed4b2a15503c11788b09eba0ea6bb0`
- `LICENSE`: `a8ad31b1c3f40dca5a84119351b8fa8ddc868edd77fad8a8ebf6d8f2d16fa4ae`

`uk-completions.json` completes 101 unfinished messages and reviews/corrects
additional entries, including missing format arguments and plural messages.
`lumen-strings.json` and `lumen-extra-strings.json` cover Lumen/Freesm-specific UI,
new settings, theme/background controls and common Qt dialog labels in all three
languages. No completeness statistics from remote servers are used.

Rebuild/validate the embedded catalogs with:

```powershell
uv run python scripts/lumen/prepare-translations.py
```

This uses only the checked-in inputs. The application never downloads language
indexes or translations. Old external language files are ignored, not deleted.
