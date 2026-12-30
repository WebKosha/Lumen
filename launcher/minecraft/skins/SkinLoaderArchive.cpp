// SPDX-License-Identifier: GPL-3.0-only
#include "SkinLoaderArchive.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>
#include <QSet>
#include <archive.h>
#include <archive_entry.h>
#include "Handle.h"

namespace {
QString checksum(const QByteArray& bytes){return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());}
Result<> store(const QString& path,const QByteArray& bytes)
{
    for(QFileInfo info(QFileInfo(path).absoluteFilePath());;info=QFileInfo(info.dir().absolutePath())){
        if(info.isSymLink()||info.isJunction())return std::unexpected(QStringLiteral("Linked skin loader paths are unsupported"));
        if(info.absoluteFilePath()==info.dir().absolutePath())break;
    }
    if(!QDir().mkpath(QFileInfo(path).absolutePath()))return std::unexpected(QStringLiteral("Cannot create the skin loader cache"));
    QSaveFile output(path);
    if(!output.open(QIODevice::WriteOnly)||output.write(bytes)!=bytes.size()||!output.commit())return std::unexpected(output.errorString());
    return {};
}
bool isLoader(const QString& loader){return QStringList{"forge","fabric","legacy-fabric","neoforge"}.contains(loader);}
}

Result<SkinLoaderArchive> SkinLoaderArchive::open(const QString& path)
{
    const QFileInfo input(path);
    if(input.isSymLink()||input.isJunction()||!input.isFile()||input.size()>96*1024*1024)
        return std::unexpected(QStringLiteral("The bundled skin-loaders.zip is missing or invalid"));
    Handle<archive,archive_read_free> reader(archive_read_new());
    archive_read_support_format_zip(reader.get());
    const auto wide=path.toStdWString();
    if(archive_read_open_filename_w(reader.get(),wide.c_str(),16384)!=ARCHIVE_OK)
        return std::unexpected(QStringLiteral("Cannot open the bundled skin loader archive"));
    SkinLoaderArchive result;
    archive_entry* entry=nullptr;
    int count=0,status=0;qsizetype total=0;
    while((status=archive_read_next_header(reader.get(),&entry))==ARCHIVE_OK){
        if(++count>4096||archive_entry_filetype(entry)!=AE_IFREG||archive_entry_symlink(entry)||archive_entry_hardlink(entry))
            return std::unexpected(QStringLiteral("Invalid file in the skin loader archive"));
        const auto* raw=archive_entry_pathname_utf8(entry);
        if(!raw)return std::unexpected(QStringLiteral("Invalid skin loader filename"));
        const QString name=QString::fromUtf8(raw);
        static const QRegularExpression adapter("\\Aadapters/(forge|fabric|legacy-fabric|neoforge)/[0-9]+(?:\\.[0-9]+){1,2}/(?:adapter\\.properties|lumen-local-skins\\.jar)\\z");
        if(name!="manifest.json"&&name!="engine/lumen-skins.jar"&&!adapter.match(name).hasMatch())
            return std::unexpected(QStringLiteral("Unexpected skin loader archive entry"));
        if(result.m_files.contains(name))return std::unexpected(QStringLiteral("Duplicate skin loader archive entry"));
        const qint64 limit=name.endsWith(".jar")?2*1024*1024:(name=="manifest.json"?1024*1024:16384);
        if(archive_entry_size(entry)<0||archive_entry_size(entry)>limit)return std::unexpected(QStringLiteral("Skin loader entry exceeds its limit"));
        QByteArray data;char buffer[16384];la_ssize_t size;
        while((size=archive_read_data(reader.get(),buffer,sizeof(buffer)))>0){
            if(data.size()+size>limit||(total+=size)>128*1024*1024)return std::unexpected(QStringLiteral("Skin loader archive exceeds its limit"));
            data.append(buffer,size);
        }
        if(size<0)return std::unexpected(QStringLiteral("Cannot read the skin loader archive"));
        result.m_files.insert(name,data);
    }
    if(status!=ARCHIVE_EOF)return std::unexpected(QStringLiteral("Damaged skin loader archive"));
    result.m_manifest=QJsonDocument::fromJson(result.m_files.value("manifest.json")).object();
    if(result.m_manifest.value("schema")!=QJsonValue(1)||!result.m_manifest.value("entries").isArray())
        return std::unexpected(QStringLiteral("Invalid skin loader catalog"));
    const auto engine=result.m_manifest.value("engine").toObject();
    if(engine.value("path")!="engine/lumen-skins.jar"||checksum(result.m_files.value("engine/lumen-skins.jar"))!=engine.value("sha256").toString())
        return std::unexpected(QStringLiteral("Skin engine checksum mismatch"));
    QSet<QString> keys;
    for(const auto& item:result.m_manifest.value("entries").toArray()){
        const auto row=item.toObject();const auto version=row.value("minecraft").toString(),loader=row.value("loader").toString();
        static const QRegularExpression game("\\A[0-9]+(?:\\.[0-9]+){1,2}\\z");
        const auto key=loader+"/"+version;
        if(!game.match(version).hasMatch()||!isLoader(loader)||keys.contains(key)||!QStringList{"launcher-bootstrap","loader-mod"}.contains(row.value("kind").toString()))
            return std::unexpected(QStringLiteral("Invalid skin loader catalog entry"));
        keys.insert(key);
        const auto file="adapters/"+key+"/adapter.properties";
        if(row.value("path")!=file||!result.m_files.contains(file)||checksum(result.m_files.value(file))!=row.value("sha256").toString())
            return std::unexpected(QStringLiteral("Skin adapter checksum mismatch"));
        if(row.value("kind")=="loader-mod"){
            const auto jar="adapters/"+key+"/lumen-local-skins.jar";
            if(row.value("jar")!=jar||!result.m_files.contains(jar)||checksum(result.m_files.value(jar))!=row.value("jarSha256").toString())
                return std::unexpected(QStringLiteral("Skin mod checksum mismatch"));
        }
    }
    return result;
}

bool SkinLoaderArchive::supports(const QString& minecraft,const QString& loader)const
{
    for(const auto& item:m_manifest.value("entries").toArray()){
        const auto row=item.toObject();if(row.value("minecraft")==minecraft&&row.value("loader")==loader)return true;
    }
    return false;
}
Result<QStringList> SkinLoaderArchive::prepare(const QString& minecraft,const QString& loader,
    const QString& cacheRoot,const QString& gameRoot,const QString& playerId,bool publish)const
{
    if(!supports(minecraft,loader))return std::unexpected(QStringLiteral("No bundled skin adapter for Minecraft %1 / %2").arg(minecraft,loader));
    static const QRegularExpression compactUuid("\\A[0-9a-fA-F]{32}\\z");
    const auto uuid=compactUuid.match(playerId).hasMatch()?QUuid::fromRfc4122(QByteArray::fromHex(playerId.toLatin1())):QUuid(playerId);
    if(uuid.isNull())return std::unexpected(QStringLiteral("Invalid player ID for the local skin adapter"));
    const auto bytes=m_files.value("engine/lumen-skins.jar");
    const auto engine=QDir(cacheRoot).absoluteFilePath(checksum(bytes)+"/lumen-skins.jar");
    const auto adapterBytes=m_files.value("adapters/"+loader+"/"+minecraft+"/adapter.properties");
    const auto adapter=QDir(cacheRoot).absoluteFilePath(checksum(adapterBytes)+"/adapter.properties");
    QStringList args;
    QJsonObject selected;
    for(const auto& item:m_manifest.value("entries").toArray()){
        const auto row=item.toObject();if(row.value("minecraft")==minecraft&&row.value("loader")==loader){selected=row;break;}
    }
    if(selected.value("kind")=="loader-mod"){
        const auto jar=m_files.value(selected.value("jar").toString());
        const auto destination=QDir(gameRoot).absoluteFilePath("mods/lumen-local-skins.jar");
        const auto receiptPath=QDir(gameRoot).absoluteFilePath("config/lumen-skins/installed-mod.json");
        if(QFileInfo::exists(destination)){
            QFile old(destination),receipt(receiptPath);
            if(!old.open(QIODevice::ReadOnly)||old.size()>2*1024*1024)return std::unexpected(QStringLiteral("An unknown lumen-local-skins.jar will not be replaced"));
            const auto previous=checksum(old.readAll());
            if(previous!=checksum(jar)){
                if(!receipt.open(QIODevice::ReadOnly)||receipt.size()>4096||QJsonDocument::fromJson(receipt.readAll()).object().value("sha256")!=previous)
                    return std::unexpected(QStringLiteral("An unknown or edited skin mod will not be replaced"));
            }
        }
        TRY(store(destination,jar));
        TRY(store(receiptPath,QJsonDocument(QJsonObject{{"schema",1},{"sha256",checksum(jar)}}).toJson(QJsonDocument::Compact)));
    }else{
        TRY(store(engine,bytes));TRY(store(adapter,adapterBytes));
        args<<"-javaagent:"+engine<<"-Dlumen.skins.adapter="+adapter;
    }
    args.append(QStringList{
        "-Dlumen.skins.root="+QDir(gameRoot).absolutePath(), "-Dlumen.skins.player="+uuid.toString(QUuid::WithoutBraces),
        "-Dlumen.skins.publish="+QString(publish?"true":"false"),"-Dlumen.skins.lan=true" });
    return args;
}
