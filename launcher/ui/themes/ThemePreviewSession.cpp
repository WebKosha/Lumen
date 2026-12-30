// SPDX-License-Identifier: GPL-3.0-only
#include "ThemePreviewSession.h"

#include <QApplication>
#include "ThemeManager.h"

ThemePreviewSession::ThemePreviewSession(ThemeManager* manager)
    : m_manager(manager), m_palette(qApp->palette()), m_styleSheet(qApp->styleSheet())
{
    if (m_manager)
        m_manager->setThemeEditing(true);
}

ThemePreviewSession::~ThemePreviewSession()
{
    restore();
    if (m_manager)
        m_manager->setThemeEditing(false);
}

void ThemePreviewSession::apply(const LumenThemeData& definition)
{
    if (m_manager)
        m_manager->setThemeEditing(true);
    m_active = true;
    qApp->setPalette(definition.palette());
    qApp->setStyleSheet(definition.styleSheet());
    if (m_manager)
        m_manager->previewWindowColors(definition);
    if (m_manager)
        m_manager->syncIconContrast();
}

void ThemePreviewSession::restore()
{
    if (!m_active)
        return;
    m_active = false;
    qApp->setStyleSheet(m_styleSheet);
    qApp->setPalette(m_palette);
    if (m_manager) {
        m_manager->setThemeEditing(false);
        m_manager->applyCurrentlySelectedTheme();
    }
}
