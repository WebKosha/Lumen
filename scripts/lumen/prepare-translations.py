"""Build deterministic offline catalogs; keep upstream TS files unchanged."""
from pathlib import Path
import json
import re
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2] / "program_info/translations"
completions = json.loads((ROOT / "uk-completions.json").read_text("utf-8"))
placeholder = re.compile(r"%L?\d+|%n")
report = {}
for language in ("ru", "uk"):
    catalog = []
    missing = []
    completed = 0
    revised = 0
    for context in ET.parse(ROOT / "upstream" / (language + ".ts")).getroot().findall("context"):
        for message in context.findall("message"):
            translation = message.find("translation")
            if translation is not None and translation.get("type") in ("vanished", "obsolete"):
                continue
            source = message.findtext("source", "")
            forms = [item.text or "" for item in translation.findall("numerusform")] if translation is not None else []
            if not forms:
                forms = [translation.text or ""] if translation is not None else []
            unfinished = translation is None or translation.get("type") == "unfinished" or not all(forms)
            if language == "uk" and source in completions:
                value = completions[source]
                forms = value if isinstance(value, list) else [value]
                assert all(set(placeholder.findall(form)) == set(placeholder.findall(source)) for form in forms), source
                completed += int(unfinished)
                revised += int(not unfinished)
                unfinished = False
            if unfinished:
                missing.append({"context": context.findtext("name"), "source": source})
                continue
            assert all(set(placeholder.findall(form)) == set(placeholder.findall(source)) for form in forms), source
            catalog.append([context.findtext("name"), source, message.findtext("comment", ""), forms])
    if missing:
        raise SystemExit(f"{language}: {len(missing)} unfinished entries: {missing[:5]}")
    content = {"language": language, "translated": len(catalog), "total": len(catalog), "entries": catalog}
    (ROOT / f"catalog-{language}.json").write_text(json.dumps(content, ensure_ascii=False, separators=(",", ":")), "utf-8")
    report[language] = {"translated": len(catalog), "unfinished": 0, "completed_in_lumen": completed, "reviewed_or_revised": revised}
(ROOT / "coverage.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", "utf-8")
overrides = {}
for filename in ("lumen-strings.json", "lumen-extra-strings.json", "minecraft-options-strings.json", "local-skin-strings.json"):
    for source, translations in json.loads((ROOT / filename).read_text("utf-8")).items():
        normalized = " ".join(source.split())
        assert normalized not in overrides, f"Duplicate UI override: {source}"
        overrides[normalized] = translations
        assert isinstance(translations, list) and len(translations) == 3, source
        for translation in translations:
            forms = translation if isinstance(translation, list) else [translation]
            assert forms and all(isinstance(form, str) and form for form in forms), source
            assert all(set(placeholder.findall(form)) == set(placeholder.findall(source)) for form in forms), source
print(json.dumps(report, ensure_ascii=False))
print(f"Validated {len(overrides)} Lumen UI overrides in English, Russian and Ukrainian.")
