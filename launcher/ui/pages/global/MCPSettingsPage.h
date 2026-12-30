// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QWidget>
#include "mcp/AccessPolicy.h"
#include "ui/pages/BasePage.h"

class QLabel;
class QPushButton;
class QComboBox;
class QFormLayout;
class QGroupBox;
class QSpinBox;
class SettingsObject;

class MCPSettingsPage final : public QWidget, public BasePage {
    Q_OBJECT
   public:
    explicit MCPSettingsPage(SettingsObject* settings = nullptr, QWidget* parent = nullptr);
    QString displayName() const override { return tr("MCP settings"); }
    QIcon icon() const override { return QIcon::fromTheme("externaltools"); }
    QString id() const override { return "mcp-settings"; }
    QString helpPage() const override { return {}; }
    bool apply() override;
    void retranslate() override;

   private:
    SettingsObject* m_settings;
    void updateServerToggle();
    QPushButton* m_enabled;
    QGroupBox* m_permissions;
    QFormLayout* m_form;
    QMap<MCP::Capability, QComboBox*> m_modes;
    QLabel* m_hint;
    QLabel* m_status;
    QSpinBox* m_port;
};
