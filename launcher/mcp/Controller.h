// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QObject>
#include "LocalServer.h"
#include "ToolService.h"

class SettingsObject;
namespace MCP {
class Controller final : public QObject {
    Q_OBJECT
   public:
    Controller(SettingsObject* settings,InstanceList* instances,ThemeManager* themes,const QString& dataRoot,QObject* parent=nullptr);
    void reconfigure();
    void stop();
    QString endpoint() const;
    bool isListening() const { return m_server.isListening(); }
    QString status() const { return m_lastActivity.isEmpty() ? m_status : m_status+"\n"+tr("Last operation: %1").arg(m_lastActivity); }
    Result<QString> token(bool rotate=false);
    ToolService* service() { return &m_tools; }
   signals:
    void statusChanged();
   private:
    SettingsObject* m_settings;
    QString m_credentialPath;
    LocalServer m_server;
    ToolService m_tools;
    QString m_status;
    QString m_lastActivity;
};
}
