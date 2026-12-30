// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2024 Tayou <git@tayou.org>
 *  Copyright (C) 2023 TheKodeToad <TheKodeToad@proton.me>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "ThemeManager.h"
#include "CustomFonts.h"

#include <QApplication>
#include <QDir>
#include <QDirListing>
#include <QIcon>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStyle>
#include <QStyleFactory>
#include "Result.h"
#include "ui/themes/CatPack.h"
#include "AdaptiveTheme.h"
#include "ui/themes/CustomTheme.h"
#include "ui/themes/WindowTheme.h"

#include "Application.h"
#include "settings/SettingsObject.h"

ThemeManager::ThemeManager() : m_windowTheme(std::make_unique<WindowTheme>())
{
    QIcon::setFallbackThemeName(QIcon::themeName());
    auto searchPaths = QIcon::themeSearchPaths();
    searchPaths.removeOne(":/icons");
    searchPaths.prepend(m_iconThemeFolder.path());
    searchPaths.prepend(":/icons");
    QIcon::setThemeSearchPaths(searchPaths);

    themeDebugLog() << "Determining System Widget Theme...";
    const auto& style = QApplication::style();
    m_defaultStyle = style->objectName();
    themeDebugLog() << "System theme seems to be:" << m_defaultStyle;

    m_defaultPalette = QApplication::palette();

    CustomFonts::load(getApplicationThemesFolder().filePath("_fonts"));
    initializeThemes();
    initializeCatPacks();
}

ThemeManager::~ThemeManager()
{
    stopSettingNewWindowColorsOnMac();
}

/// @brief Adds the Theme to the list of themes
/// @param theme The Theme to add
/// @return Theme ID
QString ThemeManager::addTheme(std::unique_ptr<ITheme> theme)
{
    QString id = theme->id();
    if (!m_themes.contains(id)) {
        m_themes.emplace(id, std::move(theme));
    } else {
        themeWarningLog() << "Theme(" << id << ") not added to prevent id duplication";
    }
    return id;
}

/// @brief Gets the Theme from the List via ID
/// @param themeId Theme ID of theme to fetch
/// @return Theme at themeId
ITheme* ThemeManager::getTheme(const QString& themeId)
{
    const auto found = m_themes.find(themeId);
    return found == m_themes.end() ? nullptr : found->second.get();
}

QString ThemeManager::addIconTheme(IconTheme theme)
{
    QString id = theme.id();
    if (!m_icons.contains(id)) {
        m_icons.emplace(id, std::move(theme));
    } else {
        themeWarningLog() << "IconTheme(" << id << ") not added to prevent id duplication";
    }
    return id;
}

void ThemeManager::initializeThemes()
{
    // Icon themes
    initializeIcons();

    // Initialize widget themes
    initializeWidgets();
}

void ThemeManager::initializeIcons()
{
    // TODO: icon themes and instance icons do not mesh well together. Rearrange and fix discrepancies!
    // set icon theme search path!
    themeDebugLog() << "<> Initializing Icon Themes";

    for (const QString& id : s_builtinIcons) {
        IconTheme theme(id, QString(":/icons/%1").arg(id));
        if (!theme.load()) {
            themeWarningLog() << "Couldn't load built-in icon theme" << id;
            continue;
        }

        addIconTheme(std::move(theme));
        themeDebugLog() << "Loaded Built-In Icon Theme" << id;
    }

    if (!m_iconThemeFolder.mkpath(".")) {
        themeWarningLog() << "Couldn't create icon theme folder";
    }
    themeDebugLog() << "Icon Theme Folder Path:" << m_iconThemeFolder.absolutePath();

    for (const auto& entry :
         QDirListing(m_iconThemeFolder.path(), QDirListing::IteratorFlag::DirsOnly | QDirListing::IteratorFlag::ResolveSymlinks)) {
        QDir dir(entry.filePath());
        IconTheme theme(dir.dirName(), dir.path());
        if (!theme.load()) {
            continue;
        }

        addIconTheme(std::move(theme));
        themeDebugLog() << "Loaded Custom Icon Theme from" << dir.path();
    }

    themeDebugLog() << "<> Icon themes initialized.";
}

void ThemeManager::initializeWidgets()
{
    themeDebugLog() << "<> Initializing Widget Themes";
    // AMOLED is the default; the previous palette remains as FreesmTheme.
    addTheme(std::make_unique<LumenTheme>());
    // Keep older QSS/JSON themes based on their original palette, too.
    const auto baseId = addTheme(std::make_unique<LumenTheme>("freesm-theme", LumenThemeData::freesmTheme()));

    // TODO: need some way to differentiate same name themes in different subdirectories
    //  (maybe smaller grey text next to theme name in dropdown?)

    if (!m_applicationThemeFolder.mkpath(".")) {
        themeWarningLog() << "Couldn't create theme folder";
    }
    themeDebugLog() << "Theme Folder Path:" << m_applicationThemeFolder.absolutePath();

    for (const auto& directoryEntry :
         QDirListing(m_applicationThemeFolder.path(), QDirListing::IteratorFlag::DirsOnly | QDirListing::IteratorFlag::ResolveSymlinks)) {
        QDir dir(directoryEntry.filePath());
        QFileInfo themeJson(dir.absoluteFilePath("theme.json"));
        if (themeJson.exists()) {
            // Load "theme.json" based themes
            themeDebugLog() << "Loading JSON Theme from:" << themeJson.absoluteFilePath();
            QFile file(themeJson.absoluteFilePath());
            if (!file.open(QIODevice::ReadOnly))
                continue;
            const auto bytes = file.read(64 * 1024 + 1);
            if (QJsonDocument::fromJson(bytes).object().value("format") == "lumen-theme") {
                const auto definition = LumenThemeData::decode(bytes);
                if (definition)
                    addTheme(std::make_unique<LumenTheme>(dir.dirName(), *definition));
                else
                    themeWarningLog() << "Invalid Lumen theme:" << definition.error();
            } else {
                addTheme(std::make_unique<CustomTheme>(getTheme(baseId), themeJson, true));
            }
        } else {
            // Load pure QSS Themes
            for (const auto& stylesheetEntry :
                 QDirListing(dir.absoluteFilePath(""), { "*.qss", "*.css" },
                             QDirListing::IteratorFlag::FilesOnly | QDirListing::IteratorFlag::ResolveSymlinks)) {
                QFile customThemeFile(stylesheetEntry.absoluteFilePath());
                QFileInfo customThemeFileInfo(customThemeFile);
                themeDebugLog() << "Loading QSS Theme from:" << customThemeFileInfo.absoluteFilePath();
                addTheme(std::make_unique<CustomTheme>(getTheme(baseId), customThemeFileInfo, false));
            }
        }
    }

    themeDebugLog() << "<> Widget themes initialized.";
}

#ifndef Q_OS_MACOS
void ThemeManager::setTitlebarColorOnMac(WId windowId, const QColor& color) {}
void ThemeManager::setTitlebarColorOfAllWindowsOnMac(const QColor& color) {}
void ThemeManager::stopSettingNewWindowColorsOnMac() {}
#endif

QList<IconTheme*> ThemeManager::getValidIconThemes()
{
    QList<IconTheme*> ret;
    ret.reserve(static_cast<qsizetype>(m_icons.size()));
    for (auto&& [id, theme] : m_icons) {
        ret.append(&theme);
    }
    return ret;
}

QList<ITheme*> ThemeManager::getValidApplicationThemes()
{
    QList<ITheme*> ret;
    ret.reserve(static_cast<qsizetype>(m_themes.size()));
    for (const auto* id : { "lumen", "freesm-theme" }) {
        if (auto* theme = getTheme(id))
            ret.append(theme);
    }
    for (auto&& [id, theme] : m_themes) {
        if (!LumenTheme::isBuiltInId(id))
            ret.append(theme.get());
    }
    return ret;
}

QList<CatPack*> ThemeManager::getValidCatPacks()
{
    QList<CatPack*> ret;
    ret.reserve(static_cast<qsizetype>(m_catPacks.size()));
    const auto defaultCat = m_catPacks.find(LumenCatPack::defaultId());
    if (defaultCat != m_catPacks.end())
        ret.append(defaultCat->second.get());
    for (auto&& [id, theme] : m_catPacks) {
        if (id != LumenCatPack::defaultId())
            ret.append(theme.get());
    }
    return ret;
}

bool ThemeManager::isValidIconTheme(const QString& id)
{
    return !id.isEmpty() && m_icons.contains(id);
}

bool ThemeManager::isValidApplicationTheme(const QString& id)
{
    return !id.isEmpty() && m_themes.contains(id);
}

QDir ThemeManager::getIconThemesFolder()
{
    return m_iconThemeFolder;
}

QDir ThemeManager::getApplicationThemesFolder()
{
    return m_applicationThemeFolder;
}

QDir ThemeManager::getCatPacksFolder()
{
    return m_catPacksFolder;
}

void ThemeManager::setIconTheme(const QString& name)
{
    if (!m_icons.contains(name)) {
        themeWarningLog() << "Tried to set invalid icon theme:" << name;
        return;
    }

    m_requestedIconTheme = name;
    QIcon::setThemeName(name);
    syncIconContrast();
}

void ThemeManager::syncIconContrast()
{
    if (m_requestedIconTheme == "flat_white" || m_requestedIconTheme == "flat") {
        const auto ink = AdaptiveTheme::foreground(qApp->palette().button().color(), QColor("#eeeeee"), QColor("#333333"));
        QIcon::setThemeName(ink == QColor("#eeeeee") ? "flat_white" : "flat");
    }
}

void ThemeManager::setApplicationTheme(const QString& name, bool initial)
{
    auto themeIter = m_themes.find(name);
    if (themeIter != m_themes.end()) {
        auto& theme = themeIter->second;
        m_currentApplicationTheme = name;
        themeDebugLog() << "applying theme" << theme->name();
        theme->apply(initial);
        setTitlebarColorOfAllWindowsOnMac(qApp->palette().window().color());
        m_windowTheme->setColors(theme->titlebarColor(), theme->titlebarTextColor(), theme->colorScheme().mid().color());

        m_logColors = theme->logColorScheme();
        syncIconContrast();
        if (m_mediaThemeColor.isValid() && !m_themeEditing)
            applyMediaTheme();
    } else {
        themeWarningLog() << "Tried to set invalid theme:" << name;
    }
}

void ThemeManager::applyCurrentlySelectedTheme(bool initial)
{
    auto* settings = APPLICATION->settings();
    setIconTheme(settings->get("IconTheme").toString());
    themeDebugLog() << "<> Icon theme set.";
    auto applicationTheme = settings->get("ApplicationTheme").toString();
    if (!isValidApplicationTheme(applicationTheme)) {
        applicationTheme = "lumen";
        settings->set("ApplicationTheme", applicationTheme);
    }
    setApplicationTheme(applicationTheme, initial);
    themeDebugLog() << "<> Application theme set.";
}

bool ThemeManager::isEditableTheme(const QString& id)
{
    return !LumenTheme::isBuiltInId(id) && dynamic_cast<LumenTheme*>(getTheme(id)) != nullptr;
}

void ThemeManager::setMediaThemeColor(const QColor& color)
{
    if (color == m_mediaThemeColor)
        return;
    m_mediaThemeColor = color;
    if (!m_themeEditing)
        applyMediaTheme();
}

void ThemeManager::applyMediaTheme()
{
    auto* base = getTheme(m_currentApplicationTheme);
    if (!base)
        return;
    if (!m_mediaThemeColor.isValid()) {
        qApp->setPalette(base->colorScheme());
        qApp->setStyleSheet(base->appStyleSheet());
        m_windowTheme->setColors(base->titlebarColor(), base->titlebarTextColor(), base->colorScheme().mid().color());
        m_logColors = base->logColorScheme();
        syncIconContrast();
        return;
    }
    const auto definition = AdaptiveTheme::fromColor(definitionForTheme(m_currentApplicationTheme), m_mediaThemeColor);
    qApp->setPalette(definition.palette());
    qApp->setStyleSheet(definition.styleSheet());
    previewWindowColors(definition);
    m_logColors = ITheme::defaultLogColors(definition.palette());
    syncIconContrast();
}

LumenThemeData ThemeManager::effectiveDefinition(const QString& id)
{
    auto definition = definitionForTheme(id);
    return m_mediaThemeColor.isValid() ? AdaptiveTheme::fromColor(definition, m_mediaThemeColor) : definition;
}

void ThemeManager::previewWindowColors(const LumenThemeData& definition)
{
    m_windowTheme->setColors(definition.colors.value("titleBar"), definition.colors.value("titleText"), definition.colors.value("border"));
}

LumenThemeData ThemeManager::definitionForTheme(const QString& id)
{
    auto* theme = getTheme(id);
    if (const auto* lumen = dynamic_cast<LumenTheme*>(theme))
        return lumen->definition();
    LumenThemeData result;
    if (theme) {
        const auto palette = theme->colorScheme();
        result.name = theme->name();
        result.colors["window"] = palette.window().color();
        result.colors["panel"] = palette.button().color();
        result.colors["base"] = palette.base().color();
        result.colors["text"] = palette.text().color();
        result.colors["accent"] = palette.highlight().color();
        result.colors["accentText"] = palette.highlightedText().color();
        result.colors["titleBar"] = theme->titlebarColor();
        result.colors["titleText"] = theme->titlebarTextColor();
    }
    return result;
}

QString ThemeManager::getCatPack(const QString& catName)
{
    auto catIter = m_catPacks.find(!catName.isEmpty() ? catName : APPLICATION->settings()->get("BackgroundCat").toString());
    if (catIter != m_catPacks.end()) {
        auto& catPack = catIter->second;
        themeDebugLog() << "applying catpack" << catPack->id();
        return catPack->path();
    }
    themeWarningLog() << "Tried to get invalid catPack:" << catName;

    // Retired or missing packs fall back to the new mascot, not a custom pack
    // that just happens to sort first.
    return LumenCatPack().path();
}

QString ThemeManager::addCatPack(std::unique_ptr<CatPack> catPack)
{
    QString id = catPack->id();
    if (!m_catPacks.contains(id)) {
        m_catPacks.emplace(id, std::move(catPack));
    } else {
        themeWarningLog() << "CatPack(" << id << ") not added to prevent id duplication";
    }
    return id;
}

void ThemeManager::initializeCatPacks()
{
    addCatPack(std::make_unique<LumenCatPack>());

    if (!m_catPacksFolder.mkpath(".")) {
        themeWarningLog() << "Couldn't create catpacks folder";
    }
    themeDebugLog() << "CatPacks Folder Path:" << m_catPacksFolder.absolutePath();

    QStringList supportedImageFormats;
    for (const auto& format : QImageReader::supportedImageFormats()) {
        supportedImageFormats.append("*." + format);
    }
    auto loadFiles = [this, supportedImageFormats](const QDir& dir) {
        // Load image files directly
        for (const auto& entry : QDirListing(dir.absoluteFilePath(""), supportedImageFormats,
                                             QDirListing::IteratorFlag::FilesOnly | QDirListing::IteratorFlag::ResolveSymlinks)) {
            QFile customCatFile(entry.absoluteFilePath());
            QFileInfo customCatFileInfo(customCatFile);
            themeDebugLog() << "Loading CatPack from:" << customCatFileInfo.absoluteFilePath();
            addCatPack(std::unique_ptr<CatPack>(new FileCatPack(customCatFileInfo)));
        }
    };

    loadFiles(m_catPacksFolder);

    for (const auto& dirEntry :
         QDirListing(m_catPacksFolder.path(), QDirListing::IteratorFlag::DirsOnly | QDirListing::IteratorFlag::ResolveSymlinks)) {
        QDir dir(dirEntry.filePath());
        QFileInfo manifest(dir.absoluteFilePath("catpack.json"));
        if (manifest.isFile()) {
            // Load background manifest
            themeDebugLog() << "Loading background manifest from:" << manifest.absoluteFilePath();
            auto catPack = JsonCatPack::create(manifest);
            if (!catPack) {
                themeWarningLog() << "Couldn't load catpack json:" << catPack.error();
            } else {
                addCatPack(std::move(*catPack));
            }
        } else {
            loadFiles(dir);
        }
    }
}

void ThemeManager::refresh()
{
    m_themes.clear();
    m_icons.clear();
    m_catPacks.clear();

    initializeThemes();
    initializeCatPacks();
}
