// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QImage>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QScopeGuard>
#include "BuildConfig.h"
#include "meta/BaseEntity.h"
#include "meta/LumenMetadata.h"
#include "translations/LumenTranslator.h"
#include "translations/CatalogTranslator.h"

class ExampleTranslator final : public QTranslator {
   public:
    bool isEmpty() const override { return false; }
    QString translate(const char*, const char* source, const char*, int) const override
    {
        if (QByteArray(source) == "Lumen missing")
            return {};
        return QString::fromUtf8(source);
    }
};

class LumenBrandingTest : public QObject {
    Q_OBJECT
   private slots:
    void initTestCase() { Q_INIT_RESOURCE(lumen); }
    void identity()
    {
        QCOMPARE(BuildConfig.LAUNCHER_NAME, QString("Lumen"));
        QCOMPARE(BuildConfig.LAUNCHER_DISPLAYNAME, QString("Lumen"));
        QCOMPARE(BuildConfig.LAUNCHER_APP_BINARY_NAME, QString("lumen"));
        QCOMPARE(BuildConfig.LAUNCHER_CONFIGFILE, QString("lumen.cfg"));
        QCOMPARE(BuildConfig.LAUNCHER_ENVNAME, QString("LUMEN"));
        QVERIFY(BuildConfig.USER_AGENT.startsWith("Lumen/"));
        QVERIFY(!BuildConfig.META_URL.contains("freesm", Qt::CaseInsensitive));
    }
    void noInheritedServices()
    {
        for (const auto& value : { BuildConfig.TELEGRAM_URL, BuildConfig.DISCORD_URL,
                                  BuildConfig.SUBREDDIT_URL, BuildConfig.BUG_TRACKER_URL, BuildConfig.LOGIN_CALLBACK_URL })
            QVERIFY2(value.isEmpty(), qPrintable(value));
        QVERIFY(BuildConfig.ELYBY_CLIENT_ID != "freesmlauncher");
    }
    void userLogoIsEmbedded()
    {
        const QImage logo(":/branding/lumen.png");
        QVERIFY(!logo.isNull());
        QVERIFY(logo.hasAlphaChannel());
        QCOMPARE(logo.size(), QSize(1024, 1024));
        QCOMPARE(qAlpha(logo.pixel(0, 0)), 0);
    }
    void bundledMetadataUsesNoOldService()
    {
        QNetworkAccessManager network;
        for (const auto* uid : { "moe.yushi.authlibinjector", "org.unmojang.loki" }) {
            const auto file = QString::fromLatin1(uid) + "/index.json";
            const auto url = LumenMetadata::bundledUrl(file);
            QCOMPARE(url.scheme(), QString("qrc"));
            auto* reply = network.get(QNetworkRequest(url));
            QSignalSpy done(reply, &QNetworkReply::finished);
            QVERIFY(reply->isFinished() || done.wait(5000));
            QCOMPARE(reply->error(), QNetworkReply::NoError);
            const auto index = QJsonDocument::fromJson(reply->readAll()).object();
            delete reply;
            QCOMPARE(index.value("uid").toString(), QString::fromLatin1(uid));
            const auto version = index.value("versions").toArray().first().toObject();
            QFile descriptor(":/lumen-meta/" + QString::fromLatin1(uid) + "/" + version.value("version").toString() + ".json");
            QVERIFY(descriptor.open(QIODevice::ReadOnly));
            const auto bytes = descriptor.readAll();
            QCOMPARE(QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()),
                     version.value("sha256").toString());
            QVERIFY(!bytes.contains("freesm"));
            const auto artifact = QJsonDocument::fromJson(bytes).object().value("+agents").toArray().first().toObject()
                                      .value("downloads").toObject().value("artifact").toObject();
            QCOMPARE(QUrl(artifact.value("url").toString()).host(), QString("github.com"));
            QCOMPARE(artifact.value("sha1").toString().size(), qsizetype(40));
            QVERIFY(artifact.value("size").toInt() > 0);
        }
        QVERIFY(LumenMetadata::bundledUrl("../secret").isEmpty());
        QVERIFY(LumenMetadata::bundledUrl("net.minecraft/index.json").isEmpty());
    }
    void bundledMetadataIgnoresInheritedCache()
    {
        class BundledEntity final : public Meta::BaseEntity {
           public:
            QString localFilename() const override { return "moe.yushi.authlibinjector/index.json"; }
            QUrl url() const override { return LumenMetadata::bundledUrl(localFilename()); }
            Result<> parse(const QJsonObject& object) override
            {
                value = object;
                return {};
            }
            QJsonObject value;
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto original = QDir::currentPath();
        const auto restore = qScopeGuard([original] { QDir::setCurrent(original); });
        QVERIFY(QDir::setCurrent(directory.path()));
        QVERIFY(QDir().mkpath("meta/moe.yushi.authlibinjector"));
        QFile oldCache("meta/moe.yushi.authlibinjector/index.json");
        QVERIFY(oldCache.open(QIODevice::WriteOnly));
        const QByteArray oldBytes = "{\"uid\":\"old-distribution-cache\"}";
        QCOMPARE(oldCache.write(oldBytes), oldBytes.size());
        oldCache.close();
        BundledEntity entity;
        entity.setSha256(QString(64, 'a'));
        auto task = entity.loadTask(Net::Mode::Online, true);
        QSignalSpy success(task.get(), &Task::succeeded);
        QSignalSpy failure(task.get(), &Task::failed);
        task->start();
        QCOMPARE(success.count(), 1);
        QCOMPARE(failure.count(), 0);
        QVERIFY(entity.isLoaded());
        QCOMPARE(entity.value.value("uid").toString(), QString("moe.yushi.authlibinjector"));
        QVERIFY(oldCache.open(QIODevice::ReadOnly));
        QCOMPARE(oldCache.readAll(), oldBytes);
    }
    void translationsUseOnlyLumen()
    {
        LumenTranslator translator(std::make_unique<ExampleTranslator>());
        QVERIFY(!translator.isEmpty());
        QCOMPARE(translator.translate("MainWindow", "Freesm Launcher / Prism Launcher / Freesm Dark"),
                 QString("Lumen / Lumen / Lumen Dark"));
        QCOMPARE(translator.translate("MainWindow", "Use %1 in Freesm Launcher"), QString("Use %1 in Lumen"));
        QCOMPARE(translator.translate("MainWindow", "Lumen missing"), QString("Lumen missing"));
    }
    void translationsPreserveAttributionAndLinks()
    {
        LumenTranslator translator(std::make_unique<ExampleTranslator>());
        QCOMPARE(translator.translate("AboutDialog", "Freesm Launcher Developers"), QString("Freesm Launcher Developers"));
        QCOMPARE(translator.translate("Other", "https://freesmlauncher.org"), QString("https://freesmlauncher.org"));
    }
    void sharedMicrosoftRegistrationNameSurvivesTranslation()
    {
        for (const auto* language : { "en_US", "ru", "uk" }) {
            LumenTranslator translator(std::make_unique<CatalogTranslator>(QString::fromLatin1(language)));
            const auto notice = translator.translate("MSALoginDialog",
                "Microsoft sign-in uses %1's application registration. The consent page may show %1, not Lumen.")
                .arg(QStringLiteral("Prism Launcher"));
            QCOMPARE(notice.count(QStringLiteral("Prism Launcher")), 2);
            QVERIFY(!notice.contains(QStringLiteral("%1")));
        }
    }
};

QTEST_GUILESS_MAIN(LumenBrandingTest)
#include "LumenBranding_test.moc"
