// SPDX-License-Identifier: GPL-3.0-only
#include "LumenSettingsPage.h"

#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>
#include "Application.h"
#include "JavaPage.h"
#include "LanguagePage.h"
#include "LauncherPage.h"
#include "MinecraftPage.h"
#include "UpdatesPage.h"

LumenSettingsPage::LumenSettingsPage(QWidget* parent) : QWidget(parent)
{
    setObjectName("lumenSettingsPage");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName("lumenSettingsSections");
    m_tabs->setUsesScrollButtons(true);
    layout->addWidget(m_tabs);
    m_general = new LauncherPage(this);
    m_language = new LanguagePage(this);
    m_java = new JavaPage(this);
    m_minecraft = new MinecraftPage(this);
    m_updates = new UpdatesPage(APPLICATION->settings(), APPLICATION->updates(), APPLICATION->supportsInstalledUpdates(), this);
    connect(m_updates, &UpdatesPage::installRequested, this, [this] { APPLICATION->installLauncherUpdate(this); });
    const QList<QWidget*> sections{ m_general, m_language, m_java, m_minecraft, m_updates };
    const QStringList ids{ "launcher-settings", "language-settings", "java-settings", "minecraft-settings", "updates-settings" };
    for (int i = 0; i < sections.size(); ++i) {
        auto* scroll = new QScrollArea(this);
        scroll->setObjectName(ids[i]);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        scroll->setWidget(sections[i]);
        m_tabs->addTab(scroll, {});
    }
    retranslate();
}

bool LumenSettingsPage::containsSection(const QString& id)
{
    return QStringList{ "launcher-settings", "language-settings", "java-settings", "minecraft-settings", "updates-settings" }.contains(id);
}

void LumenSettingsPage::selectSection(const QString& id)
{
    for (int i = 0; i < m_tabs->count(); ++i)
        if (m_tabs->widget(i)->objectName() == id)
            m_tabs->setCurrentIndex(i);
}

bool LumenSettingsPage::apply()
{
    return m_general->apply() && m_language->apply() && m_java->apply() && m_minecraft->apply() && m_updates->apply();
}

void LumenSettingsPage::retranslate()
{
    const QStringList titles{ tr("General"), tr("Language"), tr("Java and auto flags"), tr("Minecraft"), tr("Updates") };
    for (int i = 0; i < titles.size(); ++i)
        m_tabs->setTabText(i, titles[i]);
    m_general->retranslate();
    m_language->retranslate();
    m_java->retranslate();
    m_minecraft->retranslate();
    m_updates->retranslate();
}
