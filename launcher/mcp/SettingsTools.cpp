// SPDX-License-Identifier: GPL-3.0-only
#include "ToolService.h"
#include "Safety.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include "settings/SettingsObject.h"
#include "ui/themes/LumenTheme.h"
#include "ui/themes/ThemeManager.h"

namespace {
const QStringList PublicSettings{"Language","SyncGameLanguage","AutomaticMemory","UseOptimizedJvmArgs","MinMemAlloc","MaxMemAlloc",
    "NumberOfConcurrentDownloads","ConsoleMaxLines","ShowConsole","ShowConsoleOnError","AutoCloseConsole"};
QJsonObject selectedSettings(SettingsObject* settings) {
    QJsonObject result;
    for (const auto& key : PublicSettings) if (settings->contains(key)) result.insert(key,QJsonValue::fromVariant(settings->get(key)));
    return result;
}
QByteArray readDefinition(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) && file.size()<65536 ? file.readAll() : QByteArray();
}
bool settingsWindowOpen() {
    for (auto* window : QApplication::topLevelWidgets())
        if (window->isVisible() && (window->inherits("PageDialog") || window->inherits("ThemeEditorDialog"))) return true;
    return false;
}
}

Result<QJsonObject> MCP::ToolService::settingsTool(const QString& name,const QJsonObject& args,Context context)
{
    if (name=="settings.get") return QJsonObject{{"settings",selectedSettings(m_settings)}};
    if (name=="settings.update") {
        if (args.isEmpty()) return std::unexpected(QString("No changes were requested"));
        if (settingsWindowOpen()) return std::unexpected(QString("Close Lumen settings and the theme editor before changing them through MCP"));
        QMap<QString,QVariant> old;
        ApprovalRequest request{Capability::LauncherSettings,context->client,{},{},{}};
        for (auto it=args.begin();it!=args.end();++it) {
            if (!PublicSettings.contains(it.key()) || !m_settings->contains(it.key())) return std::unexpected(QString("Setting is not on the safe allowlist"));
            old.insert(it.key(),m_settings->get(it.key()));
            request.changes.append({it.key(),old.value(it.key()).toString(),it.value().toVariant().toString()});
        }
        if (args.value("MinMemAlloc").toInt(m_settings->get("MinMemAlloc").toInt())>args.value("MaxMemAlloc").toInt(m_settings->get("MaxMemAlloc").toInt()))
            return std::unexpected(QString("Minimum memory cannot exceed maximum memory"));
        if (auto allowed=authorize(request,context);!allowed) return std::unexpected(allowed.error());
        if (settingsWindowOpen()) return std::unexpected(QString("Settings were opened during approval; request again"));
        for (auto it=old.begin();it!=old.end();++it)
            if (m_settings->get(it.key())!=it.value()) return std::unexpected(QString("A setting changed while you were confirming; nothing was applied"));
        {
            const SettingsObject::Lock lock(m_settings);
            for (auto it=args.begin();it!=args.end();++it) m_settings->set(it.key(),it.value().toVariant());
        }
        if (settingsChanged) settingsChanged();
        return QJsonObject{{"settings",selectedSettings(m_settings)}};
    }
    if (!m_themes) return std::unexpected(QString("Theme manager is unavailable"));
    if (name=="themes.list") {
        QJsonArray themes;
        for (auto* theme : m_themes->getValidApplicationThemes()) {
            const auto definition=m_themes->definitionForTheme(theme->id());
            themes.append(QJsonObject{{"id",theme->id()},{"name",theme->name()},
                {"definition",QJsonDocument::fromJson(definition.encode()).object()},{"builtIn",LumenTheme::isBuiltInId(theme->id())}});
        }
        return QJsonObject{{"selected",m_settings->get("ApplicationTheme").toString()},{"themes",themes}};
    }
    if (settingsWindowOpen()) return std::unexpected(QString("Close Lumen settings and the theme editor before changing the theme through MCP"));
    const auto id=args.value("id").toString();
    if (!safeFileName(id) || !CatalogClient::validId(id)) return std::unexpected(QString("Invalid theme ID"));
    const auto originalId=m_settings->get("ApplicationTheme").toString();
    ApprovalRequest request{Capability::LauncherTheme,context->client,{},{},{}};
    if (name=="themes.apply") {
        if (!m_themes->isValidApplicationTheme(id)) return std::unexpected(QString("Theme is not installed"));
        request.changes.append({"ApplicationTheme",originalId,id});
        if (auto allowed=authorize(request,context);!allowed) return std::unexpected(allowed.error());
        if (m_settings->get("ApplicationTheme").toString()!=originalId || settingsWindowOpen()) return std::unexpected(QString("Theme changed during confirmation"));
        m_settings->set("ApplicationTheme",id);
        m_themes->applyCurrentlySelectedTheme();
        return QJsonObject{{"selected",id}};
    }
    if (name!="themes.save" || LumenTheme::isBuiltInId(id)) return std::unexpected(QString("Built-in themes cannot be overwritten; choose a new custom ID"));
    QJsonObject document=args;
    document.remove("id"); document.remove("apply");
    document.insert("format","lumen-theme"); document.insert("version",1);
    auto decoded=LumenThemeData::decode(QJsonDocument(document).toJson());
    if (!decoded) return std::unexpected(decoded.error());
    const auto root=m_themes->getApplicationThemesFolder().absolutePath();
    if (!QDir(root).exists()) return std::unexpected(QString("Theme directory is unavailable"));
    auto folder=confinedPath(root,id,false);
    if (!folder) return std::unexpected(folder.error());
    QString path=QDir(*folder).filePath("theme.json");
    QByteArray before;
    if (QFileInfo::exists(*folder)) {
        auto safe=confinedPath(root,id+"/theme.json",false);
        if (!safe) return std::unexpected(safe.error());
        path=*safe;
        before=readDefinition(path);
    }
    request.changes.append({"Theme "+id,before.isEmpty() ? "Not created" : QString::fromUtf8(before),QString::fromUtf8(decoded->encode())});
    if (args.value("apply").toBool()) request.changes.append({"ApplicationTheme",originalId,id});
    if (auto allowed=authorize(request,context);!allowed) return std::unexpected(allowed.error());
    if (readDefinition(path)!=before || settingsWindowOpen() || m_settings->get("ApplicationTheme").toString()!=originalId)
        return std::unexpected(QString("Theme changed during confirmation; nothing was saved"));
    folder=confinedPath(root,id,false);
    if (!folder || !QDir().mkpath(*folder)) return std::unexpected(QString("Cannot create the custom theme folder"));
    auto safe=confinedPath(root,id+"/theme.json",false);
    if (!safe) return std::unexpected(safe.error());
    if (auto saved=decoded->save(*safe);!saved) return std::unexpected(saved.error());
    m_themes->refresh();
    if (args.value("apply").toBool()) {
        m_settings->set("ApplicationTheme",id);
        m_themes->applyCurrentlySelectedTheme();
    }
    return QJsonObject{{"saved",id},{"selected",m_settings->get("ApplicationTheme").toString()}};
}
