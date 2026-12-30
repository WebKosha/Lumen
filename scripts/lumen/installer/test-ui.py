"""Exercise only this test's setup windows; never send global mouse/key input."""

import argparse
import ctypes
import json
import subprocess
from pathlib import Path

import psutil
import win32con
import win32gui
import win32ui
from PIL import Image
from pywinauto import Desktop
from pywinauto.timings import wait_until_passes


LANGUAGES = {
    "ru": {
        "name": "Русский", "next": "Далее", "back": "Назад", "cancel": "Отмена",
        "install": "Установить", "yes": "Да", "welcome": "Лаунчер Minecraft Java",
        "directory": "Выберите папку для файлов программы. Данные Minecraft будут храниться отдельно.",
        "data": "Данные:", "shortcuts": "Где создать ярлыки Lumen?",
        "unsafe": "Ничего не было удалено.", "existingPrompt": "уже существует.",
        "cancelPrompt": "Установка не завершена",
    },
    "en": {
        "name": "English", "next": "Next", "back": "Back", "cancel": "Cancel",
        "install": "Install", "yes": "Yes", "welcome": "Minecraft Java launcher",
        "directory": "Choose a folder for the program. Minecraft data will be stored separately.",
        "data": "Data:", "shortcuts": "Where should Lumen shortcuts be created?",
        "unsafe": "Nothing has been deleted.", "existingPrompt": "already exists.",
        "cancelPrompt": "Setup is not complete",
    },
    "uk": {
        "name": "Українська", "next": "Далі", "back": "Назад", "cancel": "Скасувати",
        "install": "Встановити", "yes": "Так", "welcome": "Лаунчер Minecraft Java",
        "directory": "Оберіть теку для файлів програми. Дані Minecraft зберігатимуться окремо.",
        "data": "Дані:", "shortcuts": "Де створити ярлики Lumen?",
        "unsafe": "Нічого не було видалено.", "existingPrompt": "вже існує.",
        "cancelPrompt": "Встановлення не завершено",
    },
}


def process_ids(process):
    try:
        return {process.pid, *(p.pid for p in psutil.Process(process.pid).children(recursive=True))}
    except psutil.NoSuchProcess:
        return {process.pid}


def owned_windows(process):
    ids = process_ids(process)
    return [window for window in Desktop(backend="win32").windows(visible_only=True)
            if window.process_id() in ids]


def wizard_for(process):
    for window in owned_windows(process):
        if window.class_name() == "TWizardForm":
            return window
    raise RuntimeError("Setup window is not ready")


def visible_text(window):
    return "\n".join(control.window_text().replace("&", "")
                     for control in window.descendants() if control.is_visible())


def assert_text(window, *expected):
    text = visible_text(window)
    for caption in expected:
        if caption not in text:
            raise AssertionError(f"Missing localized text {caption!r}: {text!r}")


def dialog_with_text(process, caption):
    for window in owned_windows(process):
        if window.class_name() != "TWizardForm" and caption in visible_text(window):
            return window
    raise RuntimeError(f"Waiting for localized dialog: {caption}")


def select_language(process, language, screenshot):
    def find_selector():
        for window in owned_windows(process):
            if window.class_name() == "TSelectLanguageForm":
                return window
        raise RuntimeError("The installer did not show its language selector")

    selector = wait_until_passes(30, 0.2, find_selector)
    combos = [control for control in selector.descendants() if "ComboBox" in control.class_name()]
    if len(combos) != 1:
        raise AssertionError("Expected a single language dropdown")
    combo = combos[0]
    names = combo.item_texts()
    if set(names) != {item["name"] for item in LANGUAGES.values()}:
        raise AssertionError(f"Unexpected language choices: {names!r}")
    combo.select(LANGUAGES[language]["name"])
    result = capture(selector, screenshot, check_amoled=False)
    result["choices"] = names
    result["selected"] = combo.selected_text()
    press(selector, ("OK", "ОК"))
    return result


def button(window, prefixes):
    for control in window.descendants():
        text = control.window_text().replace("&", "").strip()
        if control.is_visible() and control.is_enabled() and control.class_name() in {"TNewButton", "Button"}:
            if any(text.startswith(prefix) for prefix in prefixes):
                return control
    raise RuntimeError(f"No enabled button {prefixes}: " + repr(
        [(c.class_name(), c.window_text()) for c in window.descendants() if c.is_visible()]))


def press(window, captions):
    # Win32 wrapper.click() sends a simulated mouse press at (0, 0), which
    # can miss a rounded Inno button or race the dismissal of a modal dialog.
    # Post one command to the exact enabled button; never repeat an action
    # while the wizard is advancing to the page with the Install button.
    def ready():
        if not window.is_enabled():
            raise RuntimeError('Waiting for modal dialog to close')
        return button(window, captions)

    control = wait_until_passes(10, 0.2, ready)
    win32gui.PostMessage(control.handle, win32con.BM_CLICK, 0, 0)


def capture(window, path, check_amoled=True):
    left, top, right, bottom = win32gui.GetWindowRect(window.handle)
    width, height = right - left, bottom - top
    dc = win32gui.GetWindowDC(window.handle)
    source_dc = win32ui.CreateDCFromHandle(dc)
    memory_dc = source_dc.CreateCompatibleDC()
    bitmap = win32ui.CreateBitmap()
    bitmap.CreateCompatibleBitmap(source_dc, width, height)
    memory_dc.SelectObject(bitmap)
    try:
        if not ctypes.windll.user32.PrintWindow(window.handle, memory_dc.GetSafeHdc(), 2):
            raise RuntimeError("PrintWindow failed")
        image = Image.frombuffer("RGB", (width, height), bitmap.GetBitmapBits(True), "raw", "BGRX", 0, 1)
        image.save(path)
        colors = dict((color, count) for count, color in image.getcolors(width * height))
        black = colors.get((0, 0, 0), 0) / (width * height)
        if check_amoled and black < 0.55:
            raise AssertionError(f"Installer is not AMOLED: only {black:.1%} black pixels")
        return {"image": str(path), "width": width, "height": height, "pureBlack": round(black, 4)}
    finally:
        win32gui.DeleteObject(bitmap.GetHandle())
        memory_dc.DeleteDC()
        source_dc.DeleteDC()
        win32gui.ReleaseDC(window.handle, dc)


def stop_owned(process):
    try:
        children = psutil.Process(process.pid).children(recursive=True)
    except psutil.NoSuchProcess:
        children = []
    for child in reversed(children):
        try:
            child.terminate()
        except psutil.NoSuchProcess:
            pass
    if process.poll() is None:
        process.terminate()
    try:
        process.wait(timeout=10)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait(timeout=10)


def run_language(setup, output, language):
    captions = LANGUAGES[language]
    destination = output / (language + "-cancelled-install")
    if destination.exists():
        raise RuntimeError("Test destination already exists")
    # Do not pass /LANG: exercise the choice a real user sees on Windows.
    process = subprocess.Popen([str(setup), "/SP-", f"/DIR={destination}",
                                f"/LOG={output / (language + '-ui.log')}"])
    report = {"language": language, "screens": []}
    try:
        report["languageSelection"] = select_language(process, language, output / f"{language}-language.png")
        wizard = wait_until_passes(30, 0.2, lambda: wizard_for(process))
        assert_text(wizard, captions["welcome"])
        button(wizard, (captions["cancel"],))
        report["screens"].append(capture(wizard, output / f"{language}-welcome.png"))
        press(wizard, (captions["next"],))
        wait_until_passes(10, 0.2, lambda: assert_text(wizard, captions["directory"], captions["data"]))
        button(wizard, (captions["back"],))
        report["screens"].append(capture(wizard, output / f"{language}-directory.png"))

        # Check the custom safety message in the selected language without ever
        # installing into or deleting a profile. This is only a synthetic file.
        unsafe = output / f"{language}-unsafe-folder"
        unsafe.mkdir(exist_ok=False)
        canary = unsafe / "user-owned.txt"
        canary.write_bytes(b"preserve this test file\n")
        edits = [control for control in wizard.descendants()
                 if control.is_visible() and control.class_name() == "TNewPathEdit"]
        if len(edits) != 1:
            raise AssertionError("Expected one destination edit")
        edits[0].set_edit_text(str(unsafe))
        press(wizard, (captions["next"],))
        existing = wait_until_passes(10, 0.2, lambda: dialog_with_text(process, captions["existingPrompt"]))
        press(existing, (captions["yes"],))
        error = wait_until_passes(10, 0.2, lambda: dialog_with_text(process, captions["unsafe"]))
        report["unsafeDestination"] = capture(error, output / f"{language}-unsafe.png", check_amoled=False)
        press(error, ("OK", "ОК"))
        wait_until_passes(10, 0.2, lambda: button(wizard, (captions["next"],)))
        if list(unsafe.iterdir()) != [canary] or canary.read_bytes() != b"preserve this test file\n":
            raise AssertionError("Unsafe destination check changed an unowned file")
        edits[0].set_edit_text(str(destination))
        press(wizard, (captions["next"],))
        wait_until_passes(10, 0.2, lambda: assert_text(wizard, captions["shortcuts"]))
        report["screens"].append(capture(wizard, output / f"{language}-shortcuts.png"))
        button(wizard, (captions["install"],))
        # Cancel from the last pre-install page. Standard BM_CLICK targets only
        # the known setup window, so a user's current keyboard focus is irrelevant.
        press(wizard, (captions["cancel"],))
        confirmation = wait_until_passes(10, 0.2, lambda: dialog_with_text(process, captions["cancelPrompt"]))
        report["cancelConfirmation"] = capture(confirmation, output / f"{language}-cancel.png", check_amoled=False)
        press(confirmation, (captions["yes"],))
        process.wait(timeout=20)
        if destination.exists():
            raise AssertionError("Cancelling the UI created the selected install directory")
        report["cancelledWithoutInstalling"] = True
        report["localizedTextVerified"] = True
        print(f"PASS {language}: visible language choice, translated pages/buttons/errors; cancel left no installation", flush=True)
        return report
    except Exception:
        windows = []
        for index, window in enumerate(owned_windows(process)):
            windows.append({"class": window.class_name(), "title": window.window_text(),
                            "controls": [(c.class_name(), c.window_text()) for c in window.descendants() if c.is_visible()]})
            try:
                capture(window, output / f"{language}-error-{index}.png")
            except Exception:
                pass
        (output / f"{language}-error.json").write_text(json.dumps(windows, ensure_ascii=False, indent=2), encoding="utf-8")
        raise
    finally:
        stop_owned(process)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--setup", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    reports = []
    for language in ("ru", "en", "uk"):
        reports.append(run_language(args.setup.absolute(), args.output.absolute(), language))
    (args.output / "ui-report.json").write_text(json.dumps(reports, ensure_ascii=False, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
