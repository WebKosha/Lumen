// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2025 TheKodeToad <TheKodeToad@proton.me>
 *  Copyright (C) 2022 Tayou <git@tayou.org>
 *  Copyright (C) 2025 Kaeeraa <ilhainshakov@yandex.ru>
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

#pragma once

#include <QDialog>
#include "ui/themes/CatPainter.h"


class SettingsObject;
class BackgroundSettingsWidget;

namespace Ui {
class AppearanceWidget;
}

class AppearanceWidget : public QWidget {
    Q_OBJECT

   public:
    explicit AppearanceWidget(bool simple, QWidget* parent = nullptr);
    virtual ~AppearanceWidget();

   public:
    bool applySettings();
    void loadSettings();
    void retranslateUi();

   private:
    void applyIconTheme(int index);
    void applyWidgetTheme(int index);
    void previewCat();
    void openCatEditor();
    void applySnow(bool visible);
    void loadThemeSettings();
    void openThemeEditor(bool copy);
    void openBackgroundEditor();

    Ui::AppearanceWidget* m_ui;
    bool m_themesOnly;
    BackgroundSettingsWidget* m_background = nullptr;
    CatPlacement m_catPlacement;
};
