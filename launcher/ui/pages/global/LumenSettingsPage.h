// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QWidget>
#include "ui/pages/BasePage.h"

class QTabWidget;
class LauncherPage;
class JavaPage;
class MinecraftPage;
class LanguagePage;
class UpdatesPage;

class LumenSettingsPage final : public QWidget, public BasePage {
    Q_OBJECT
   public:
    explicit LumenSettingsPage(QWidget* parent = nullptr);
    QString displayName() const override { return tr("Lumen settings"); }
    QIcon icon() const override { return QIcon::fromTheme("settings"); }
    QString id() const override { return "lumen-settings"; }
    QString helpPage() const override { return {}; }
    bool apply() override;
    void retranslate() override;
    void selectSection(const QString& id);
    static bool containsSection(const QString& id);

   private:
    QTabWidget* m_tabs;
    LauncherPage* m_general;
    JavaPage* m_java;
    MinecraftPage* m_minecraft;
    LanguagePage* m_language;
    UpdatesPage* m_updates;
};
