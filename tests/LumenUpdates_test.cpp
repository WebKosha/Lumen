// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QQueue>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include "settings/INISettingsObject.h"
#include "minecraft/auth/AccountList.h"
#include "translations/CatalogTranslator.h"
#include "translations/LumenTranslator.h"
#include "ui/pages/global/UpdatesPage.h"
#include "ui/themes/LumenTheme.h"
#include "updates/Client.h"

namespace {
struct Response { QByteArray body; int status = 200; QUrl redirect; };
class FakeReply final : public QNetworkReply {
public:
    FakeReply(const QNetworkRequest& request, Response response, QObject* parent) : QNetworkReply(parent)
    {
        setRequest(request);
        setUrl(request.url());
        setOperation(QNetworkAccessManager::GetOperation);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, response.status);
        if (!response.redirect.isEmpty()) setAttribute(QNetworkRequest::RedirectionTargetAttribute, response.redirect);
        open(QIODevice::ReadOnly);
        QTimer::singleShot(0, this, [this, response] {
            if (isFinished()) return;
            m_bytes = response.body;
            emit readyRead();
            if (!isFinished()) { setFinished(true); emit finished(); }
        });
    }
    void abort() override
    {
        if (isFinished()) return;
        setError(OperationCanceledError, "Cancelled");
        setFinished(true);
        emit finished();
    }
    qint64 bytesAvailable() const override { return m_bytes.size() - m_offset + QNetworkReply::bytesAvailable(); }
protected:
    qint64 readData(char* data, qint64 maximum) override
    {
        const auto count = qMin(maximum, m_bytes.size() - m_offset);
        if (count <= 0) return -1;
        memcpy(data, m_bytes.constData() + m_offset, size_t(count));
        m_offset += count;
        return count;
    }
private:
    QByteArray m_bytes;
    qint64 m_offset = 0;
};
class FakeNetwork final : public QNetworkAccessManager {
public:
    QQueue<Response> responses;
    QList<QNetworkRequest> requests;
protected:
    QNetworkReply* createRequest(Operation, const QNetworkRequest& request, QIODevice*) override
    {
        requests.append(request);
        return new FakeReply(request, responses.isEmpty() ? Response{ {}, 500, {} } : responses.dequeue(), this);
    }
};
const QByteArray payload("Synthetic test bytes. Never execute this file.\n");
QByteArray digest() { return QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex(); }
QJsonObject release(QString tag = "v1.0.6", bool withDigest = true)
{
    const auto version = tag.startsWith('v') ? tag.mid(1) : tag;
    const QString filename = "Lumen-Setup-" + version + ".exe";
    const QString base = "https://github.com/WebKosha/Lumen/releases/download/" + tag + '/';
    QJsonObject installer{ { "name", filename }, { "browser_download_url", base + filename }, { "state", "uploaded" },
                           { "size", payload.size() } };
    if (withDigest) installer["digest"] = "sha256:" + QString::fromLatin1(digest());
    return { { "tag_name", tag }, { "draft", false }, { "prerelease", false }, { "body", "<b>Plain release notes</b>" },
             { "assets", QJsonArray{ installer, QJsonObject{ { "name", filename + ".sha256" }, { "size", 89 },
                     { "state", "uploaded" }, { "browser_download_url", base + filename + ".sha256" } } } } };
}
QByteArray json(const QJsonObject& object) { return QJsonDocument(object).toJson(QJsonDocument::Compact); }
}

class LumenUpdatesTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { Q_INIT_RESOURCE(lumen); QStandardPaths::setTestModeEnabled(true); }
    void endpointsAreOnlyTheRequestedRepository()
    {
        QCOMPARE(LumenUpdates::releasesApi(), QUrl("https://api.github.com/repos/WebKosha/Lumen/releases/latest"));
        QCOMPARE(LumenUpdates::releasesPage(), QUrl("https://github.com/WebKosha/Lumen/releases"));
    }
    void numericStableVersionsOnly()
    {
        QVERIFY(LumenUpdates::versionNumber("v1.0.10"));
        QVERIFY(LumenUpdates::versionNumber("1.0.5"));
        QVERIFY(LumenUpdates::versionNumber("1.1"));
        for (const auto* tag : { "1", "1.01", "1.0.5-beta", "../1.0.6", "1.0.05", "9999999.0.0", "1.0.6/evil", "1.0.6\n" })
            QVERIFY2(!LumenUpdates::versionNumber(tag), tag);
        auto newer = LumenUpdates::parseRelease(json(release("v1.0.10")), "1.0.9");
        QVERIFY(newer && newer->has_value());
        QCOMPARE(newer->value().version, QString("1.0.10"));
        for (const auto& tag : { "1.0.5", "v1.0.4" }) {
            auto parsed = LumenUpdates::parseRelease(json(release(tag)), "1.0.5");
            QVERIFY(parsed && !parsed->has_value());
        }
        for (const auto* key : { "draft", "prerelease" }) {
            auto object = release(); object[key] = true;
            const auto parsed = LumenUpdates::parseRelease(json(object), "1.0.5");
            QVERIFY(parsed && !parsed->has_value());
        }
    }
    void minorReleaseNamesAndPatchVersionsCompareWithoutChangingAssets()
    {
        for (const auto& tag : { QString("v1.1"), QString("1.1"), QString("v1.1.0") }) {
            auto parsed = LumenUpdates::parseRelease(json(release(tag)), "1.0.5");
            QVERIFY(parsed && parsed->has_value());
            const auto text = tag.startsWith('v') ? tag.mid(1) : tag;
            QCOMPARE(parsed->value().version, text);
            QCOMPARE(parsed->value().filename, "Lumen-Setup-" + text + ".exe");
            for (const auto& current : { QString("1.1"), QString("1.1.0"), QString("1.1.1") }) {
                auto equalOrOlder = LumenUpdates::parseRelease(json(release(tag)), current);
                QVERIFY(equalOrOlder && !equalOrOlder->has_value());
            }
        }
        auto patch = LumenUpdates::parseRelease(json(release("v1.1.1")), "1.1");
        QVERIFY(patch && patch->has_value());
    }
    void malformedAndUntrustedAssetsAreRejected()
    {
        QVERIFY(!LumenUpdates::parseRelease("{}", "1.0.5"));
        QVERIFY(!LumenUpdates::parseRelease("not json", "1.0.5"));
        QVERIFY(!LumenUpdates::parseRelease(QByteArray(1024 * 1024 + 1, ' '), "1.0.5"));
        for (const auto& bad : { QString("http://github.com/WebKosha/Lumen/releases/download/v1.0.6/Lumen-Setup-1.0.6.exe"),
                                QString("https://github.com/another/repo/releases/download/v1.0.6/Lumen-Setup-1.0.6.exe"),
                                QString("https://github.com.evil.test/WebKosha/Lumen/releases/download/v1.0.6/Lumen-Setup-1.0.6.exe") }) {
            auto object = release();
            auto assets = object["assets"].toArray();
            auto asset = assets[0].toObject(); asset["browser_download_url"] = bad;
            assets[0] = asset; object["assets"] = assets;
            QVERIFY(!LumenUpdates::parseRelease(json(object), "1.0.5"));
        }
        auto object = release();
        auto assets = object["assets"].toArray(); assets.append(assets[0]); object["assets"] = assets;
        QVERIFY(!LumenUpdates::parseRelease(json(object), "1.0.5"));
        object = release("v1.0.6", false); assets = object["assets"].toArray(); assets.removeAt(1); object["assets"] = assets;
        QVERIFY(!LumenUpdates::parseRelease(json(object), "1.0.5"));
    }
    void failedSettingsWriteBlocksTheInstallerUntilSaved()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        INISettingsObject settings(dir.filePath("lumen.cfg"));
        settings.registerSetting("AutomaticMemory", true);
        QVERIFY(!settings.hasPendingSave());
        settings.setFilePath(dir.path());  // A directory cannot be replaced with an INI file.
        {
            SettingsObject::Lock lock(&settings);
            settings.set("AutomaticMemory", false);
            QVERIFY(settings.hasPendingSave());
        }
        QVERIFY(settings.hasPendingSave());
        settings.setFilePath(dir.filePath("lumen.cfg"));
        { SettingsObject::Lock retry(&settings); }
        QVERIFY(!settings.hasPendingSave());
        INISettingsObject reloaded(dir.filePath("lumen.cfg"));
        reloaded.registerSetting("AutomaticMemory", true);
        QVERIFY(!reloaded.get("AutomaticMemory").toBool());
    }
    void neverDeleteAnUnexpectedAccountsFolder()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("accounts.json");
        QVERIFY(dir.isValid() && QDir().mkdir(path));
        QFile canary(QDir(path).filePath("preserve-me.txt"));
        QVERIFY(canary.open(QIODevice::WriteOnly));
        canary.write("preserve");
        canary.close();
        AccountList accounts;
        accounts.setListFilePath(path);
        QVERIFY(!accounts.saveList());
        QVERIFY(canary.open(QIODevice::ReadOnly));
        QCOMPARE(canary.readAll(), QByteArray("preserve"));
    }
    void installedMinorReleaseCanDownloadPatchAndOnlyInstallAfterConfirmation()
    {
        FakeNetwork network;
        network.responses.enqueue({ json(release("v1.1.1")) });
        network.responses.enqueue({ payload });
        LumenUpdates::Client client(&network, "1.1");
        QTemporaryDir dir;
        INISettingsObject settings(dir.filePath("lumen.cfg"));
        settings.registerSetting("LumenCheckUpdates", true);
        UpdatesPage page(&settings, &client, true);
        QSignalSpy requested(&page, &UpdatesPage::installRequested);
        auto* download = page.findChild<QPushButton*>("lumenDownloadUpdate");
        auto* install = page.findChild<QPushButton*>("lumenInstallUpdate");
        QVERIFY(download && install && download->isHidden() && install->isHidden());
        page.findChild<QPushButton*>("lumenCheckUpdates")->click();
        QTRY_VERIFY(!download->isHidden() && download->isEnabled());
        QVERIFY(install->isHidden());
        download->click();
        QTRY_VERIFY(!install->isHidden());
        QVERIFY(client.verifiedInstaller());
        QCOMPARE(network.requests.last().url(), QUrl("https://github.com/WebKosha/Lumen/releases/download/v1.1.1/Lumen-Setup-1.1.1.exe"));
        QCOMPARE(requested.size(), 0);
        install->click();
        QCOMPARE(requested.size(), 1);
    }
    void checksumsAreBoundToTheInstallerFilename()
    {
        const QByteArray valid = digest() + "  Lumen-Setup-1.0.6.exe\n";
        QVERIFY(LumenUpdates::parseChecksum(valid, "Lumen-Setup-1.0.6.exe"));
        QVERIFY(!LumenUpdates::parseChecksum(valid, "another.exe"));
        QVERIFY(!LumenUpdates::parseChecksum(digest(), "Lumen-Setup-1.0.6.exe"));
        QVERIFY(!LumenUpdates::parseChecksum(valid + valid, "Lumen-Setup-1.0.6.exe"));
    }
    void backgroundCheckIsDailyAndCanBeDisabled()
    {
        QVERIFY(LumenUpdates::checkDue(true, 0, 100000));
        QVERIFY(!LumenUpdates::checkDue(false, 0, 100000));
        QVERIFY(!LumenUpdates::checkDue(true, 99999, 100000));
        QVERIFY(LumenUpdates::checkDue(true, 100, 100 + 86400));
        QVERIFY(LumenUpdates::checkDue(true, 200000, 100000));
    }
    void checkDownloadVerifyAndTamperDetection()
    {
        FakeNetwork network;
        network.responses.enqueue({ json(release()) });
        network.responses.enqueue({ payload });
        LumenUpdates::Client client(&network, "1.0.5");
        client.check();
        QTRY_COMPARE(client.state(), LumenUpdates::Client::State::Available);
        QCOMPARE(network.requests.size(), 1); // Checking never downloads code.
        QVERIFY(network.requests[0].rawHeader("Authorization").isEmpty());
        client.download();
        QTRY_COMPARE(client.state(), LumenUpdates::Client::State::Ready);
        QCOMPARE(client.progress(), 100);
        const auto file = client.verifiedInstaller();
        QVERIFY(file);
        QFile modified(*file);
        QVERIFY(modified.open(QIODevice::WriteOnly));
        QCOMPARE(modified.write(QByteArray(payload.size(), 'x')), payload.size());
        modified.close();
        QVERIFY(!client.verifiedInstaller());
    }
    void checksumFileFallbackAndOfficialRedirect()
    {
        FakeNetwork network;
        network.responses.enqueue({ json(release("v1.0.6", false)) });
        network.responses.enqueue({ digest() + "  Lumen-Setup-1.0.6.exe\n" });
        network.responses.enqueue({ {}, 302, QUrl("https://release-assets.githubusercontent.com/github-production-release-asset/1/test?signature=fixture") });
        network.responses.enqueue({ payload });
        LumenUpdates::Client client(&network, "1.0.5");
        client.check();
        QTRY_COMPARE(client.state(), LumenUpdates::Client::State::Available);
        client.download();
        QTRY_COMPARE(client.state(), LumenUpdates::Client::State::Ready);
        QCOMPARE(network.requests.size(), 4);
        QVERIFY(client.verifiedInstaller());
    }
    void downloadFailuresNeverProduceARunnableUpdate_data()
    {
        QTest::addColumn<int>("scenario");
        QTest::newRow("corrupt") << 0;
        QTest::newRow("oversize") << 1;
        QTest::newRow("short") << 2;
        QTest::newRow("untrusted-redirect") << 3;
    }
    void downloadFailuresNeverProduceARunnableUpdate()
    {
        QFETCH(int, scenario);
        FakeNetwork network;
        network.responses.enqueue({ json(release()) });
        if (scenario == 0) network.responses.enqueue({ QByteArray(payload.size(), 'x') });
        if (scenario == 1) network.responses.enqueue({ payload + "extra" });
        if (scenario == 2) network.responses.enqueue({ "short" });
        if (scenario == 3) network.responses.enqueue({ {}, 302, QUrl("https://evil.test/payload.exe") });
        LumenUpdates::Client client(&network, "1.0.5");
        client.check();
        QTRY_COMPARE(client.state(), LumenUpdates::Client::State::Available);
        client.download();
        QTRY_COMPARE(client.state(), LumenUpdates::Client::State::Error);
        QVERIFY(!client.verifiedInstaller());
        QCOMPARE(network.requests.size(), 2);
    }
    void unavailableRepositoryAndCancellation()
    {
        for (int status : { 404, 403, 429, 500 }) {
            FakeNetwork network;
            network.responses.enqueue({ "{}", status });
            LumenUpdates::Client client(&network, "1.0.5");
            client.check();
            QTRY_COMPARE(client.state(), LumenUpdates::Client::State::Error);
            QVERIFY(!client.message().isEmpty());
            QVERIFY(!client.release());
        }
        FakeNetwork network;
        network.responses.enqueue({ json(release()) });
        LumenUpdates::Client client(&network, "1.0.5");
        client.check(); client.cancel();
        QCoreApplication::processEvents();
        QCOMPARE(client.state(), LumenUpdates::Client::State::Idle);
        QVERIFY(!client.release());
        QVERIFY(!client.verifiedInstaller());
    }
    void settingsAreLocalizedAndApplyOnlyOnSave_data()
    {
        QTest::addColumn<QString>("language");
        QTest::addColumn<QString>("checkCaption");
        QTest::newRow("en") << QString("en_US") << QString("Check now");
        QTest::newRow("ru") << QString("ru") << QString::fromUtf8("Проверить сейчас");
        QTest::newRow("uk") << QString("uk") << QString::fromUtf8("Перевірити зараз");
    }
    void settingsAreLocalizedAndApplyOnlyOnSave()
    {
        QFETCH(QString, language);
        QFETCH(QString, checkCaption);
        LumenTranslator translator(std::make_unique<CatalogTranslator>(language));
        QCoreApplication::installTranslator(&translator);
        const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
        FakeNetwork network;
        LumenUpdates::Client client(&network, "1.0.5");
        QTemporaryDir directory;
        INISettingsObject settings(directory.filePath("settings.cfg"));
        settings.registerSetting("LumenCheckUpdates", true);
        UpdatesPage page(&settings, &client, true);
        const auto* check = page.findChild<QPushButton*>("lumenCheckUpdates");
        auto* automatic = page.findChild<QCheckBox*>("lumenAutomaticUpdates");
        QVERIFY(check && automatic);
        QCOMPARE(check->text(), checkCaption);
        QVERIFY(automatic->isChecked());
        automatic->setChecked(false);
        QVERIFY(settings.get("LumenCheckUpdates").toBool());
        QVERIFY(page.apply());
        QVERIFY(!settings.get("LumenCheckUpdates").toBool());
        QCOMPARE(network.requests.size(), 0); // Opening settings performs no I/O.
        network.responses.enqueue({ json(release()) });
        client.check();
        QTRY_COMPARE(client.state(), LumenUpdates::Client::State::Available);
        QCOMPARE(page.findChild<QPlainTextEdit*>("lumenReleaseNotes")->toPlainText(), QString("<b>Plain release notes</b>"));
    }
};

QTEST_MAIN(LumenUpdatesTest)
#include "LumenUpdates_test.moc"
