// SPDX-License-Identifier: GPL-3.0-only
#include "ToolService.h"
#include "Safety.h"
#include "PackArchive.h"

#include <QCryptographicHash>
#include <QDirIterator>
#include <QFile>
#include <QJsonDocument>
#include <QTimer>
#include <QUuid>
#include "InstanceList.h"
#include "settings/INISettingsObject.h"

Result<QJsonObject> MCP::ToolService::importModpack(const QJsonObject& args,Context context)
{
    if (!m_instances || !stillAllowed(Capability::CreateVersions,context) || !stillAllowed(Capability::ManageMods,context))
        return std::unexpected(QString("Modpack import needs both creation and content-management permission"));
    const auto name=args.value("name").toString();
    if (!safeFileName(name) || name.size()>100) return std::unexpected(QString("Choose a printable pack name of 1–100 characters"));
    auto file=m_catalog.file(args.value("provider").toString(),args.value("project").toString(),args.value("version").toString(),context);
    if (!file) return std::unexpected(file.error());
    if (file->kind!="modpack") return std::unexpected(QString("This catalog project is not a modpack"));
    const auto id="lumen-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QList<ProposedChange> changes{{"New version","Not created",name},
        {"Pinned official modpack","Not installed",QString::fromUtf8(QJsonDocument(file->describe()).toJson(QJsonDocument::Compact))},
        {"Import scope","No existing version is modified","Only this archive and its manifest's pinned official CDN files in a new isolated game directory"}};
    for (const auto capability : {Capability::CreateVersions,Capability::ManageMods}) {
        ApprovalRequest request{capability,context->client,id,changes,{}};
        if (auto allowed=authorize(request,context);!allowed) return std::unexpected(allowed.error());
    }
    if (m_jobs.size()>=32) return std::unexpected(QString("Too many jobs; restart after active jobs finish"));
    const auto jobId=QUuid::createUuid().toString(QUuid::WithoutBraces);
    Job job;
    job.context=std::make_shared<RequestContext>();
    job.context->client=context->client;
    job.capability=Capability::CreateVersions;
    job.result={{"instance",id},{"name",name}};
    m_jobs.insert(jobId,job);
    queueJob([this,jobId,id,name,file=*file]{ importPackJob(jobId,id,name,file); });
    return QJsonObject{{"job",jobId},{"instance",id},{"status","queued"}};
}

void MCP::ToolService::importPackJob(const QString& jobId,const QString& instanceId,const QString& displayName,const ContentFile& source)
{
    auto& job=m_jobs[jobId];
    job.status="running";
    auto allowed=[&] { return stillAllowed(Capability::CreateVersions,job.context) && stillAllowed(Capability::ManageMods,job.context); };
    auto fail=[&](const QString& error) { job.error=error; job.status=job.context->cancelled ? "cancelled" : "failed"; emit activity("modpacks.import",job.status); };
    if (!allowed()) { fail("Import permission was revoked"); return; }
    QTemporaryDir downloads;
    if (!downloads.isValid()) { fail("Cannot create temporary pack download folder"); return; }
    const auto archivePath=downloads.filePath("pack.zip");
    auto downloaded=m_catalog.download(source,archivePath,job.context);
    if (!downloaded) { fail(downloaded.error()); return; }
    const auto extractedPath=downloads.filePath("extracted");
    if (!QDir().mkpath(extractedPath)) { fail("Cannot create extraction folder"); return; }
    auto pack=extractPack(archivePath,extractedPath,source.provider,job.context);
    if (!pack) { fail(pack.error()); return; }
    const auto root=QDir(m_instances->primaryDir()).absolutePath();
    if (!QDir().mkpath(root)) { fail("Cannot create the instance directory"); return; }
    QTemporaryDir staging(QDir(root).filePath(".lumen-pack-XXXXXX"));
    if (!staging.isValid() || !QDir().mkpath(staging.filePath("minecraft"))) { fail("Cannot stage a new pack instance"); return; }
    const auto game=staging.filePath("minecraft");
    QJsonArray components;
    QList<QPair<ContentFile,QString>> files;
    QSet<QString> targets;
    qint64 size=0;
    const auto manifest=pack->manifest;
    if (source.provider=="modrinth") {
        if (manifest.value("formatVersion").toInt()!=1 || manifest.value("game")!="minecraft") { fail("Unsupported Modrinth manifest"); return; }
        const auto dependencies=manifest.value("dependencies").toObject();
        const QMap<QString,QString> known{{"minecraft","net.minecraft"},{"fabric-loader","net.fabricmc.fabric-loader"},
            {"forge","net.minecraftforge"},{"neoforge","net.neoforged"},{"quilt-loader","org.quiltmc.quilt-loader"}};
        for (auto it=dependencies.begin();it!=dependencies.end();++it) {
            if (!known.contains(it.key()) || !it.value().isString()) { fail("Unsupported modpack runtime dependency"); return; }
            components.append(QJsonObject{{"uid",known.value(it.key())},{"version",it.value()}});
        }
        const auto entries=manifest.value("files").toArray();
        if (entries.size()>2000) { fail("Too many manifest downloads"); return; }
        for (const auto& raw : entries) {
            const auto entry=raw.toObject();
            if (entry.value("env").toObject().value("client")=="unsupported") continue;
            ContentFile file;
            file.name=QFileInfo(entry.value("path").toString()).fileName();
            file.hash=entry.value("hashes").toObject().value("sha512").toString().toLatin1();
            file.hashAlgorithm=QCryptographicHash::Sha512;
            file.size=entry.value("fileSize").toInteger();
            const auto urls=entry.value("downloads").toArray();
            for (const auto& url : urls) if (CatalogClient::allowedDownload(QUrl(url.toString()))) { file.url=QUrl(url.toString()); break; }
            const auto relative=entry.value("path").toString();
            if (!safePackPath(relative) || !relative.contains('/') ||
                !QStringList{"mods","resourcepacks","shaderpacks","config"}.contains(relative.section('/',0,0)) ||
                !CatalogClient::allowedDownload(file.url) || file.hash.size()!=128 || file.size<=0 || file.size>512LL*1024*1024) {
                fail("Pack contains an unsupported download path, missing hash or non-official download; no mirror fallback is used"); return;
            }
            if (targets.contains(relative.toCaseFolded())) { fail("Duplicate manifest download path"); return; }
            targets.insert(relative.toCaseFolded());
            size+=file.size;
            files.append({file,relative});
        }
    } else {
        if (manifest.value("manifestType")!="minecraftModpack" || manifest.value("manifestVersion").toInt()!=1) { fail("Unsupported CurseForge manifest"); return; }
        const auto minecraft=manifest.value("minecraft").toObject();
        components.append(QJsonObject{{"uid","net.minecraft"},{"version",minecraft.value("version")},{"important",true}});
        for (const auto& raw : minecraft.value("modLoaders").toArray()) {
            const auto id=raw.toObject().value("id").toString();
            const auto loader=id.section('-',0,0);
            const QMap<QString,QString> known{{"forge","net.minecraftforge"},{"neoforge","net.neoforged"},
                {"fabric","net.fabricmc.fabric-loader"},{"quilt","org.quiltmc.quilt-loader"}};
            if (!known.contains(loader)) { fail("Unsupported CurseForge mod loader"); return; }
            components.append(QJsonObject{{"uid",known.value(loader)},{"version",id.mid(loader.size()+1)}});
        }
        const auto entries=manifest.value("files").toArray();
        if (entries.size()>2000) { fail("Too many manifest files"); return; }
        for (const auto& raw : entries) {
            if (!allowed()) { fail("Import permission revoked"); return; }
            const auto entry=raw.toObject();
            if (entry.contains("required") && !entry.value("required").toBool()) continue;
            auto file=m_catalog.file("curseforge",QString::number(entry.value("projectID").toInteger()),QString::number(entry.value("fileID").toInteger()),job.context);
            if (!file) { fail(file.error()); return; }
            const QMap<QString,QString> folders{{"mod","mods"},{"resourcepack","resourcepacks"},{"shader","shaderpacks"}};
            if (!folders.contains(file->kind)) { fail("Unsupported file type inside the CurseForge pack"); return; }
            const auto relative=folders.value(file->kind)+"/"+file->name;
            if (targets.contains(relative.toCaseFolded())) { fail("Duplicate manifest download path"); return; }
            targets.insert(relative.toCaseFolded());
            size+=file->size;
            files.append({*file,relative});
        }
    }
    if (size>4LL*1024*1024*1024) { fail("Pack downloads exceed the 4 GiB per-import limit"); return; }
    bool hasMinecraft=false;
    for (const auto& value : components) if (value.toObject().value("uid")=="net.minecraft" && !value.toObject().value("version").toString().isEmpty()) hasMinecraft=true;
    if (!hasMinecraft) { fail("The pack has no valid Minecraft version"); return; }
    job.total=static_cast<int>(files.size());
    for (const auto& [file,relative] : files) {
        if (!allowed()) { fail("Import permission revoked; the staged pack was not installed"); return; }
        const auto parent=relative.section('/',0,-2);
        QString directory=game;
        for (const auto& segment : parent.split('/')) {
            auto safe=confinedPath(directory,segment,false);
            if (!safe || !QDir().mkpath(*safe)) { fail("Cannot create safe content folder"); return; }
            directory=*safe;
        }
        auto destination=confinedPath(game,relative,false);
        if (!destination) { fail(destination.error()); return; }
        auto saved=m_catalog.download(file,*destination,job.context);
        if (!saved) { fail(saved.error()); return; }
        ++job.completed;
    }
    const QStringList overrideRoots=source.provider=="modrinth" ? QStringList{"overrides","client-overrides"} : QStringList{pack->overrideFolder};
    for (const auto& overrideRoot : overrideRoots) {
        for (const auto& entry : pack->entries) {
            if (!entry.startsWith(overrideRoot+"/")) continue;
            const auto relative=entry.mid(overrideRoot.size()+1);
            if (targets.contains(relative.toCaseFolded())) { fail("An override collides with a pinned download; the pack was not installed"); return; }
            auto sourcePath=confinedPath(extractedPath,entry);
            if (!sourcePath) { fail(sourcePath.error()); return; }
            QString parent=game;
            const auto parts=relative.split('/');
            for (qsizetype i=0;i+1<parts.size();++i) {
                auto safe=confinedPath(parent,parts[i],false);
                if (!safe || !QDir().mkpath(*safe)) { fail("Unsafe override directory"); return; }
                parent=*safe;
            }
            auto target=confinedPath(game,relative,false);
            if (!target) { fail(target.error()); return; }
            if (QFileInfo::exists(*target)) QFile::remove(*target); // owned private staging only
            if (!QFile::copy(*sourcePath,*target)) { fail("Cannot stage pack overrides"); return; }
        }
    }
    QJsonObject profile{{"formatVersion",1},{"components",components}};
    if (!writeAtomically(staging.filePath("mmc-pack.json"),QJsonDocument(profile).toJson())) { fail("Cannot write the pack component profile"); return; }
    {
        INISettingsObject settings(staging.filePath("instance.cfg"));
        settings.registerSetting("InstanceType",""); settings.registerSetting("name",""); settings.registerSetting("iconKey","");
        settings.set("InstanceType","OneSix"); settings.set("name",displayName); settings.set("iconKey","default");
    }
    const auto destination=confinedPath(root,instanceId,false);
    if (!allowed() || !destination || QFileInfo::exists(*destination) || !QDir().rename(staging.path(),*destination)) { fail("Could not commit the new modpack; no existing version was modified"); return; }
    staging.setAutoRemove(false);
    m_instances->loadList();
    job.status="completed";
    job.result.insert("files",job.completed);
    emit activity("modpacks.import","completed");
}
