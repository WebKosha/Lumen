// SPDX-License-Identifier: GPL-3.0-only
#include "ToolService.h"
#include "Safety.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTimer>
#include <QUuid>
#include "InstanceList.h"
#include "minecraft/PackProfile.h"

namespace {
const QMap<QString,QString> Folders{{"mod","mods"},{"resourcepack","resourcepacks"},{"shader","shaderpacks"}};
bool validContentName(const QString& name,const QString& kind) {
    auto active=name;
    if (active.endsWith(".disabled")) active.chop(9);
    return MCP::safeFileName(name) && (kind=="mod" ? active.endsWith(".jar",Qt::CaseInsensitive) : active.endsWith(".zip",Qt::CaseInsensitive));
}
QByteArray fileHash(const QString& path,QCryptographicHash::Algorithm algorithm) {
    QFile file(path);
    QCryptographicHash hash(algorithm);
    return file.open(QIODevice::ReadOnly) && hash.addData(&file) ? hash.result().toHex() : QByteArray();
}
}

QString MCP::ToolService::contentDirectory(MinecraftInstance* item,const QString& kind) const
{
    if (!Folders.contains(kind)) return {};
    return QDir(item->gameRoot()).filePath(Folders.value(kind));
}

Result<QJsonObject> MCP::ToolService::contentTool(const QString& name,const QJsonObject& args,Context context)
{
    const auto provider=args.value("provider").toString();
    if (name=="content.search") return m_catalog.search(provider,args.value("kind").toString(),args.value("query").toString(),
        args.value("minecraft").toString(),args.value("loader").toString(),args.value("offset").toInt(),context);
    if (name=="content.versions") {
        auto versions=m_catalog.versions(provider,args.value("project").toString(),args.value("minecraft").toString(),args.value("loader").toString(),context);
        if (!versions) return std::unexpected(versions.error());
        return QJsonObject{{"versions",*versions}};
    }
    auto found=instance(args,name!="content.list");
    if (!found) return std::unexpected(found.error());
    QPointer<MinecraftInstance> item=*found;
    const auto instanceId=item->id();
    const auto expectedComponents=describeInstance(item).value("components").toObject();
    if (name!="content.list") for (const auto& job : m_jobs)
        if (job.result.value("instance").toString()==instanceId && (job.status=="queued" || job.status=="running"))
            return std::unexpected(QString("An installation is already active for this version"));
    auto game=confinedPath(item->instanceRoot(),QFileInfo(item->gameRoot()).fileName());
    if (!game) return std::unexpected(game.error());
    const auto kind=args.value("kind").toString();
    if (name=="content.list") {
        ApprovalRequest request{Capability::ManageMods,context->client,instanceId,{{Folders.value(kind),"Not read","List file names and sizes only"}}, {}};
        if (auto allowed=authorize(request,context);!allowed) return std::unexpected(allowed.error());
        auto directory=confinedPath(*game,Folders.value(kind),false);
        if (!directory) return std::unexpected(directory.error());
        QJsonArray files;
        for (const auto& file : QDir(*directory).entryInfoList(QDir::Files|QDir::NoSymLinks,QDir::Name)) {
            if (!validContentName(file.fileName(),kind) || !confinedPath(*game,Folders.value(kind)+"/"+file.fileName())) continue;
            files.append(QJsonObject{{"filename",file.fileName()},{"bytes",file.size()},{"enabled",!file.fileName().endsWith(".disabled")}});
            if (files.size()>=2000) break;
        }
        return QJsonObject{{"files",files}};
    }
    if (name=="content.manage") {
        const auto filename=args.value("filename").toString(), action=args.value("action").toString();
        if (!validContentName(filename,kind)) return std::unexpected(QString("Unsupported content file name"));
        const auto relative=Folders.value(kind)+"/"+filename;
        auto path=confinedPath(*game,relative);
        if (!path) return std::unexpected(path.error());
        const auto previousSize=QFileInfo(*path).size();
        const auto previousTime=QFileInfo(*path).lastModified();
        QString target=filename;
        if (action=="disable" && !target.endsWith(".disabled")) target += ".disabled";
        if (action=="enable" && target.endsWith(".disabled")) target.chop(9);
        if (action!="trash" && target==filename) return QJsonObject{{"filename",filename},{"changed",false}};
        ApprovalRequest request{Capability::ManageMods,context->client,instanceId,
            {{relative,action=="trash" ? "Installed" : filename,action=="trash" ? "Move to reversible content trash" : target}}, {}};
        if (auto allowed=authorize(request,context);!allowed) return std::unexpected(allowed.error());
        if (!item || item->isRunning()) return std::unexpected(QString("Instance was removed or started during approval"));
        path=confinedPath(*game,relative);
        if (!path || QFileInfo(*path).size()!=previousSize || QFileInfo(*path).lastModified()!=previousTime)
            return std::unexpected(QString("Content changed during approval; nothing was changed"));
        QString destination;
        if (action=="trash") {
            const auto trash=confinedPath(item->instanceRoot(),".lumen-content-trash",false);
            if (!trash || !QDir().mkpath(*trash)) return std::unexpected(QString("Cannot create reversible content trash"));
            auto safe=confinedPath(*trash,QUuid::createUuid().toString(QUuid::WithoutBraces)+"-"+filename,false);
            if (!safe) return std::unexpected(safe.error());
            destination=*safe;
        } else {
            auto safe=confinedPath(*game,Folders.value(kind)+"/"+target,false);
            if (!safe) return std::unexpected(safe.error());
            destination=*safe;
        }
        if (QFileInfo::exists(destination) || !QFile::rename(*path,destination)) return std::unexpected(QString("Destination exists or the content could not be moved"));
        return QJsonObject{{"changed",true},{"filename",target},{"trashed",action=="trash"},{"reversible",true}};
    }
    if (name!="content.install") return std::unexpected(QString("Unknown content tool"));
    if (!stillAllowed(Capability::ManageMods,context)) return std::unexpected(QString("Content management is denied"));
    item->settings();
    auto* profile=item->getPackProfile();
    const auto mc=profile->getComponentVersion("net.minecraft");
    QString loader;
    for (const auto& pair : {qMakePair(QString("fabric"),QString("net.fabricmc.fabric-loader")),qMakePair(QString("forge"),QString("net.minecraftforge")),
        qMakePair(QString("neoforge"),QString("net.neoforged")),qMakePair(QString("quilt"),QString("org.quiltmc.quilt-loader"))})
        if (!profile->getComponentVersion(pair.second).isEmpty()) loader=pair.first;
    if (mc.isEmpty()) return std::unexpected(QString("This version has no Minecraft component"));
    QList<ContentFile> files;
    QMap<QString,QString> selected;
    qint64 totalSize=0;
    std::function<Result<>(QString,QString,int)> resolve=[&](QString project,QString version,int depth)->Result<> {
        if (depth>16 || files.size()>=64) return std::unexpected(QString("Dependency plan exceeds safety limits; install smaller explicit groups"));
        auto file=m_catalog.file(provider,project,version,context);
        if (!file) return std::unexpected(file.error());
        if (selected.contains(file->project)) return selected.value(file->project)==file->version ? Result<>{} : std::unexpected(QString("Conflicting pinned dependency versions"));
        if (file->kind=="modpack") return std::unexpected(QString("Use modpacks.import for complete modpack archives, not content.install"));
        if (!Folders.contains(file->kind) || !validContentName(file->name,file->kind)) return std::unexpected(QString("Unsupported content type or extension"));
        if (!file->gameVersions.contains(mc)) return std::unexpected(QString("Catalog content does not declare support for Minecraft ")+mc);
        if (file->kind=="mod" && (loader.isEmpty() || (!file->loaders.isEmpty() && !file->loaders.contains(loader))))
            return std::unexpected(QString("Mod loader is missing or incompatible with this mod"));
        totalSize += file->size;
        if (totalSize>1024LL*1024*1024) return std::unexpected(QString("Installation exceeds the 1 GiB per-operation safety limit"));
        selected.insert(file->project,file->version);
        files.append(*file);
        for (const auto& raw : file->dependencies) {
            const auto dep=raw.toObject();
            const bool required=provider=="modrinth" ? dep.value("dependency_type")=="required" : dep.value("relationType").toInt()==3;
            if (!required) continue;
            QString depProject=provider=="modrinth" ? dep.value("project_id").toString() : QString::number(dep.value("modId").toInteger());
            QString depVersion=provider=="modrinth" ? dep.value("version_id").toString() : QString();
            if (depProject.isEmpty() && !depVersion.isEmpty()) {
                auto projectId=m_catalog.projectForVersion(depVersion,context);
                if (!projectId) return std::unexpected(projectId.error());
                depProject=*projectId;
            }
            if (depVersion.isEmpty()) {
                auto versions=m_catalog.versions(provider,depProject,mc,loader,context);
                if (!versions) return std::unexpected(versions.error());
                if (versions->isEmpty()) return std::unexpected(QString("No compatible required dependency version was found"));
                depVersion=versions->first().toObject().value("id").toString();
            }
            if (auto resolved=resolve(depProject,depVersion,depth+1);!resolved) return resolved;
        }
        return {};
    };
    if (auto resolved=resolve(args.value("project").toString(),args.value("version").toString(),0);!resolved) return std::unexpected(resolved.error());
    if (!item || item->isRunning()) return std::unexpected(QString("Instance changed while resolving dependencies"));
    QList<ProposedChange> changes;
    QSet<QString> destinations;
    for (const auto& file : files) {
        const auto relative=Folders.value(file.kind)+"/"+file.name;
        if (destinations.contains(relative.toLower())) return std::unexpected(QString("Two projects resolve to the same file name"));
        destinations.insert(relative.toLower());
        const auto path=QDir(*game).filePath(relative);
        if (QFileInfo::exists(path)) {
            auto safe=confinedPath(*game,relative);
            if (!safe || fileHash(*safe,static_cast<QCryptographicHash::Algorithm>(file.hashAlgorithm))!=file.hash)
                return std::unexpected(QString("A different file already exists: ")+relative+". Move the old file to content trash explicitly first.");
        }
        changes.append({relative,QFileInfo::exists(path) ? "Already installed (same hash)" : "Not installed",
            QString("%1 / %2 / %3 (%4 bytes), verified hash %5").arg(file.provider,file.project,file.version).arg(file.size).arg(QString::fromLatin1(file.hash))});
    }
    ApprovalRequest request{Capability::ManageMods,context->client,instanceId,changes,{}};
    if (auto allowed=authorize(request,context);!allowed) return std::unexpected(allowed.error());
    if (!item || item->isRunning() || describeInstance(item).value("components").toObject()!=expectedComponents)
        return std::unexpected(QString("Instance changed during approval; nothing was installed"));
    auto job=beginInstall(instanceId,files,context);
    if (!job) return std::unexpected(job.error());
    return QJsonObject{{"job",*job},{"status","queued"},{"files",files.size()},{"totalBytes",totalSize},
        {"note","Call jobs.get for completion. Only the approved pinned files will be installed; no overwrite occurs."}};
}

Result<QString> MCP::ToolService::beginInstall(const QString& instanceId,const QList<ContentFile>& files,Context)
{
    if (m_jobs.size()>=32) {
        for (auto it=m_jobs.begin();it!=m_jobs.end();) {
            if (it->status!="queued" && it->status!="running") it=m_jobs.erase(it); else ++it;
        }
        if (m_jobs.size()>=32) return std::unexpected(QString("Too many active jobs"));
    }
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    Job job;
    job.context=std::make_shared<RequestContext>();
    job.context->client="approved installation";
    job.capability=Capability::ManageMods;
    job.total=static_cast<int>(files.size());
    job.result={{"instance",instanceId}};
    if (auto found=instance({{"instance",instanceId}});found)
        job.result.insert("expectedComponents",describeInstance(*found).value("components"));
    m_jobs.insert(id,job);
    queueJob([this,id,instanceId,files]{ installFiles(id,instanceId,files); });
    return id;
}

void MCP::ToolService::installFiles(const QString& jobId,const QString& instanceId,const QList<ContentFile>& files)
{
    auto& job=m_jobs[jobId];
    job.status="running";
    auto fail=[&](const QString& message) { job.error=message; job.status=job.context->cancelled ? "cancelled" : "failed"; emit activity("content.install",job.status); };
    if (!stillAllowed(job.capability,job.context)) { fail("Installation was cancelled or its permission was revoked"); return; }
    auto found=instance({{"instance",instanceId}},true);
    if (!found) { fail(found.error()); return; }
    QPointer<MinecraftInstance> item=*found;
    const auto instanceRoot=item->instanceRoot(),gameRoot=item->gameRoot();
    QTemporaryDir staging;
    if (!staging.isValid()) { fail("Could not create installation staging directory"); return; }
    for (qsizetype i=0;i<files.size();++i) {
        if (!stillAllowed(job.capability,job.context)) { fail("Permission revoked; no staged files were installed"); return; }
        auto downloaded=m_catalog.download(files[i],staging.filePath(QString::number(i)),job.context);
        if (!downloaded) { fail(downloaded.error()); return; }
        ++job.completed;
    }
    if (!item || item->isRunning() || !stillAllowed(job.capability,job.context) ||
        describeInstance(item).value("components")!=job.result.value("expectedComponents")) {
        fail("Instance changed or permission was revoked; no files were installed"); return;
    }
    auto game=confinedPath(instanceRoot,QFileInfo(gameRoot).fileName());
    if (!game) { fail(game.error()); return; }
    QList<QPair<QString,QString>> commits;
    for (qsizetype i=0;i<files.size();++i) {
        const auto& file=files[i];
        const auto folder=confinedPath(*game,Folders.value(file.kind),false);
        if (!folder || !QDir().mkpath(*folder)) { fail("Cannot create the approved content folder"); return; }
        const auto path=confinedPath(*game,Folders.value(file.kind)+"/"+file.name,false);
        if (!path) { fail(path.error()); return; }
        if (QFileInfo::exists(*path)) {
            if (fileHash(*path,static_cast<QCryptographicHash::Algorithm>(file.hashAlgorithm))!=file.hash) { fail("An existing destination changed; nothing was overwritten"); return; }
            continue;
        }
        commits.append({staging.filePath(QString::number(i)),*path});
    }
    QJsonArray installed;
    for (const auto& [source,destination] : commits) {
        // QFile::copy refuses overwrite. Bytes were pinned and verified in staging.
        if (!stillAllowed(job.capability,job.context) || !QFile::copy(source,destination)) {
            job.result.insert("installed",installed);
            fail("Could not commit all files. Already installed files are reported; nothing existing was overwritten."); return;
        }
        installed.append(QFileInfo(destination).fileName());
    }
    job.result.insert("installed",installed);
    job.status="completed";
    emit activity("content.install","completed");
}
