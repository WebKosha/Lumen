// SPDX-License-Identifier: GPL-3.0-only
#include "LumenTheme.h"
#include "AdaptiveTheme.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QSaveFile>
#include <algorithm>
#include <cmath>

LumenThemeData LumenThemeData::freesmTheme()
{
    LumenThemeData theme;
    theme.name = "FreesmTheme";
    theme.colors = {
        { "window", QColor("#11111b") }, { "panel", QColor("#1e1e2e") },
        { "base", QColor("#181825") }, { "text", QColor("#cdd6f4") },
        { "muted", QColor("#9399b2") }, { "accent", QColor("#cba6f7") },
        { "accentText", QColor("#11111b") }, { "border", QColor("#313244") },
        { "titleBar", QColor("#11111b") }, { "titleText", QColor("#cdd6f4") }
    };
    return theme;
}

QStringList LumenThemeData::colorKeys()
{
    return { "window", "panel", "base", "text", "muted", "accent", "accentText", "border", "titleBar", "titleText" };
}

QByteArray LumenThemeData::encode() const
{
    QJsonObject values;
    for (const auto& key : colorKeys())
        values.insert(key, colors.value(key).name());
    return QJsonDocument(QJsonObject{
        { "format", "lumen-theme" }, { "version", 1 }, { "name", name }, { "colors", values },
        { "fontFamily", fontFamily }, { "fontSize", fontSize }, { "radius", radius }, { "spacing", spacing }
    }).toJson();
}

Result<LumenThemeData> LumenThemeData::decode(const QByteArray& bytes)
{
    if (bytes.size() > 64 * 1024)
        return std::unexpected(QObject::tr("Theme exceeds 64 KiB"));
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return std::unexpected(QObject::tr("Invalid theme JSON"));
    const auto root = document.object();
    if (root.value("format") != "lumen-theme" || root.value("version").toInt() != 1)
        return std::unexpected(QObject::tr("Unsupported theme format"));
    // Version 1 allowed omitted color keys. Keep the previous fallback palette
    // for existing partial custom themes; newly saved themes contain every key.
    auto result = freesmTheme();
    result.name = root.value("name").toString().trimmed();
    result.fontFamily = root.value("fontFamily").toString(result.fontFamily);
    if (result.name.isEmpty() || result.name.size() > 64 || result.name.contains(QChar::Null))
        return std::unexpected(QObject::tr("Theme name must contain 1–64 characters"));
    if (result.fontFamily.isEmpty() || result.fontFamily.size() > 100 || result.fontFamily.contains(QChar::Null) ||
        result.fontFamily.contains('\n') || result.fontFamily.contains('\r') || result.fontFamily.contains('"') ||
        result.fontFamily.contains(';') || result.fontFamily.contains('{') || result.fontFamily.contains('}') ||
        result.fontFamily.contains('\\'))
        return std::unexpected(QObject::tr("Invalid font family"));
    auto integer = [&root](const char* key, int minimum, int maximum, int fallback) -> Result<int> {
        if (!root.contains(key))
            return fallback;
        const auto value = root.value(key);
        const auto number = value.toDouble(-1);
        if (!value.isDouble() || number != std::floor(number) || number < minimum || number > maximum)
            return std::unexpected(QObject::tr("Invalid theme setting: %1").arg(QLatin1String(key)));
        return int(number);
    };
    TRY_INTO(result.radius, integer("radius", 0, 20, result.radius));
    TRY_INTO(result.spacing, integer("spacing", 3, 14, result.spacing));
    TRY_INTO(result.fontSize, integer("fontSize", 8, 20, result.fontSize));
    if (!root.value("colors").isObject())
        return std::unexpected(QObject::tr("Theme colors are missing"));
    const auto values = root.value("colors").toObject();
    for (const auto& key : colorKeys()) {
        if (!values.contains(key))
            continue;
        const QColor color(values.value(key).toString());
        if (!color.isValid() || color.alpha() != 255)
            return std::unexpected(QObject::tr("Invalid opaque color: %1").arg(key));
        result.colors[key] = color;
    }
    return result;
}

Result<LumenThemeData> LumenThemeData::load(const QString& filename)
{
    QFile file(filename);
    if (!file.open(QIODevice::ReadOnly))
        return std::unexpected(file.errorString());
    return decode(file.read(64 * 1024 + 1));
}

Result<> LumenThemeData::save(const QString& filename) const
{
    const auto bytes = encode();
    TRY(decode(bytes));
    QSaveFile file(filename);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return std::unexpected(file.errorString());
    return {};
}

QPalette LumenThemeData::palette() const
{
    QPalette palette;
    const QMap<QPalette::ColorRole, QString> roles{
        { QPalette::Window, "window" }, { QPalette::WindowText, "text" }, { QPalette::Base, "base" },
        { QPalette::AlternateBase, "panel" }, { QPalette::ToolTipBase, "panel" }, { QPalette::ToolTipText, "text" },
        { QPalette::Text, "text" }, { QPalette::Button, "panel" }, { QPalette::ButtonText, "text" },
        { QPalette::BrightText, "accent" }, { QPalette::Link, "accent" }, { QPalette::Highlight, "accent" },
        { QPalette::HighlightedText, "accentText" }, { QPalette::PlaceholderText, "muted" }, { QPalette::Accent, "accent" }
    };
    for (auto it = roles.cbegin(); it != roles.cend(); ++it)
        palette.setColor(it.key(), colors.value(it.value()));
    // Native Fusion subcontrols also use bevel roles. Use the same flat border
    // token instead of inheriting unrelated bright/dark system frame colors.
    for (auto role : { QPalette::Light, QPalette::Midlight, QPalette::Mid, QPalette::Dark, QPalette::Shadow })
        palette.setColor(role, colors.value("border"));
    palette = ITheme::fadeInactive(palette, 0.5, colors.value("window"));
    for (auto role : { QPalette::WindowText, QPalette::Text, QPalette::ButtonText })
        palette.setColor(QPalette::Disabled, role, colors.value("muted"));
    return palette;
}

QString LumenThemeData::styleSheet() const
{
    auto qss = QStringLiteral(R"QSS(
QWidget { color: $text; font-family: "$font"; font-size: $sizept; selection-background-color: $accent; selection-color: $accentText; outline: none; }
QMainWindow, QDialog, QWizard, QMenuBar, QStatusBar { background: $window; }
QWidget[lumenAuxiliaryChrome="true"] { border: none; }
QFrame { border: none; }
QStackedWidget { border: none; background: $window; }
QScrollArea, QScrollArea > QWidget, QScrollArea > QWidget > QWidget { background: $window; }
QToolBar { background: $window; border: none; spacing: 3px; padding: 5px; }
QToolBar::separator { background: $border; width: 1px; height: 1px; margin: 4px; }
QDockWidget { background: $window; }
QDockWidget::title { background: $window; border: none; padding: 5px; }
QMenu { background: $panel; border: 1px solid $border; padding: 4px; }
QMenu::item, QMenuBar::item { padding: $spacingpx 12px; border-radius: $radiuspx; }
QMenu::item:selected, QMenuBar::item:selected { background: $border; }
QPushButton, QToolButton, QComboBox { background: $panel; border: 1px solid $border; border-radius: $radiuspx; padding: $spacingpx 10px; }
QToolButton { padding: 5px; }
QToolButton#lumenTelegramLink, QToolButton#lumenGithubLink { background: transparent; border: none; padding: 5px; }
QToolButton#lumenTelegramLink:hover, QToolButton#lumenGithubLink:hover { background: $panel; }
QToolButton[popupMode="1"], QToolButton[popupMode="MenuButtonPopup"] { padding-right: 27px; }
QToolButton::menu-button { subcontrol-origin: padding; subcontrol-position: top right; width: 22px; border: none; border-left: 1px solid $border; border-top-right-radius: $radiuspx; border-bottom-right-radius: $radiuspx; }
QToolButton::menu-button:hover { background: $border; }
QToolButton::menu-arrow { width: 10px; height: 10px; }
QComboBox { padding-right: 28px; }
QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: top right; width: 22px; border: none; }
QHeaderView::section { background: $panel; color: $text; border: none; border-bottom: 1px solid $border; padding: 5px; }
QTableView { gridline-color: $border; }
QSplitter::handle { background: $window; }
QStatusBar::item { border: none; }
QPushButton:hover, QToolButton:hover, QComboBox:hover { border-color: $accent; }
QPushButton:focus, QToolButton:focus, QComboBox:focus { border-color: $accent; }
QPushButton:pressed, QToolButton:pressed, QToolButton:checked { background: $border; }
QPushButton:default, QPushButton[accent="true"] { background: $accent; color: $accentText; border-color: $accent; }
QPushButton[lumenToggle="true"]:checked { background: $accent; color: $accentText; border-color: $accent; }
QPushButton:disabled, QToolButton:disabled { color: $muted; }
QLineEdit, QTextEdit, QPlainTextEdit, QSpinBox, QDoubleSpinBox { background: $base; border: 1px solid $border; border-radius: $radiuspx; padding: 5px; }
QLineEdit:focus, QTextEdit:focus, QPlainTextEdit:focus, QSpinBox:focus { border-color: $accent; }
QAbstractItemView { background: $base; border: 1px solid $border; border-radius: $radiuspx; alternate-background-color: $panel; }
QAbstractItemView::item { padding: 5px; border-radius: $radiuspx; }
/* Multi-column views paint one item per cell. Rounding every cell splits a
   selected row at each column boundary (accounts, versions, mods, languages). */
QTreeView::item, QTableView::item { border-radius: 0; }
QAbstractItemView::item:selected { background: $accent; color: $accentText; border: none; outline: none; }
QComboBox QAbstractItemView { background: $panel; }
InstanceView { background: $base; border: none; }
QGroupBox { border: 1px solid $border; border-radius: $radiuspx; margin-top: 16px; padding: 12px 8px 8px; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 5px; color: $muted; }
QTabWidget::pane { border: none; }
QAbstractItemView#settingsPageList, QAbstractItemView#languageView { border: none; border-radius: 0; background: $window; }
QAbstractItemView#settingsPageList { selection-color: $sidebarInk; }
QAbstractItemView#settingsPageList::item:selected { color: $sidebarInk; }
QTabBar::tab { background: $window; padding: $spacingpx 12px; border-bottom: 2px solid transparent; }
QTabBar::tab:selected { background: $panel; border-bottom-color: $accent; }
QProgressBar { border: 1px solid $border; border-radius: $radiuspx; background: $base; text-align: center; min-height: 16px; }
QProgressBar::chunk { background: $accent; border-radius: $radiuspx; }
QScrollBar:vertical { background: $window; width: 12px; margin: 0; }
QScrollBar:horizontal { background: $window; height: 12px; margin: 0; }
QScrollBar::handle { background: $border; border-radius: 5px; min-width: 12px; min-height: 20px; }
QScrollBar::handle:hover { background: $muted; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QToolTip { background: $panel; color: $text; border: 1px solid $border; padding: 5px; }
)QSS");
    // PageModel uses the same foreground for QIcon::Selected. Keep the theme's
    // own accentText everywhere else, including buttons and editable text.
    qss.replace("$sidebarInk", AdaptiveTheme::materialForeground(colors.value("accent")).name());
    // Longest tokens first: $accent must not partially replace $accentText.
    auto keys = colorKeys();
    std::sort(keys.begin(), keys.end(), [](const QString& a, const QString& b) { return a.size() > b.size(); });
    for (const auto& key : keys)
        qss.replace('$' + key, colors.value(key).name());
    auto escapedFont = fontFamily;
    escapedFont.replace('\\', "\\\\").replace('"', "\\\"");
    return qss.replace("$font", escapedFont).replace("$size", QString::number(fontSize))
        .replace("$spacing", QString::number(spacing)).replace("$radius", QString::number(radius));
}

QString LumenTheme::name()
{
    return m_id == "lumen" ? QObject::tr("AMOLED (default)") : m_data.name;
}
