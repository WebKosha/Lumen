// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2025 TheKodeToad <TheKodeToad@proton.me>
 *  Copyright (C) 2022 Tayou <git@tayou.org>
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
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#include "AppearanceWidget.h"
#include "ui_AppearanceWidget.h"

#include <DesktopServices.h>
#include <QMessageBox>
#include <QSignalBlocker>
#include "BackgroundSettingsWidget.h"
#include "FontSelection.h"
#include "ui/dialogs/ThemeEditorDialog.h"
#include "ui/dialogs/BackgroundEditorDialog.h"
#include "ui/dialogs/CatEditorDialog.h"
#include "ui/instanceview/InstanceView.h"
#include "ui/MainWindow.h"
#include "BuildConfig.h"
#include "ui/themes/ITheme.h"
#include "ui/themes/ThemeManager.h"

#include <Application.h>
#include "settings/SettingsObject.h"

AppearanceWidget::AppearanceWidget(bool themesOnly, QWidget* parent)
    : QWidget(parent), m_ui(new Ui::AppearanceWidget), m_themesOnly(themesOnly)
{
    m_ui->setupUi(this);
    // Use the same visible dropdown/import controls for console fonts, too.
    const auto fontIndex = m_ui->fontLayout->indexOf(m_ui->consoleFont);
    m_ui->fontLayout->removeWidget(m_ui->consoleFont);
    m_ui->fontLayout->insertWidget(fontIndex, FontSelection::wrap(m_ui->consoleFont,
        APPLICATION->themeManager()->getApplicationThemesFolder().filePath("_fonts"),
        [this](const QString& error) { QMessageBox::warning(this, tr("Import a font"), error); }, m_ui->settingsBox), 1);
    auto* editorRow = new QHBoxLayout;
    auto* edit = new QPushButton(tr("Редактор темы…"), this);
    edit->setObjectName("openThemeEditor");
    auto* create = new QPushButton(tr("Создать тему…"), this);
    create->setObjectName("createTheme");
    // The first-run wizard has no main window yet. Never substitute a sample
    // layout or close that wizard to pretend that live editing is available.
    for (auto* button : { edit, create }) {
        button->setEnabled(APPLICATION->mainWindow() != nullptr);
        if (!button->isEnabled())
            button->setToolTip(tr("Open the main Lumen window before editing themes."));
    }
    editorRow->addWidget(edit);
    editorRow->addWidget(create);
    if (!themesOnly) {
        auto* background = new QPushButton(tr("Background editor…"), this);
        background->setObjectName("openBackgroundEditor");
        background->setEnabled(APPLICATION->mainWindow() != nullptr);
        editorRow->addWidget(background);
        connect(background, &QPushButton::clicked, this, &AppearanceWidget::openBackgroundEditor);
    }
    editorRow->addStretch();
    m_ui->verticalLayout_2->addLayout(editorRow);
    connect(edit, &QPushButton::clicked, this, [this] { openThemeEditor(false); });
    connect(create, &QPushButton::clicked, this, [this] { openThemeEditor(true); });
    const QStringList catFits{ "fit", "cover", "fill", "stretch" };
    for (int i = 0; i < catFits.size(); ++i)
        m_ui->catFitComboBox->setItemData(i, catFits[i]);
    if (!themesOnly) {
        m_background = new BackgroundSettingsWidget(APPLICATION->settings(), this);
        m_ui->verticalLayout->insertWidget(1, m_background);
        if (auto* main = APPLICATION->mainWindow()) {
            if (auto* view = main->findChild<InstanceView*>()) {
                connect(m_background, &BackgroundSettingsWidget::configurationChanged, view,
                        [view](const WallpaperConfig& config) { (void)view->previewWallpaper(config); });
                connect(m_background, &QObject::destroyed, view, &InstanceView::endWallpaperPreview);
                // Cancel restores the committed cat. After OK the same settings
                // already contain the newly accepted placement.
                connect(this, &QObject::destroyed, view, [view] {
                    view->setPaintCat(APPLICATION->settings()->get("TheCat").toBool());
                });
            }
        }
    }

    connect(m_ui->enableCatCheckBox, &QCheckBox::toggled, m_ui->showCatCheckBox, &QWidget::setEnabled);

    if (themesOnly) {
        m_ui->catBox->hide();
        m_ui->settingsBox->hide();
        loadThemeSettings();
    } else {
        loadSettings();
        loadThemeSettings();
        m_ui->editCatPlacement->setEnabled(APPLICATION->mainWindow() != nullptr);
        connect(m_ui->editCatPlacement, &QPushButton::clicked, this, &AppearanceWidget::openCatEditor);
        connect(m_ui->enableCatCheckBox, &QCheckBox::toggled, this, &AppearanceWidget::previewCat);
        connect(m_ui->showCatCheckBox, &QCheckBox::toggled, this, &AppearanceWidget::previewCat);
        connect(m_ui->catPackComboBox, &QComboBox::currentIndexChanged, this, &AppearanceWidget::previewCat);
        connect(m_ui->catOpacitySlider, &QSlider::valueChanged, this, [this](int value) {
            m_catPlacement.opacity = value;
            previewCat();
        });
        connect(m_ui->catFitComboBox, &QComboBox::currentIndexChanged, this, [this] {
            const bool wasDefault = m_catPlacement.position == m_catPlacement.defaultPosition();
            m_catPlacement.fit = m_ui->catFitComboBox->currentData().toString();
            if (wasDefault) m_catPlacement.position = m_catPlacement.defaultPosition();
            previewCat();
        });
    }

    connect(m_ui->iconsComboBox, &QComboBox::currentIndexChanged, this, &AppearanceWidget::applyIconTheme);
    connect(m_ui->widgetStyleComboBox, &QComboBox::currentIndexChanged, this, &AppearanceWidget::applyWidgetTheme);

    connect(m_ui->iconsFolder, &QPushButton::clicked, this,
            [] { DesktopServices::openPath(APPLICATION->themeManager()->getIconThemesFolder().path()); });
    connect(m_ui->widgetStyleFolder, &QPushButton::clicked, this,
            [] { DesktopServices::openPath(APPLICATION->themeManager()->getApplicationThemesFolder().path()); });
    connect(m_ui->catPackFolder, &QPushButton::clicked, this,
            [] { DesktopServices::openPath(APPLICATION->themeManager()->getCatPacksFolder().path()); });
    connect(m_ui->reloadThemesButton, &QPushButton::pressed, this, &AppearanceWidget::loadThemeSettings);
}

AppearanceWidget::~AppearanceWidget()
{
    delete m_ui;
}

bool AppearanceWidget::applySettings()
{
    if (m_themesOnly)
        return true;
    const auto background = m_background->applySettings();
    if (!background) {
        QMessageBox::warning(this, tr("Фон Lumen"), background.error());
        return false;
    }
    SettingsObject* settings = APPLICATION->settings();
    QString consoleFontFamily = m_ui->consoleFont->currentFont().family();
    settings->set("ConsoleFont", consoleFontFamily);
    settings->set("ConsoleFontSize", m_ui->fontSizeBox->value());
    const bool catEnabled = m_ui->enableCatCheckBox->isChecked();
    settings->set("EnableCat", catEnabled);
    settings->set("TheCat", catEnabled && m_ui->showCatCheckBox->isChecked());
    settings->set("BackgroundAnimations", m_ui->animationsCheckBox->isChecked());
    m_catPlacement.write(settings);
    const auto pack = m_ui->catPackComboBox->currentData().toString();
    if (!pack.isEmpty() && pack != settings->get("BackgroundCat").toString()) {
        settings->set("BackgroundCat", pack);
        emit APPLICATION->currentCatChanged(m_ui->catPackComboBox->currentIndex());
    }
    applySnow(m_ui->snowCheckBox->isChecked());
    return true;
}

void AppearanceWidget::loadSettings()
{
    SettingsObject* settings = APPLICATION->settings();
    QString fontFamily = settings->get("ConsoleFont").toString();
    QFont consoleFont(fontFamily);
    m_ui->consoleFont->setCurrentFont(consoleFont);

    bool conversionOk = true;
    int fontSize = settings->get("ConsoleFontSize").toInt(&conversionOk);
    if (!conversionOk) {
        fontSize = 11;
    }
    m_ui->fontSizeBox->setValue(fontSize);

    m_ui->snowCheckBox->setChecked(settings->get("Snow").toBool());

    m_ui->enableCatCheckBox->setChecked(settings->get("EnableCat").toBool());
    m_ui->showCatCheckBox->setChecked(settings->get("TheCat").toBool());
    m_ui->showCatCheckBox->setEnabled(m_ui->enableCatCheckBox->isChecked());
    m_ui->animationsCheckBox->setChecked(settings->get("BackgroundAnimations").toBool());
    m_catPlacement = CatPlacement::read(settings);
    m_ui->catOpacitySlider->setValue(m_catPlacement.opacity);
    m_ui->catFitComboBox->setCurrentIndex(m_ui->catFitComboBox->findData(m_catPlacement.fit));
}

void AppearanceWidget::retranslateUi()
{
    m_ui->retranslateUi(this);
    findChild<QPushButton*>("openThemeEditor")->setText(tr("Редактор темы…"));
    findChild<QPushButton*>("createTheme")->setText(tr("Создать тему…"));
    if (auto* button = findChild<QPushButton*>("openBackgroundEditor")) button->setText(tr("Background editor…"));
    if (m_background)
        m_background->retranslateUi();
}

void AppearanceWidget::applyIconTheme(int index)
{
    auto settings = APPLICATION->settings();
    auto originalIconTheme = settings->get("IconTheme").toString();
    auto newIconTheme = m_ui->iconsComboBox->itemData(index).toString();
    if (originalIconTheme != newIconTheme) {
        settings->set("IconTheme", newIconTheme);
        APPLICATION->themeManager()->applyCurrentlySelectedTheme();
    }
}

void AppearanceWidget::applyWidgetTheme(int index)
{
    auto settings = APPLICATION->settings();
    auto originalAppTheme = settings->get("ApplicationTheme").toString();
    auto newAppTheme = m_ui->widgetStyleComboBox->itemData(index).toString();
    if (originalAppTheme != newAppTheme) {
        settings->set("ApplicationTheme", newAppTheme);
        APPLICATION->themeManager()->applyCurrentlySelectedTheme();
    }

}

void AppearanceWidget::openThemeEditor(bool copy)
{
    auto* main = APPLICATION->mainWindow();
    if (!main)
        return;
    auto* manager = APPLICATION->themeManager();
    const auto id = m_ui->widgetStyleComboBox->currentData().toString();
    const bool adaptive = m_background && m_background->config().autoTheme && m_background->config().isAnimated();
    auto definition = adaptive ? manager->effectiveDefinition(id) : manager->definitionForTheme(id);
    // An auto-generated palette starts as a copy, never overwrites its base.
    const auto editId = !copy && !adaptive && manager->isEditableTheme(id) ? id : QString();
    if (editId.isEmpty())
        definition.name = tr("Моя тема");
    auto* editor = new ThemeEditorDialog(definition, manager->getApplicationThemesFolder().absolutePath(), editId, main, manager);
    editor->setAttribute(Qt::WA_DeleteOnClose);
    connect(editor, &QDialog::finished, this, [this, manager, editor, adaptive](int result) {
        if (result == QDialog::Accepted) {
            if (adaptive && m_background) {
                m_background->setAutoTheme(false);
                APPLICATION->settings()->set("LauncherBackgroundAutoTheme", false);
                manager->setMediaThemeColor({});
            }
            APPLICATION->settings()->set("ApplicationTheme", editor->savedThemeId());
            loadThemeSettings();
            manager->applyCurrentlySelectedTheme();
        }
    });
    editor->showAlongside(main, qobject_cast<QDialog*>(window()));
}

void AppearanceWidget::openBackgroundEditor()
{
    auto* main = APPLICATION->mainWindow();
    auto* view = main ? main->findChild<InstanceView*>() : nullptr;
    if (!view || !m_background) return;
    auto* editor = new BackgroundEditorDialog(APPLICATION->settings(), m_background->config(), main);
    editor->setAttribute(Qt::WA_DeleteOnClose);
    connect(editor, &BackgroundEditorDialog::previewRequested, view,
            [view](const WallpaperConfig& config) { (void)view->previewWallpaper(config); });
    connect(editor, &QDialog::finished, this, [this, editor, view](int result) {
        if (result == QDialog::Accepted) {
            m_background->setConfig(editor->config());
            emit APPLICATION->globalSettingsApplied();
        } else if (!view->previewWallpaper(m_background->config())) {
            view->endWallpaperPreview();
        }
    });
    editor->requestPreview();
    editor->showAlongside(main, qobject_cast<QDialog*>(window()));
}

void AppearanceWidget::previewCat()
{
    auto* main = APPLICATION->mainWindow();
    auto* view = main ? main->findChild<InstanceView*>() : nullptr;
    if (!view) return;
    const bool visible = m_ui->enableCatCheckBox->isChecked() && m_ui->showCatCheckBox->isChecked();
    const auto path = m_ui->catPackComboBox->currentData(Qt::UserRole + 1).toString();
    view->displayCat(visible ? path : QString(), m_catPlacement);
}

void AppearanceWidget::openCatEditor()
{
    auto* main = APPLICATION->mainWindow();
    auto* view = main ? main->findChild<InstanceView*>() : nullptr;
    if (!view) return;
    const auto path = m_ui->catPackComboBox->currentData(Qt::UserRole + 1).toString();
    auto initial = m_catPlacement;
    const bool visible = m_ui->enableCatCheckBox->isChecked() && m_ui->showCatCheckBox->isChecked() && initial.opacity > 0;
    if (initial.opacity == 0) initial.opacity = 100;
    const auto frame = view->displayCat(path, initial);
    if (frame.isEmpty()) {
        previewCat();
        QMessageBox::warning(this, tr("Cat"), tr("Cannot open this cat image. Choose a different cat pack."));
        return;
    }
    auto* editor = new CatEditorDialog(initial, frame, view->viewport(), visible, main);
    editor->setAttribute(Qt::WA_DeleteOnClose);
    connect(editor, &CatEditorDialog::placementChanged, view, [view, path](const CatPlacement& placement) {
        view->displayCat(path, placement);
    });
    connect(editor, &QDialog::finished, this, [this, editor](int result) {
        if (result == QDialog::Accepted) {
            m_catPlacement = editor->placement();
            const QSignalBlocker enabled(m_ui->enableCatCheckBox), shown(m_ui->showCatCheckBox), opacity(m_ui->catOpacitySlider);
            m_ui->enableCatCheckBox->setChecked(true);
            m_ui->showCatCheckBox->setEnabled(true);
            m_ui->showCatCheckBox->setChecked(true);
            m_ui->catOpacitySlider->setValue(m_catPlacement.opacity);
        }
        previewCat();
    });
    editor->showAlongside(main, qobject_cast<QDialog*>(window()));
}

void AppearanceWidget::applySnow(bool visible)
{
    auto settings = APPLICATION->settings();
    auto originalSnow = settings->get("Snow").toBool();
    if (originalSnow != visible) {
        settings->set("Snow", visible);
    }

    APPLICATION->currentSnowChanged(visible);
}

void AppearanceWidget::loadThemeSettings()
{
    const auto currentCat = m_ui->catPackComboBox->currentData().toString();
    APPLICATION->themeManager()->refresh();

    m_ui->iconsComboBox->blockSignals(true);
    m_ui->widgetStyleComboBox->blockSignals(true);
    m_ui->catPackComboBox->blockSignals(true);

    m_ui->iconsComboBox->clear();
    m_ui->widgetStyleComboBox->clear();
    m_ui->catPackComboBox->clear();

    SettingsObject* settings = APPLICATION->settings();

    const QString currentIconTheme = settings->get("IconTheme").toString();
    const auto iconThemes = APPLICATION->themeManager()->getValidIconThemes();

    for (int i = 0; i < iconThemes.count(); ++i) {
        const IconTheme* theme = iconThemes[i];

        QIcon iconForComboBox = QIcon(theme->path() + "/scalable/settings");
        m_ui->iconsComboBox->addItem(iconForComboBox, theme->name(), theme->id());

        if (currentIconTheme == theme->id())
            m_ui->iconsComboBox->setCurrentIndex(i);
    }

    const QString currentTheme = settings->get("ApplicationTheme").toString();
    auto themes = APPLICATION->themeManager()->getValidApplicationThemes();
    for (int i = 0; i < themes.count(); ++i) {
        ITheme* theme = themes[i];

        m_ui->widgetStyleComboBox->addItem(theme->name(), theme->id());

        if (!theme->tooltip().isEmpty())
            m_ui->widgetStyleComboBox->setItemData(i, theme->tooltip(), Qt::ToolTipRole);

        if (currentTheme == theme->id())
            m_ui->widgetStyleComboBox->setCurrentIndex(i);
    }

    if (!m_themesOnly) {
        const QString selectedCat = currentCat.isEmpty() ? settings->get("BackgroundCat").toString() : currentCat;
        const auto cats = APPLICATION->themeManager()->getValidCatPacks();
        for (int i = 0; i < cats.count(); ++i) {
            const CatPack* cat = cats[i];

            const auto path = cat->path();
            m_ui->catPackComboBox->addItem(QIcon(path), cat->name(), cat->id());
            m_ui->catPackComboBox->setItemData(i, path, Qt::UserRole + 1);

            if (selectedCat == cat->id())
                m_ui->catPackComboBox->setCurrentIndex(i);
        }
    }

    m_ui->iconsComboBox->blockSignals(false);
    m_ui->widgetStyleComboBox->blockSignals(false);
    m_ui->catPackComboBox->blockSignals(false);
}

