// SPDX-License-Identifier: GPL-3.0-only
#include "MCPPage.h"

#include "Application.h"
#include "MCPSettingsPage.h"

MCPPage::MCPPage(SettingsObject* settings, QWidget* parent) : QScrollArea(parent)
{
    setObjectName("mcpSidebarPage");
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    if (!settings && APPLICATION_DYN) settings = APPLICATION_DYN->settings();
    m_form = new MCPSettingsPage(settings, this);
    setWidget(m_form);
}

bool MCPPage::apply() { return m_form->apply(); }
void MCPPage::retranslate() { m_form->retranslate(); }
