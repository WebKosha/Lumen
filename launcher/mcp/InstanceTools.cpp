// SPDX-License-Identifier: GPL-3.0-only
#include "ToolService.h"
#include "Safety.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUuid>
#include "InstanceList.h"
#include "minecraft/PackProfile.h"
#include "settings/INISettingsObject.h"

namespace {
const QMap<QString,QString> Components{{"minecraft","net.minecraft"},{"fabric","net.fabricmc.fabric-loader"},
    {"forge","net.minecraftforge"},{"neoforge","net.neoforged"},{"quilt","org.quiltmc.quilt-loader"}};
bool validDisplayName(const QString& value) {
    return !value.trimmed().isEmpty() && value.size()<=100 && !QRegularExpression("[\\x00-\\x1f\\x7f]").match(value).hasMatch();
}
QByteArray readSmallFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) && file.size()<=1024*1024 ? file.readAll() : QByteArray();
}
}

Result<QJsonObject> MCP::ToolService::instanceTool(const QString& name,const QJsonObject& args,Context context)
{
    if (name=="instances.list") {
        QJsonArray instances;
        if (m_instances) for (int i=0;i<m_instances->count();++i) instances.append(describeInstance(m_instances->at(i)));
        return QJsonObject{{"instances",instances}};
    }
    if (name=="minecraft.versions") {
        auto document=m_catalog.metadata(Components.value(args.value("component").toString()),context);
        if (!document) return std::unexpected(document.error());
        auto versions=document->object().value("versions").toArray();
        QJsonArray result;
        for (const auto& value : versions) {
            result.append(value);
            if (result.size()>=args.value("limit").toInt(30)) break;
        }
        return QJsonObject{{"versions",result}};
    }
    if (!m_instances) return std::unexpected(QString("Instance model is unavailable"));
    if (name=="instances.get") {
        auto item=instance(args);
        if (!item) return std::unexpected(item.error());
        auto result=describeInstance(*item);
        auto* settings=(*item)->settings();
        QJsonObject preferences;
        for (const auto* key : {"MinMemAlloc","MaxMemAlloc","AutomaticMemory","UseOptimizedJvmArgs","SyncGameLanguage","LaunchMaximized","MinecraftWinWidth","MinecraftWinHeight"})
            preferences.insert(key,QJsonValue::fromVariant(settings->get(key)));
        result.insert("properties",preferences);
        return result;
    }
    QPointer<MinecraftInstance> item;
    QString oldName;
    QByteArray oldPack;
    QString packPath;
    QJsonObject pack;
    if (name!="instances.create") {
        auto found=instance(args,true);
        if (!found) return std::unexpected(found.error());
        item=*found;
        oldName=item->name();
        item->saveNow();
        auto safe=confinedPath(item->instanceRoot(),"mmc-pack.json");
        if (!safe) return std::unexpected(safe.error());
        packPath=*safe;
        oldPack=readSmallFile(packPath);
        pack=QJsonDocument::fromJson(oldPack).object();
        if (!pack.value("components").isArray()) return std::unexpected(QString("Cannot edit an invalid component profile"));
    }
    if (name=="instances.trash") {
        ApprovalRequest request{Capability::CreateVersions,context->client,item->id(),{{oldName,"Installed","Move to reversible launcher trash (including saves)"}}, {}};
        if (auto allowed=authorize(request,context);!allowed) return std::unexpected(allowed.error());
        if (!item || item->isRunning() || item->name()!=oldName) return std::unexpected(QString("Instance changed during confirmation; request again"));
        const auto id=item->id();
        if (!m_instances->trashInstance(id)) return std::unexpected(QString("Could not move the instance to trash"));
        return QJsonObject{{"trashed",id},{"reversible",true}};
    }
    const bool creating=name=="instances.create";
    if (!creating && name!="instances.configure") return std::unexpected(QString("Unknown instance tool"));
    if (!args.contains("name") && !args.contains("minecraft") && !args.contains("loader") && !args.contains("loaderVersion") && args.value("properties").toObject().isEmpty())
        return std::unexpected(QString("No changes were requested"));
    const auto displayName=args.value("name").toString(creating ? QString() : oldName);
    if (!validDisplayName(displayName)) return std::unexpected(QString("Version name must contain 1–100 printable characters"));
    auto components=pack.value("components").toArray();
    auto findVersion=[&](const QString& uid) {
        for (const auto& value : components) if (value.toObject().value("uid")==uid) return value.toObject().value("version").toString();
        return QString();
    };
    const auto mc=args.value("minecraft").toString(findVersion("net.minecraft"));
    QString loader=args.value("loader").toString(creating ? "vanilla" : QString());
    if (loader.isEmpty()) for (auto it=Components.cbegin();it!=Components.cend();++it)
        if (it.key()!="minecraft" && !findVersion(it.value()).isEmpty()) loader=it.key();
    if (loader.isEmpty()) loader="vanilla";
    const auto loaderVersion=args.value("loaderVersion").toString(findVersion(Components.value(loader)));
    QList<ProposedChange> changes;
    if (creating || displayName!=oldName) changes.append({"Name",creating ? "Not created" : oldName,displayName});
    if (creating || args.contains("minecraft") || args.contains("loader") || args.contains("loaderVersion")) {
        if (mc.isEmpty() || (loader!="vanilla" && loaderVersion.isEmpty())) return std::unexpected(QString("Exact Minecraft and loader versions are required"));
        auto validateVersion=[&](const QString& uid,const QString& version)->Result<> {
            auto metadata=m_catalog.metadata(uid,context);
            if (!metadata) return std::unexpected(metadata.error());
            for (const auto& value : metadata->object().value("versions").toArray()) {
                const auto candidate=value.toObject();
                if (candidate.value("version").toString()!=version) continue;
                for (const auto& req : candidate.value("requires").toArray()) {
                    const auto dependency=req.toObject();
                    if (dependency.value("uid")=="net.minecraft" && dependency.contains("equals") && dependency.value("equals")!=mc)
                        return std::unexpected(QString("The requested loader is incompatible with this Minecraft version"));
                }
                return {};
            }
            return std::unexpected(QString("Version not found in official launcher metadata: ")+version);
        };
        if (auto valid=validateVersion("net.minecraft",mc);!valid) return std::unexpected(valid.error());
        if (loader!="vanilla") if (auto valid=validateVersion(Components.value(loader),loaderVersion);!valid) return std::unexpected(valid.error());
        QJsonArray replacement;
        for (const auto& value : components) {
            const auto uid=value.toObject().value("uid").toString();
            if (!Components.values().contains(uid) && uid!="net.fabricmc.intermediary" && uid!="org.quiltmc.hashed") replacement.append(value);
        }
        replacement.append(QJsonObject{{"uid","net.minecraft"},{"version",mc},{"important",true}});
        if (loader!="vanilla") replacement.append(QJsonObject{{"uid",Components.value(loader)},{"version",loaderVersion}});
        changes.append({"Components",QString::fromUtf8(QJsonDocument(components).toJson(QJsonDocument::Compact)),
            QString::fromUtf8(QJsonDocument(replacement).toJson(QJsonDocument::Compact))});
        components=replacement;
    }
    const auto preferences=args.value("properties").toObject();
    QMap<QString,QVariant> oldPreferences;
    if (item) {
        auto* settings=item->settings();
        const int min=preferences.value("MinMemAlloc").toInt(settings->get("MinMemAlloc").toInt());
        const int max=preferences.value("MaxMemAlloc").toInt(settings->get("MaxMemAlloc").toInt());
        if (min>max) return std::unexpected(QString("Minimum memory cannot exceed maximum memory"));
        for (auto it=preferences.begin();it!=preferences.end();++it) {
            if (!settings->contains(it.key())) return std::unexpected(QString("Unsupported instance setting"));
            oldPreferences.insert(it.key(),settings->get(it.key()));
            changes.append({it.key(),settings->get(it.key()).toString(),it.value().toVariant().toString()});
        }
    }
    if (creating) changes.append({"Download policy","Not created","Game libraries/assets download on first launch; no command hooks are copied"});
    const auto instanceId=creating ? "lumen-"+QUuid::createUuid().toString(QUuid::WithoutBraces) : item->id();
    ApprovalRequest request{Capability::CreateVersions,context->client,instanceId,changes,{}};
    if (auto allowed=authorize(request,context);!allowed) return std::unexpected(allowed.error());
    pack.insert("formatVersion",1);
    pack.insert("components",components);
    if (creating) {
        const auto root=QDir(m_instances->primaryDir()).absolutePath();
        if (!QDir().mkpath(root)) return std::unexpected(QString("Cannot create the instance directory"));
        const auto destination=confinedPath(root,instanceId,false);
        if (!destination || QFileInfo::exists(*destination)) return std::unexpected(QString("Instance destination is unavailable"));
        QTemporaryDir staging(QDir(root).filePath(".lumen-create-XXXXXX"));
        if (!staging.isValid()) return std::unexpected(QString("Cannot stage the new version"));
        if (auto saved=writeAtomically(staging.filePath("mmc-pack.json"),QJsonDocument(pack).toJson());!saved) return std::unexpected(saved.error());
        {
            INISettingsObject settings(staging.filePath("instance.cfg"));
            settings.registerSetting("InstanceType","OneSix");
            settings.registerSetting("name",QString());
            settings.registerSetting("iconKey","default");
            settings.set("InstanceType","OneSix");
            settings.set("name",displayName);
            settings.set("iconKey","default");
        }
        if (!QDir().mkpath(staging.filePath("minecraft")) || !stillAllowed(Capability::CreateVersions,context) ||
            !QDir().rename(staging.path(),*destination)) return std::unexpected(QString("Could not commit the new version"));
        staging.setAutoRemove(false);
        m_instances->loadList();
        if (args.contains("group")) m_instances->setInstanceGroup(instanceId,args.value("group").toString());
        auto* created=m_instances->getInstanceById(instanceId);
        if (!created) return std::unexpected(QString("Version was saved but the model could not load it"));
        return describeInstance(created);
    }
    if (!item || item->isRunning() || item->name()!=oldName || readSmallFile(packPath)!=oldPack)
        return std::unexpected(QString("Instance changed during confirmation; nothing was applied"));
    auto* settings=item->settings();
    for (auto it=oldPreferences.begin();it!=oldPreferences.end();++it)
        if (settings->get(it.key())!=it.value()) return std::unexpected(QString("Instance settings changed during confirmation"));
    if (auto saved=writeAtomically(packPath,QJsonDocument(pack).toJson());!saved) return std::unexpected(saved.error());
    {
        const SettingsObject::Lock lock(settings);
        for (auto it=preferences.begin();it!=preferences.end();++it) {
            const auto key=it.key();
            if (key=="MinMemAlloc" || key=="MaxMemAlloc" || key=="AutomaticMemory") settings->set("OverrideMemory",true);
            else if (key=="UseOptimizedJvmArgs") settings->set("OverrideJavaArgs",true);
            else if (key=="SyncGameLanguage") settings->set("OverrideGameLanguage",true);
            else settings->set("OverrideWindow",true);
            settings->set(key,it.value().toVariant());
        }
        item->setName(displayName);
    }
    item->getPackProfile()->reload(Net::Mode::Offline);
    item->saveNow();
    return describeInstance(item);
}
