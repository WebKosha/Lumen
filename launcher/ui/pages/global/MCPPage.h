// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QScrollArea>
#include "ui/pages/BasePage.h"

class MCPSettingsPage;
class SettingsObject;

// A first-class sidebar entry. Reuse the existing permission form unchanged.
class MCPPage final : public QScrollArea, public BasePage {
    Q_OBJECT
public:
    explicit MCPPage(SettingsObject* settings = nullptr, QWidget* parent = nullptr);
    QString displayName() const override { return QStringLiteral("MCP"); }
    QIcon icon() const override { return QIcon::fromTheme("status-linked", QIcon::fromTheme("externaltools")); }
    QString id() const override { return QStringLiteral("mcp-settings"); }
    QString helpPage() const override { return {}; }
    bool apply() override;
    void retranslate() override;
private:
    MCPSettingsPage* m_form;
};
