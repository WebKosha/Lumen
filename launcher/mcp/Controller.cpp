// SPDX-License-Identifier: GPL-3.0-only
#include "Controller.h"
#include "Safety.h"
#include <QDir>
#include <QTimer>
#include "settings/Setting.h"
#include "settings/SettingsObject.h"

MCP::Controller::Controller(SettingsObject* settings,InstanceList* instances,ThemeManager* themes,const QString& root,QObject* parent)
    : QObject(parent),m_settings(settings),m_credentialPath(QDir(root).filePath("mcp-access.dat")),m_server(this),m_tools(settings,instances,themes,this)
{
    m_server.tools=[this]{ return m_tools.tools(); };
    m_server.call=[this](const auto& name,const auto& args,Context context,Reply reply){ m_tools.call(name,args,context,reply); };
    connect(settings,&SettingsObject::SettingChanged,this,[this](const Setting& setting,const QVariant&) {
        if (setting.id()=="McpServerEnabled" || setting.id()=="McpServerPort") reconfigure();
        else if (setting.id().startsWith("McpPermission")) m_tools.cancelAll();
    });
    connect(&m_tools,&ToolService::activity,this,[this](const QString& tool,const QString& state) {
        // Method name and state only. Never log arguments, files, headers or tokens.
        m_lastActivity=tool+" — "+state;
        emit statusChanged();
    });
    reconfigure();
}

QString MCP::Controller::endpoint() const
{
    const auto port=m_settings->get("McpServerPort").toInt();
    return QString("http://127.0.0.1:%1/mcp").arg(port);
}

void MCP::Controller::stop()
{
    m_tools.cancelAll();
    m_server.stop();
}

void MCP::Controller::reconfigure()
{
    stop();
    m_lastActivity.clear();
    if (!AccessPolicy::read(m_settings).serverEnabled) m_status=tr("Server is off. No local MCP connections are accepted.");
    else {
        const auto port=m_settings->get("McpServerPort").toInt();
        auto credential=token();
        if (port<1024 || port>65535) m_status=tr("Invalid local port (1024–65535).");
        else if (!credential) m_status=credential.error();
        else if (!m_server.start(static_cast<quint16>(port),credential->toLatin1())) m_status=tr("Cannot start MCP: %1").arg(m_server.errorString());
        else m_status=tr("Listening locally: %1").arg(m_server.endpoint());
    }
    emit statusChanged();
}

Result<QString> MCP::Controller::token(bool rotate)
{
    auto value=localToken(m_credentialPath,rotate);
    if (!value) return std::unexpected(value.error());
    if (rotate) QTimer::singleShot(0,this,&Controller::reconfigure);
    return QString::fromLatin1(*value);
}
