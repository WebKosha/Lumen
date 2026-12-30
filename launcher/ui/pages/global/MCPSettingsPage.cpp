// SPDX-License-Identifier: GPL-3.0-only
#include "MCPSettingsPage.h"

#include <QComboBox>
#include <QDir>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QVBoxLayout>
#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include "Application.h"
#include "mcp/Controller.h"
#include "mcp/OpenCodeIntegration.h"
#include "settings/SettingsObject.h"

MCPSettingsPage::MCPSettingsPage(SettingsObject* settings, QWidget* parent) : QWidget(parent), m_settings(settings)
{
    setObjectName("mcpSettingsPage");
    MCP::registerSettings(settings);
    const auto policy = MCP::AccessPolicy::read(settings);
    auto* layout = new QVBoxLayout(this);
    // Let the settings scroll area grow the page instead of compressing its
    // groups or wrapped explanatory text when the theme changes control sizes.
    layout->setSizeConstraint(QLayout::SetMinimumSize);
    m_enabled = new QPushButton(this);
    m_enabled->setObjectName("mcpServerEnabled");
    m_enabled->setProperty("lumenToggle", true);
    m_enabled->setCheckable(true);
    m_enabled->setAutoDefault(false);
    m_enabled->setMinimumWidth(180);
    m_enabled->setChecked(policy.serverEnabled);
    connect(m_enabled, &QPushButton::toggled, this, &MCPSettingsPage::updateServerToggle);
    layout->addWidget(m_enabled, 0, Qt::AlignLeft);
    auto* connection=new QGroupBox(this);
    connection->setObjectName("mcpConnectionGroup");
    auto* connectionLayout=new QFormLayout(connection);
    m_port=new QSpinBox(connection);
    m_port->setObjectName("mcpServerPort");
    m_port->setRange(1024,65535);
    m_port->setValue(settings ? settings->get("McpServerPort").toInt() : 39570);
    auto* portLabel=new QLabel(connection);
    portLabel->setObjectName("mcpPortLabel");
    connectionLayout->addRow(portLabel,m_port);
    auto* endpoint=new QLineEdit(connection);
    endpoint->setObjectName("mcpEndpoint");
    endpoint->setReadOnly(true);
    auto updateEndpoint=[this,endpoint]{ endpoint->setText(QString("http://127.0.0.1:%1/mcp").arg(m_port->value())); };
    connect(m_port,&QSpinBox::valueChanged,this,[updateEndpoint](int){ updateEndpoint(); });
    updateEndpoint();
    auto* endpointLabel=new QLabel(connection);
    endpointLabel->setObjectName("mcpEndpointLabel");
    connectionLayout->addRow(endpointLabel,endpoint);
    auto* buttons=new QWidget(connection);
    auto* row=new QHBoxLayout(buttons);
    row->setContentsMargins(0,0,0,0);
    auto* copy=new QPushButton(buttons);
    copy->setObjectName("mcpCopyToken");
    auto* rotate=new QPushButton(buttons);
    rotate->setObjectName("mcpRotateToken");
    row->addWidget(copy); row->addWidget(rotate); row->addStretch();
    connectionLayout->addRow(buttons);
    auto* opencode = new QPushButton(connection);
    opencode->setObjectName("mcpConfigureOpenCode");
    opencode->setIcon(QIcon(":/branding/opencode.svg"));
    opencode->setIconSize(QSize(18, 22));
    opencode->setAutoDefault(false);
    opencode->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    connectionLayout->addRow(opencode);
    auto controller=[]()->MCP::Controller* { auto* app=APPLICATION_DYN; return app ? app->mcp() : nullptr; };
    copy->setEnabled(controller()!=nullptr);
    rotate->setEnabled(controller()!=nullptr);
    opencode->setEnabled(controller()!=nullptr);
    connect(opencode, &QPushButton::clicked, this, [this, controller] {
        auto* service = controller();
        if (!service) return;
        if (m_port->value() != m_settings->get("McpServerPort").toInt()) {
            m_status->setText(tr("Apply the MCP port changes first."));
            return;
        }
        if (!service->isListening()) {
            m_status->setText(tr("Enable MCP and apply settings first. Check the server status if the port is already in use."));
            return;
        }
        auto value = service->token();
        if (!value) { QMessageBox::warning(this, tr("MCP server"), value.error()); return; }
        const auto result = MCP::installOpenCodeConnection(MCP::openCodeConfigDirectory(), QUrl(service->endpoint()), value->toLatin1());
        if (!result) { QMessageBox::warning(this, tr("Configure OpenCode"), result.error()); return; }
        m_status->setText(tr("OpenCode connection saved to %1. Other settings were kept. OpenCode reloads this file automatically.")
                              .arg(QDir::toNativeSeparators(result->configPath)));
    });
    connect(copy,&QPushButton::clicked,this,[this,controller] {
        auto* service=controller();
        if (!service) return;
        auto value=service->token();
        if (!value) { QMessageBox::warning(this,tr("MCP server"),value.error()); return; }
        QApplication::clipboard()->setText(*value);
        QTimer::singleShot(45000,qApp,[copied=*value] {
            if (QApplication::clipboard()->text()==copied) QApplication::clipboard()->clear();
        });
        m_status->setText(tr("Token copied. Set LUMEN_MCP_TOKEN in your client's environment; never share it or put it in project files."));
    });
    connect(rotate,&QPushButton::clicked,this,[this,controller] {
        auto* service=controller();
        if (!service) return;
        if (QMessageBox::question(this,tr("MCP server"),tr("Regenerate the access token? Existing client connections will be revoked."),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        auto value=service->token(true);
        if (!value) QMessageBox::warning(this,tr("MCP server"),value.error());
    });
    layout->addWidget(connection);
    m_permissions = new QGroupBox(this);
    m_permissions->setObjectName("mcpPermissions");
    m_form = new QFormLayout(m_permissions);
    m_form->setSizeConstraint(QLayout::SetMinimumSize);
    m_form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    m_form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    for (const auto capability : MCP::capabilities) {
        auto* mode = new QComboBox(m_permissions);
        mode->setObjectName(MCP::settingKey(capability));
        mode->setMinimumContentsLength(14);
        mode->setSizeAdjustPolicy(QComboBox::AdjustToContents);
        for (const auto permission : { MCP::Permission::Deny, MCP::Permission::Confirm, MCP::Permission::Allow })
            mode->addItem(QString(), MCP::permissionId(permission));
        mode->setCurrentIndex(qMax(0, mode->findData(MCP::permissionId(policy.permission(capability)))));
        auto* label = new QLabel(m_permissions);
        // Let QFormLayout move a long row above its field instead of shrinking
        // a wrapped label into a single line of height and clipping its text.
        label->setTextFormat(Qt::PlainText);
        label->setBuddy(mode);
        m_form->addRow(label, mode);
        m_modes.insert(capability, mode);
    }
    // Permissions can be prepared while the listener is off. The master
    // switch still blocks every operation in AccessPolicy until enabled/applied.
    layout->addWidget(m_permissions);
    m_hint = new QLabel(this);
    m_hint->setWordWrap(true);
    m_hint->setTextFormat(Qt::PlainText);
    layout->addWidget(m_hint);
    m_status = new QLabel(this);
    m_status->setObjectName("mcpImplementationStatus");
    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::PlainText);
    layout->addWidget(m_status);
    if (auto* service=controller()) connect(service,&MCP::Controller::statusChanged,this,[this,service]{ m_status->setText(service->status()); });
    layout->addStretch();
    retranslate();
}

bool MCPSettingsPage::apply()
{
    if (!m_settings)
        return true;
    MCP::AccessPolicy policy;
    policy.serverEnabled = m_enabled->isChecked();
    for (auto it = m_modes.cbegin(); it != m_modes.cend(); ++it)
        policy.permissions.insert(it.key(), MCP::parsePermission(it.value()->currentData().toString()));
    policy.write(m_settings);
    m_settings->set("McpServerPort",m_port->value());
    return true;
}

void MCPSettingsPage::retranslate()
{
    updateServerToggle();
    m_permissions->setTitle(tr("Agent permissions"));
    for (auto it = m_modes.cbegin(); it != m_modes.cend(); ++it) {
        auto* mode = it.value();
        mode->setItemText(0, tr("No"));
        mode->setItemText(1, tr("Confirm"));
        mode->setItemText(2, tr("Yes"));
        const auto label = MCP::capabilityName(it.key());
        qobject_cast<QLabel*>(m_form->labelForField(mode))->setText(label);
        mode->setAccessibleName(label);
        if (it.key()==MCP::Capability::ManageMods)
            mode->setToolTip(tr("Also covers resource packs and shaders. A complete modpack import requires both version creation and content-management permission."));
    }
    m_hint->setText(tr("Confirm asks before each operation: changes show old and new values, and log access shows the files to be read. "
        "Rejecting leaves everything unchanged. Turning the server off blocks all operations without resetting your choices.")+"\n"+
        tr("A connected AI client may send the data it reads to its model provider. Log redaction is best-effort; grant access only to clients you trust."));
    findChild<QGroupBox*>("mcpConnectionGroup")->setTitle(tr("Local connection"));
    findChild<QLabel*>("mcpPortLabel")->setText(tr("Port"));
    findChild<QLabel*>("mcpEndpointLabel")->setText(tr("Endpoint"));
    findChild<QPushButton*>("mcpCopyToken")->setText(tr("Copy access token"));
    findChild<QPushButton*>("mcpRotateToken")->setText(tr("Regenerate token"));
    findChild<QPushButton*>("mcpConfigureOpenCode")->setText(tr("Configure OpenCode"));
    findChild<QPushButton*>("mcpConfigureOpenCode")->setToolTip(tr("Add Lumen to your global OpenCode configuration. A backup is kept; the token is stored in a separate private file."));
    auto* app=APPLICATION_DYN;
    m_status->setText(app && app->mcp() ? app->mcp()->status() : tr("Local HTTP MCP. The server runs only while Lumen is open. Enable it and apply settings, then connect your client using a Bearer token."));
}

void MCPSettingsPage::updateServerToggle()
{
    m_enabled->setText(m_enabled->isChecked() ? tr("MCP server: On") : tr("MCP server: Off"));
}
