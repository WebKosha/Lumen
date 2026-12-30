// SPDX-License-Identifier: GPL-3.0-only
#include "PackArchive.h"
#include "Safety.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <archive.h>
#include <archive_entry.h>
#include <memory>

bool MCP::safePackPath(const QString& relative)
{
    if (relative.isEmpty() || relative.size()>220 || relative.contains('\\') || relative.startsWith('/')) return false;
    for (const auto& part : relative.split('/')) if (!safeFileName(part)) return false;
    static const QStringList blocked{"exe","dll","com","bat","cmd","ps1","psm1","vbs","vbe","lnk","url",
        "scr","msi","cpl","pif","hta","reg","wsf","wsh","scf","sh","appx","msix","dmg","so","dylib"};
    return !blocked.contains(QFileInfo(relative).suffix().toLower());
}

Result<MCP::ExtractedPack> MCP::extractPack(const QString& archivePath,const QString& destination,const QString& provider,Context context)
{
    if (provider!="modrinth" && provider!="curseforge") return std::unexpected(QString("Unknown modpack provider"));
    if (!QDir(destination).exists() || !QDir(destination).isEmpty()) return std::unexpected(QString("Pack staging root must be empty"));
    std::unique_ptr<archive,decltype(&archive_read_free)> archive(archive_read_new(),archive_read_free);
    archive_read_support_filter_all(archive.get());
    archive_read_support_format_zip(archive.get());
#ifdef Q_OS_WIN
    const auto opened=archive_read_open_filename_w(archive.get(),reinterpret_cast<const wchar_t*>(archivePath.utf16()),65536);
#else
    const auto opened=archive_read_open_filename(archive.get(),QFile::encodeName(archivePath).constData(),65536);
#endif
    if (opened!=ARCHIVE_OK) return std::unexpected(QString("Cannot open official modpack ZIP"));
    ExtractedPack result;
    QSet<QString> seen;
    qint64 total=0;
    archive_entry* entry=nullptr;
    int status;
    while ((status=archive_read_next_header(archive.get(),&entry))==ARCHIVE_OK) {
        if (context && context->cancelled) return std::unexpected(QString("Modpack import cancelled"));
        const auto* raw=archive_entry_pathname_utf8(entry);
        if (!raw) return std::unexpected(QString("Pack contains a non-UTF-8 file name"));
        auto name=QString::fromUtf8(raw);
        if (name.endsWith('/')) name.chop(1);
        if (!safePackPath(name) ||
            archive_entry_symlink(entry) || archive_entry_hardlink(entry)) return std::unexpected(QString("Pack contains an unsafe path or link"));
        const auto parts=name.split('/');
        if (seen.contains(name.toCaseFolded()) || seen.size()>=20000) return std::unexpected(QString("Pack contains duplicate paths or too many entries"));
        seen.insert(name.toCaseFolded());
        const auto type=archive_entry_filetype(entry);
        if (type!=AE_IFREG && type!=AE_IFDIR) return std::unexpected(QString("Pack contains a special file"));
        QString current=destination;
        for (qsizetype i=0;i<parts.size()-(type==AE_IFDIR ? 0 : 1);++i) {
            auto safe=confinedPath(current,parts[i],false);
            if (!safe || !QDir().mkpath(*safe)) return std::unexpected(QString("Cannot create a confined pack folder"));
            current=*safe;
        }
        if (type==AE_IFDIR) continue;
        const auto size=archive_entry_size(entry);
        if (size<0 || size>512LL*1024*1024 || total+size>2LL*1024*1024*1024) return std::unexpected(QString("Pack exceeds extraction safety limits"));
        auto target=confinedPath(destination,name,false);
        if (!target) return std::unexpected(target.error());
        QSaveFile output(*target);
        output.setDirectWriteFallback(false);
        if (!output.open(QIODevice::WriteOnly)) return std::unexpected(QString("Cannot stage a pack file"));
        char buffer[65536];
        qint64 written=0;
        for (;;) {
            const auto count=archive_read_data(archive.get(),buffer,sizeof(buffer));
            if (count==0) break;
            if (count<0 || written+count>size || (context && context->cancelled) || output.write(buffer,count)!=count)
                return std::unexpected(QString("Pack extraction failed, exceeded its declared size or was cancelled"));
            written+=count;
        }
        if (written!=size || !output.commit()) return std::unexpected(QString("Incomplete pack archive entry"));
        total+=written;
        result.entries.append(name);
    }
    if (status!=ARCHIVE_EOF) return std::unexpected(QString("Corrupt pack ZIP"));
    const auto manifestName=provider=="modrinth" ? "modrinth.index.json" : "manifest.json";
    auto manifest=confinedPath(destination,manifestName);
    if (!manifest) return std::unexpected(QString("The official modpack manifest is missing"));
    QFile file(*manifest);
    if (!file.open(QIODevice::ReadOnly) || file.size()>4*1024*1024) return std::unexpected(QString("Invalid pack manifest size"));
    QJsonParseError parse;
    result.manifest=QJsonDocument::fromJson(file.readAll(),&parse).object();
    if (parse.error!=QJsonParseError::NoError || result.manifest.isEmpty()) return std::unexpected(QString("Invalid pack manifest JSON"));
    if (provider=="curseforge") {
        result.overrideFolder=result.manifest.value("overrides").toString("overrides");
        if (!safeFileName(result.overrideFolder)) return std::unexpected(QString("Unsafe pack override folder"));
    }
    return result;
}
