// SPDX-License-Identifier: GPL-3.0-only
#include "CatalogClient.h"
#include "Safety.h"

#include <QCryptographicHash>
#include <QEventLoop>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>
#include <QUrlQuery>

namespace {
const QString MR = "https://api.modrinth.com/v2";
const QString CF = "https://api.curseforge.com/v1";
const QMap<QString,int> Classes{{"mod",6},{"resourcepack",12},{"shader",6552},{"modpack",4471}};
const QMap<QString,int> Loaders{{"forge",1},{"fabric",4},{"quilt",5},{"neoforge",6}};
QString scalar(const QJsonValue& value) { return value.isString() ? value.toString() : QString::number(value.toInteger()); }
QString compact(const QJsonArray& array) { return QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact)); }
QJsonObject versionSummary(const QString& provider,const QJsonObject& object)
{
    if (provider == "modrinth") return {{"id",object.value("id")},{"name",object.value("name")},
        {"gameVersions",object.value("game_versions")},{"loaders",object.value("loaders")},{"dependencies",object.value("dependencies")}};
    return {{"id",scalar(object.value("id"))},{"name",object.value("displayName")},{"gameVersions",object.value("gameVersions")},
        {"dependencies",object.value("dependencies")},{"available",!object.value("downloadUrl").toString().isEmpty()}};
}
}

QJsonObject MCP::ContentFile::describe() const
{
    return {{"provider",provider},{"project",project},{"version",version},{"kind",kind},{"filename",name},{"size",size},
        {"hash",QString::fromLatin1(hash)},{"dependencies",dependencies},{"gameVersions",gameVersions},{"loaders",loaders}};
}
MCP::CatalogClient::CatalogClient(QObject* parent) : QObject(parent) {}
bool MCP::CatalogClient::validId(const QString& id)
{
    static const QRegularExpression valid("^[A-Za-z0-9_-]{1,128}$");
    return valid.match(id).hasMatch();
}
bool MCP::CatalogClient::allowedDownload(const QUrl& url)
{
    const auto host = url.host().toLower();
    return url.scheme() == "https" && url.port(-1) == -1 && url.userInfo().isEmpty() && url.fragment().isEmpty() &&
        (host == "cdn.modrinth.com" || host == "edge.forgecdn.net" || host == "mediafilez.forgecdn.net");
}

Result<QByteArray> MCP::CatalogClient::get(const QUrl& url, qsizetype limit, Context context, bool api)
{
    const auto host = url.host();
    if (api && (url.scheme() != "https" || !url.userInfo().isEmpty() || url.port(-1) != -1 ||
        (host != "api.modrinth.com" && host != "api.curseforge.com" && host != "meta.prismlauncher.org")))
        return std::unexpected(QString("Only official catalog and launcher metadata endpoints are allowed"));
    if (!api && !allowedDownload(url)) return std::unexpected(QString("Unsupported download host; no mirror fallback is used"));
    if (context && context->cancelled) return std::unexpected(QString("Operation cancelled"));
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,"Lumen/1.0.0 (Minecraft Java launcher)");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(45000);
    if (api && host == "api.curseforge.com") {
        if (curseForgeKey.isEmpty()) return std::unexpected(QString("CurseForge requires your application API key in Settings > API"));
        request.setRawHeader("x-api-key",curseForgeKey.toUtf8());
    }
    auto* reply = m_network.get(request);
    reply->setReadBufferSize(qMin<qsizetype>(limit+1,1024*1024));
    QEventLoop loop;
    QTimer deadline, cancellation;
    deadline.setSingleShot(true);
    deadline.start(120000);
    cancellation.start(100);
    QByteArray bytes;
    bool oversized = false, timedOut = false;
    connect(&deadline,&QTimer::timeout,&loop,[&] { timedOut=true; reply->abort(); });
    connect(&cancellation,&QTimer::timeout,&loop,[&] { if (context && context->cancelled) reply->abort(); });
    connect(reply,&QNetworkReply::readyRead,&loop,[&] {
        bytes += reply->readAll();
        if (bytes.size() > limit) { oversized=true; reply->abort(); }
    });
    connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
    loop.exec();
    bytes += reply->readAll();
    const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const bool success = reply->error() == QNetworkReply::NoError && status == 200;
    reply->deleteLater();
    if (context && context->cancelled) return std::unexpected(QString("Operation cancelled"));
    if (oversized || bytes.size() > limit) return std::unexpected(QString("Catalog response/file exceeds the configured size limit"));
    if (timedOut) return std::unexpected(QString("Catalog request timed out"));
    if (!success) return std::unexpected(QString("Official catalog request failed (HTTP %1); no mirrors were used").arg(status));
    return bytes;
}

Result<QJsonDocument> MCP::CatalogClient::json(const QUrl& url, Context context)
{
    auto bytes = get(url,8*1024*1024,context,true);
    if (!bytes) return std::unexpected(bytes.error());
    QJsonParseError parse;
    auto document=QJsonDocument::fromJson(*bytes,&parse);
    if (parse.error != QJsonParseError::NoError) return std::unexpected(QString("Invalid official catalog response"));
    return document;
}

Result<QJsonObject> MCP::CatalogClient::search(const QString& provider,const QString& kind,const QString& query,
    const QString& gameVersion,const QString& loader,int offset,Context context)
{
    if (!Classes.contains(kind)) return std::unexpected(QString("Unknown content kind"));
    if (!loader.isEmpty() && !Loaders.contains(loader)) return std::unexpected(QString("Unknown mod loader"));
    QUrl url;
    QUrlQuery args;
    if (provider == "modrinth") {
        url=QUrl(MR+"/search");
        args.addQueryItem("query",query);
        args.addQueryItem("limit","20");
        args.addQueryItem("offset",QString::number(offset));
        QJsonArray facets{QJsonArray{"project_type:"+kind}};
        if (!gameVersion.isEmpty()) facets.append(QJsonArray{"versions:"+gameVersion});
        if (!loader.isEmpty()) facets.append(QJsonArray{"categories:"+loader});
        args.addQueryItem("facets",compact(facets));
    } else if (provider == "curseforge") {
        url=QUrl(CF+"/mods/search");
        args.addQueryItem("gameId","432");
        args.addQueryItem("classId",QString::number(Classes.value(kind)));
        args.addQueryItem("searchFilter",query);
        args.addQueryItem("pageSize","20");
        args.addQueryItem("index",QString::number(offset));
        if (!gameVersion.isEmpty()) args.addQueryItem("gameVersion",gameVersion);
        if (!loader.isEmpty()) args.addQueryItem("modLoaderType",QString::number(Loaders.value(loader)));
    } else return std::unexpected(QString("Provider must be modrinth or curseforge"));
    url.setQuery(args);
    auto document=json(url,context);
    if (!document) return std::unexpected(document.error());
    const auto source=document->object().value(provider=="modrinth" ? "hits" : "data").toArray();
    QJsonArray projects;
    for (const auto& value : source) {
        const auto project=value.toObject();
        projects.append(QJsonObject{{"id",provider=="modrinth" ? project.value("project_id").toString() : scalar(project.value("id"))},
            {"name",project.value(provider=="modrinth" ? "title" : "name")},
            {"description",project.value(provider=="modrinth" ? "description" : "summary").toString().left(2048)},
            {"provider",provider},{"kind",kind}});
    }
    return QJsonObject{{"projects",projects},{"offset",offset},{"nextOffset",offset+source.size()}};
}

Result<QJsonArray> MCP::CatalogClient::versions(const QString& provider,const QString& project,
    const QString& gameVersion,const QString& loader,Context context)
{
    if (!validId(project)) return std::unexpected(QString("Invalid project ID"));
    if (!loader.isEmpty() && !Loaders.contains(loader)) return std::unexpected(QString("Unknown mod loader"));
    QUrl url;
    QUrlQuery args;
    if (provider=="modrinth") {
        url=QUrl(MR+"/project/"+project+"/version");
        if (!gameVersion.isEmpty()) args.addQueryItem("game_versions",compact(QJsonArray{gameVersion}));
        if (!loader.isEmpty()) args.addQueryItem("loaders",compact(QJsonArray{loader}));
    } else if (provider=="curseforge" && project.toULongLong()>0) {
        url=QUrl(CF+"/mods/"+project+"/files");
        args.addQueryItem("pageSize","50");
        if (!gameVersion.isEmpty()) args.addQueryItem("gameVersion",gameVersion);
        if (!loader.isEmpty()) args.addQueryItem("modLoaderType",QString::number(Loaders.value(loader)));
    } else return std::unexpected(QString("Invalid provider or numeric CurseForge project ID"));
    url.setQuery(args);
    auto document=json(url,context);
    if (!document) return std::unexpected(document.error());
    QJsonArray result;
    const auto source=provider=="modrinth" ? document->array() : document->object().value("data").toArray();
    for (const auto& value : source) {
        result.append(versionSummary(provider,value.toObject()));
        if (result.size()>=100) break;
    }
    return result;
}

Result<MCP::ContentFile> MCP::CatalogClient::file(const QString& provider,const QString& project,const QString& version,Context context)
{
    if (!validId(project) || !validId(version)) return std::unexpected(QString("Invalid project/version ID"));
    if (provider!="modrinth" && provider!="curseforge") return std::unexpected(QString("Unknown catalog provider"));
    if (provider=="curseforge" && (!project.toULongLong() || !version.toULongLong())) return std::unexpected(QString("CurseForge IDs must be numeric"));
    auto detail=json(QUrl(provider=="modrinth" ? MR+"/project/"+project : CF+"/mods/"+project),context);
    if (!detail) return std::unexpected(detail.error());
    const auto projectData=provider=="modrinth" ? detail->object() : detail->object().value("data").toObject();
    const auto actualProject=scalar(projectData.value("id"));
    auto document=json(QUrl(provider=="modrinth" ? MR+"/version/"+version : CF+"/mods/"+actualProject+"/files/"+version),context);
    if (!document) return std::unexpected(document.error());
    const auto object=provider=="modrinth" ? document->object() : document->object().value("data").toObject();
    ContentFile file;
    file.provider=provider;
    file.project=actualProject;
    file.version=scalar(object.value("id"));
    file.dependencies=object.value("dependencies").toArray();
    if (provider=="modrinth") {
        if (object.value("project_id").toString()!=actualProject) return std::unexpected(QString("Version does not belong to the selected project"));
        file.kind=projectData.value("project_type").toString();
        auto files=object.value("files").toArray();
        QJsonObject selected;
        for (const auto& value : files) if (selected.isEmpty() || value.toObject().value("primary").toBool()) selected=value.toObject();
        file.name=selected.value("filename").toString();
        file.url=QUrl(selected.value("url").toString());
        file.size=selected.value("size").toInteger();
        file.hash=selected.value("hashes").toObject().value("sha512").toString().toLatin1().toLower();
        file.hashAlgorithm=QCryptographicHash::Sha512;
        file.gameVersions=object.value("game_versions").toArray();
        file.loaders=object.value("loaders").toArray();
    } else {
        if (scalar(object.value("modId"))!=actualProject) return std::unexpected(QString("File does not belong to the selected project"));
        file.kind=Classes.key(projectData.value("classId").toInt());
        file.name=object.value("fileName").toString();
        file.url=QUrl(object.value("downloadUrl").toString());
        file.size=object.value("fileLength").toInteger();
        for (const auto& hash : object.value("hashes").toArray()) if (hash.toObject().value("algo").toInt()==1) {
            file.hash=hash.toObject().value("value").toString().toLatin1().toLower();
            file.hashAlgorithm=QCryptographicHash::Sha1;
        }
        file.gameVersions=object.value("gameVersions").toArray();
        for (const auto& value : file.gameVersions) {
            const auto candidate=value.toString().toLower();
            if (Loaders.contains(candidate)) file.loaders.append(candidate);
        }
    }
    if (file.kind.isEmpty() || file.version!=version || !safeFileName(file.name) || !allowedDownload(file.url) || file.size<=0 ||
        file.size>512LL*1024*1024 || !QRegularExpression("^[a-f0-9]{40}$|^[a-f0-9]{128}$").match(QString::fromLatin1(file.hash)).hasMatch())
        return std::unexpected(QString("Catalog file is unavailable, too large, has an unsafe name, unsupported URL or lacks a verifiable hash"));
    return file;
}

Result<QJsonDocument> MCP::CatalogClient::metadata(const QString& uid,Context context)
{
    if (uid!="net.minecraft" && uid!="net.fabricmc.fabric-loader" && uid!="net.minecraftforge" && uid!="net.neoforged" && uid!="org.quiltmc.quilt-loader")
        return std::unexpected(QString("Unsupported Minecraft component"));
    return json(QUrl("https://meta.prismlauncher.org/v1/"+uid+"/index.json"),context);
}

Result<QString> MCP::CatalogClient::projectForVersion(const QString& version,Context context)
{
    if (!validId(version)) return std::unexpected(QString("Invalid dependency version ID"));
    auto document=json(QUrl(MR+"/version/"+version),context);
    if (!document) return std::unexpected(document.error());
    const auto project=document->object().value("project_id").toString();
    if (!validId(project)) return std::unexpected(QString("Dependency version has no valid project ID"));
    return project;
}

Result<> MCP::CatalogClient::download(const ContentFile& file,const QString& destination,Context context)
{
    if (!allowedDownload(file.url) || file.size<=0 || file.size>512LL*1024*1024)
        return std::unexpected(QString("Unsafe catalog download"));
    QSaveFile output(destination);
    output.setDirectWriteFallback(false);
    if (!output.open(QIODevice::WriteOnly)) return std::unexpected(QString("Cannot stage catalog download"));
    QNetworkRequest request(file.url);
    request.setHeader(QNetworkRequest::UserAgentHeader,"Lumen/1.0.0 (Minecraft Java launcher)");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(45000);
    auto* reply=m_network.get(request);
    reply->setReadBufferSize(256*1024);
    QCryptographicHash hash(static_cast<QCryptographicHash::Algorithm>(file.hashAlgorithm));
    QEventLoop loop;
    QTimer deadline,cancellation;
    deadline.setSingleShot(true);
    deadline.start(600000);
    cancellation.start(100);
    qint64 written=0;
    bool failed=false;
    auto drain=[&] {
        const auto bytes=reply->readAll();
        if (written+bytes.size()>file.size || output.write(bytes)!=bytes.size()) { failed=true; reply->abort(); return; }
        hash.addData(bytes);
        written+=bytes.size();
    };
    connect(reply,&QNetworkReply::readyRead,&loop,drain);
    connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
    connect(&deadline,&QTimer::timeout,&loop,[&]{ failed=true; reply->abort(); });
    connect(&cancellation,&QTimer::timeout,&loop,[&]{ if (context && context->cancelled) reply->abort(); });
    loop.exec();
    drain();
    const bool success=!failed && reply->error()==QNetworkReply::NoError && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==200;
    reply->deleteLater();
    if (context && context->cancelled) return std::unexpected(QString("Download cancelled; no staged file was installed"));
    if (!success || written!=file.size || hash.result().toHex()!=file.hash)
        return std::unexpected(QString("Catalog download failed or its size/hash mismatched; no mirror was used and nothing was installed"));
    if (!output.commit()) return std::unexpected(QString("Could not commit the verified download"));
    return {};
}
