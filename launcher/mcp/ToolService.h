// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTemporaryDir>
#include <optional>
#include "AccessPolicy.h"
#include "CatalogClient.h"
#include "LocalServer.h"
#include "Result.h"
#include "ui/dialogs/MCPApprovalDialog.h"

class InstanceList;
class MinecraftInstance;
class SettingsObject;
class ThemeManager;

namespace MCP {
class ToolService final : public QObject {
    Q_OBJECT
   public:
    ToolService(SettingsObject* settings,InstanceList* instances,ThemeManager* themes,QObject* parent=nullptr);
    QJsonArray tools() const;
    void call(const QString& name,const QJsonObject& arguments,Context context,Reply reply);
    void cancelAll();
    bool busy() const { return m_busy || m_jobExecuting || !m_pending.isEmpty(); }
    std::function<QString()> curseForgeKey;
    std::function<void()> settingsChanged;
   signals:
    void activity(const QString& tool,const QString& state);
   private:
    struct Definition { QString description; QJsonObject schema; bool readOnly; };
    static QMap<QString,Definition> definitions();
    Result<QJsonObject> run(const QString& name,const QJsonObject& args,Context context);
    Result<QJsonObject> instanceTool(const QString& name,const QJsonObject& args,Context context);
    Result<QJsonObject> contentTool(const QString& name,const QJsonObject& args,Context context);
    Result<QJsonObject> importModpack(const QJsonObject& args,Context context);
    void importPackJob(const QString& jobId,const QString& instanceId,const QString& displayName,const ContentFile& archive);
    Result<QJsonObject> logTool(const QString& name,const QJsonObject& args,Context context);
    Result<QJsonObject> settingsTool(const QString& name,const QJsonObject& args,Context context);
    Result<MinecraftInstance*> instance(const QJsonObject& args,bool writable=false) const;
    Result<> authorize(const ApprovalRequest& request,Context context);
    bool stillAllowed(Capability capability,Context context) const;
    QString contentDirectory(MinecraftInstance* instance,const QString& kind) const;
    QJsonObject describeInstance(MinecraftInstance* instance) const;
    struct Job {
        Context context;
        Capability capability;
        QString status="queued";
        int completed=0,total=0;
        QString error;
        QJsonObject result;
    };
    Result<QString> beginInstall(const QString& instanceId,const QList<ContentFile>& files,Context context);
    void installFiles(const QString& jobId,const QString& instanceId,const QList<ContentFile>& files);
    void queueJob(std::function<void()> work);
    void startNextJob();
    SettingsObject* m_settings;
    InstanceList* m_instances;
    ThemeManager* m_themes;
    CatalogClient m_catalog;
    bool m_busy=false;
    bool m_jobExecuting=false;
    QList<std::function<void()>> m_pending;
    Context m_active;
    QMap<QString,Job> m_jobs;
};
}
