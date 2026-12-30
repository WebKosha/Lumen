// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <archive.h>
#include <archive_entry.h>
#include "mcp/PackArchive.h"

class LumenMCPArchiveTest : public QObject {
    Q_OBJECT
   private:
    struct Entry { QByteArray path; QByteArray data; bool link=false; };
    static bool zip(const QString& path,const QList<Entry>& entries)
    {
        auto* writer=archive_write_new();
        archive_write_set_format_zip(writer);
#ifdef Q_OS_WIN
        const auto opened=archive_write_open_filename_w(writer,reinterpret_cast<const wchar_t*>(path.utf16()));
#else
        const auto opened=archive_write_open_filename(writer,QFile::encodeName(path).constData());
#endif
        if (opened!=ARCHIVE_OK) { archive_write_free(writer); return false; }
        bool success=true;
        for (const auto& source : entries) {
            auto* entry=archive_entry_new();
            archive_entry_set_pathname_utf8(entry,source.path.constData());
            archive_entry_set_filetype(entry,source.link ? AE_IFLNK : AE_IFREG);
            archive_entry_set_perm(entry,0600);
            if (source.link) archive_entry_set_symlink(entry,"../outside");
            else archive_entry_set_size(entry,source.data.size());
            success=archive_write_header(writer,entry)==ARCHIVE_OK && success;
            if (!source.link && !source.data.isEmpty())
                success=archive_write_data(writer,source.data.constData(),source.data.size())==source.data.size() && success;
            archive_entry_free(entry);
        }
        success=archive_write_close(writer)==ARCHIVE_OK && success;
        archive_write_free(writer);
        return success;
    }
    static Entry manifest() { return {"modrinth.index.json",R"({"formatVersion":1,"game":"minecraft","dependencies":{"minecraft":"1.20.1"},"files":[]})"}; }
   private slots:
    void validPackKeepsOverridesWithinItsPrivateStagingDirectory()
    {
        QTemporaryDir directory;
        const auto archive=directory.filePath("pack.mrpack"), stage=directory.filePath("stage");
        QVERIFY(QDir().mkpath(stage));
        QVERIFY(zip(archive,{manifest(),{"overrides/config/example.json","{}"}}));
        const auto result=MCP::extractPack(archive,stage,"modrinth",{});
        QVERIFY2(result.has_value(),result ? "" : qPrintable(result.error()));
        QCOMPARE(result->manifest.value("game").toString(),QString("minecraft"));
        QVERIFY(QFile::exists(QDir(stage).filePath("overrides/config/example.json")));
        QVERIFY(result->entries.contains("overrides/config/example.json"));
    }
    void unsafeEntriesAreRejected_data()
    {
        QTest::addColumn<QByteArray>("path");
        // libarchive's ZIP writer normalizes backslashes; use an escaping case
        // so extraction must reject it both before and after normalization.
        for (const auto* path : {"../outside.json","overrides/../../outside.json","C:/outside.json","overrides\\..\\..\\outside.json",
                "overrides/config/NUL.json","overrides/config/test.json:stream","overrides/config/trailing.",
                "overrides/config/run.EXE","overrides/config/run.ps1","overrides/config/run.sh","overrides/config/launch.lnk"})
            QTest::newRow(path)<<QByteArray(path);
    }
    void unsafeEntriesAreRejected()
    {
        QFETCH(QByteArray,path);
        QTemporaryDir directory;
        QVERIFY(QDir().mkpath(directory.filePath("stage")));
        QVERIFY(zip(directory.filePath("pack.zip"),{manifest(),{path,"unsafe"}}));
        QVERIFY(!MCP::extractPack(directory.filePath("pack.zip"),directory.filePath("stage"),"modrinth",{}));
        QVERIFY(!QFile::exists(directory.filePath("outside.json")));
    }
    void linksAndDuplicateWindowsNamesCannotBeImported()
    {
        for (const bool link : {false,true}) {
            QTemporaryDir directory;
            QVERIFY(QDir().mkpath(directory.filePath("stage")));
            const auto entries=link ? QList<Entry>{manifest(),{"overrides/config/link",{},true}} :
                QList<Entry>{manifest(),{"overrides/config/Test.json","first"},{"overrides/config/test.json","second"}};
            QVERIFY(zip(directory.filePath("pack.zip"),entries));
            QVERIFY(!MCP::extractPack(directory.filePath("pack.zip"),directory.filePath("stage"),"modrinth",{}));
        }
    }
    void manifestPathsUseTheSameRulesAsArchiveEntries()
    {
        QVERIFY(MCP::safePackPath("config/example.json"));
        QVERIFY(MCP::safePackPath("mods/example.jar"));
        for (const auto* path : {"overrides\\outside.json","../outside.json","config/run.exe","config/run.ps1","config/AUX .json"})
            QVERIFY2(!MCP::safePackPath(path),path);
    }
    void existingStagingContentAndCancelledRequestsAreNotTouched()
    {
        QTemporaryDir directory;
        const auto stage=directory.filePath("stage");
        QVERIFY(QDir().mkpath(stage));
        QVERIFY(zip(directory.filePath("pack.zip"),{manifest()}));
        QFile canary(QDir(stage).filePath("keep.txt"));
        QVERIFY(canary.open(QIODevice::WriteOnly));
        canary.write("keep me"); canary.close();
        QVERIFY(!MCP::extractPack(directory.filePath("pack.zip"),stage,"modrinth",{}));
        QVERIFY(canary.open(QIODevice::ReadOnly));
        QCOMPARE(canary.readAll(),QByteArray("keep me"));
        QVERIFY(QDir().mkpath(directory.filePath("cancelled")));
        auto context=std::make_shared<MCP::RequestContext>(); context->cancelled=true;
        QVERIFY(!MCP::extractPack(directory.filePath("pack.zip"),directory.filePath("cancelled"),"modrinth",context));
        QVERIFY(QDir(directory.filePath("cancelled")).isEmpty());
    }
};

QTEST_MAIN(LumenMCPArchiveTest)
#include "LumenMCPArchive_test.moc"
