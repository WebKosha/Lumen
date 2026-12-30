// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPushButton>
#include <QSet>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTemporaryDir>
#include "minecraft/GameOptions.h"
#include "archive/ArchiveWriter.h"
#include "ui/dialogs/MinecraftOptionsDialog.h"

class GameOptionsTest : public QObject {
    Q_OBJECT
    static QByteArray contents(const QString& path) { QFile file(path); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray(); }
    static bool write(const QString& path, const QByteArray& bytes) {
        QFile file(path); return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
    }
private slots:
    void catalogIsUniqueAndItsDefaultsAreValid()
    {
        QSet<QString> keys, sections;
        for (const auto& section : GameOptions::sections()) { QVERIFY(!sections.contains(section.id)); sections.insert(section.id); }
        for (const auto& option : GameOptions::catalog()) {
            QVERIFY(!keys.contains(option.key)); keys.insert(option.key);
            QVERIFY(sections.contains(option.section));
            const auto result = GameOptions::validateValue(option, option.initial);
            QVERIFY2(result, qPrintable(result ? QString() : result.error()));
        }
        QVERIFY(keys.size() > 100);
    }
    void sparseProfileRoundTripsAndRejectsUntrustedValues()
    {
        GameOptions::Profile profile;
        profile.values = { { "fov", "90" }, { "lang", "ru_ru" }, { "key_key.forward", "key.keyboard.r" } };
        const auto decoded = GameOptions::Profile::decode(profile.encode());
        QVERIFY(decoded); QCOMPARE(decoded->values, profile.values); QVERIFY(decoded->enabled);
        profile.values.insert("version", "999999"); QVERIFY(!profile.validate());
        profile.values.remove("version"); profile.values["fov"] = "NaN"; QVERIFY(!profile.validate());
        profile.values["fov"] = "90\ngamma:2"; QVERIFY(!profile.validate());
        profile.values["fov"] = "900"; QVERIFY(!profile.validate());
        profile.values["fov"] = "90"; profile.values["lang"] = "ru_ru\n"; QVERIFY(!profile.validate());
        QVERIFY(!GameOptions::Profile::decode("{}"));
        QVERIFY(!GameOptions::Profile::decode(QString(70000, ' ')));
        QVERIFY(!GameOptions::Profile::decode(R"({"schema":1,"enabled":true,"values":{"gamma":1}})"));
    }
    void updateIsAtomicSparseAndKeepsTheOriginalBackup()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("options.txt");
        const QByteArray original = "\xEF\xBB\xBF" "version:3465\r\nfov:0\r\nlang:en_us\r\nfov:1\r\nkey_mod.action:key.keyboard.c\r\ncustom:\xff\r\nresourcePacks:[\"file/Own.zip\"]\r\n";
        QVERIFY(write(path, original));
        GameOptions::Profile profile;
        profile.values = { { "fov", "90" }, { "lang", "ru_ru" } };
        const auto result = GameOptions::apply(profile, directory.path(), "1.20.1", 3465);
        QVERIFY(result && result->changed && result->languageManaged);
        const QByteArray expected = "\xEF\xBB\xBF" "version:3465\r\nfov:0.5\r\nlang:ru_ru\r\nkey_mod.action:key.keyboard.c\r\ncustom:\xff\r\nresourcePacks:[\"file/Own.zip\"]\r\n";
        QCOMPARE(contents(path), expected);
        QCOMPARE(contents(path + ".lumen-before-common.bak"), original);
        const auto mtime = QFileInfo(path).lastModified();
        const auto second = GameOptions::apply(profile, directory.path(), "1.20.1", 3465);
        QVERIFY(second && !second->changed); QCOMPARE(QFileInfo(path).lastModified(), mtime);
        profile.values["fov"] = "100";
        QVERIFY(GameOptions::apply(profile, directory.path(), "1.20.1", 3465));
        QCOMPARE(contents(path + ".lumen-before-common.bak"), original);
    }
    void convertsAcrossReleaseFormats_data()
    {
        QTest::addColumn<QString>("version"); QTest::addColumn<int>("data"); QTest::addColumn<QByteArray>("graphics");
        QTest::addColumn<QByteArray>("key"); QTest::addColumn<QByteArray>("language"); QTest::addColumn<QByteArray>("lighting");
        QTest::newRow("legacy-forge") << "1.7.10" << 0 << QByteArray("fancyGraphics:true") << QByteArray("key_key.forward:17") << QByteArray("lang:ru_RU") << QByteArray("ao:2");
        QTest::newRow("legacy-controls") << "1.12.2" << 1343 << QByteArray("fancyGraphics:true") << QByteArray("key_key.forward:17") << QByteArray("lang:ru_ru") << QByteArray("ao:2");
        QTest::newRow("fabric-1-16") << "1.16.5" << 2586 << QByteArray("graphicsMode:1") << QByteArray("key_key.forward:key.keyboard.w") << QByteArray("lang:ru_ru") << QByteArray("ao:2");
        QTest::newRow("modern") << "1.20.1" << 3465 << QByteArray("graphicsMode:1") << QByteArray("key_key.forward:key.keyboard.w") << QByteArray("lang:ru_ru") << QByteArray("ao:true");
        QTest::newRow("new-presets") << "1.21.11" << 4671 << QByteArray("graphicsPreset:\"fancy\"") << QByteArray("key_key.forward:key.keyboard.w") << QByteArray("lang:ru_ru") << QByteArray("ao:true");
        QTest::newRow("calendar-version") << "26.4.1" << 5000 << QByteArray("graphicsPreset:\"fancy\"") << QByteArray("key_key.forward:key.keyboard.w") << QByteArray("lang:ru_ru") << QByteArray("ao:true");
    }
    void convertsAcrossReleaseFormats()
    {
        QFETCH(QString, version); QFETCH(int, data); QFETCH(QByteArray, graphics); QFETCH(QByteArray, key);
        QFETCH(QByteArray, language); QFETCH(QByteArray, lighting);
        QTemporaryDir directory;
        GameOptions::Profile profile;
        profile.values = { { "graphicsMode", "1" }, { "ao", "true" }, { "key_key.forward", "key.keyboard.w" }, { "lang", "ru_ru" }, { "simulationDistance", "8" } };
        const auto result = GameOptions::apply(profile, directory.path(), version, data);
        QVERIFY2(result, qPrintable(result ? QString() : result.error()));
        const auto bytes = contents(directory.filePath("options.txt"));
        QVERIFY(bytes.contains(graphics)); QVERIFY(bytes.contains(key)); QVERIFY(bytes.contains(language)); QVERIFY(bytes.contains(lighting));
        QCOMPARE(bytes.contains("simulationDistance:"), version == "1.20.1" || version == "1.21.11" || version == "26.4.1");
        if (data > 0) QVERIFY(bytes.contains("version:" + QByteArray::number(data)));
    }
    void disabledEmptyUnknownAndOldFormatsLeaveFilesAlone()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("options.txt");
        QVERIFY(write(path, "version:1343\nkey_key.forward:17\n"));
        const auto before = contents(path);
        GameOptions::Profile profile;
        profile.values["gamma"] = "1";
        profile.enabled = false; QVERIFY(GameOptions::apply(profile, directory.path(), "1.20.1", 3465));
        profile.enabled = true;
        const auto unknown = GameOptions::apply(profile, directory.path(), "25w14a");
        QVERIFY(unknown && !unknown->changed && unknown->skipped.contains("gamma"));
        QVERIFY(!GameOptions::apply(profile, directory.path(), "1.20.1", 3465));
        QCOMPARE(contents(path), before);
        QVERIFY(!QFileInfo::exists(path + ".lumen-before-common.bak"));
    }
    void onlyExistingResourcePacksAreActivated()
    {
        QTemporaryDir directory;
        QVERIFY(QDir(directory.path()).mkdir("resourcepacks"));
        QVERIFY(write(directory.filePath("resourcepacks/Present.zip"), "fixture"));
        GameOptions::Profile profile;
        profile.values["resourcePacks"] = R"(["Present.zip","Absent.zip"])";
        const auto result = GameOptions::apply(profile, directory.path(), "1.20.1", 3465);
        QVERIFY(result && result->skipped.contains("resourcePacks/Absent.zip"));
        QVERIFY(contents(directory.filePath("options.txt")).contains("resourcePacks:[\"file/Present.zip\"]"));
        QTemporaryDir legacy;
        QVERIFY(QDir(legacy.path()).mkdir("resourcepacks"));
        QVERIFY(write(legacy.filePath("resourcepacks/Present.zip"), "fixture"));
        QVERIFY(GameOptions::apply(profile, legacy.path(), "1.12.2", 1343));
        QVERIFY(contents(legacy.filePath("options.txt")).contains("resourcePacks:[\"Present.zip\"]"));
        profile.values["resourcePacks"] = R"(["../Outside.zip"])"; QVERIFY(!profile.validate());
    }
    void malformedFilesAreNotOverwritten()
    {
        QTemporaryDir directory;
        GameOptions::Profile profile; profile.values["fov"] = "95";
        const auto path = directory.filePath("options.txt");
        QVERIFY(write(path, QByteArray("\xff\xfe\0\0", 4)));
        QVERIFY(!GameOptions::apply(profile, directory.path(), "1.20.1", 3465));
        QCOMPARE(contents(path), QByteArray("\xff\xfe\0\0", 4));
        QVERIFY(write(path, QByteArray(4 * 1024 * 1024 + 1, 'x')));
        QVERIFY(!GameOptions::apply(profile, directory.path(), "1.20.1", 3465));
        QCOMPARE(QFileInfo(path).size(), qint64(4 * 1024 * 1024 + 1));
    }
    void dataVersionIsReadFromTheActualBoundedJarEntry()
    {
        QTemporaryDir directory;
        const auto jar = directory.filePath("client.jar");
        MMCZip::ArchiveWriter zip(jar);
        QVERIFY(zip.open());
        QVERIFY(zip.addFile(QString("version.json"), QByteArray(R"({"id":"1.21.1","world_version":3955})")));
        QVERIFY(zip.close());
        QCOMPARE(GameOptions::dataVersionFromJar(jar), 3955);
        const auto large = directory.filePath("oversized.jar");
        MMCZip::ArchiveWriter oversized(large);
        QVERIFY(oversized.open());
        QVERIFY(oversized.addFile(QString("version.json"), QByteArray(65537, 'x')));
        QVERIFY(oversized.close());
        QCOMPARE(GameOptions::dataVersionFromJar(large), 0);
        QCOMPARE(GameOptions::dataVersionFromJar(directory.filePath("missing.jar")), 0);
        const auto actualJar = qEnvironmentVariable("LUMEN_TEST_CLIENT_JAR");
        if (!actualJar.isEmpty()) QCOMPARE(GameOptions::dataVersionFromJar(actualJar), qEnvironmentVariableIntValue("LUMEN_TEST_CLIENT_DATA_VERSION"));
    }
    void menuHasEverySectionAndEditingDoesNotTouchDisk()
    {
        GameOptions::Profile profile;
        MinecraftOptionsDialog dialog(profile);
        QCOMPARE(dialog.profile().values.size(), 0);
        QVERIFY(!dialog.findChild<QCheckBox*>("manage_fov")->text().isEmpty());
        auto* stack = dialog.findChild<QStackedWidget*>("minecraftOptionsSections"); QVERIFY(stack);
        for (const auto& section : GameOptions::sections()) {
            auto* button = dialog.findChild<QPushButton*>("minecraftSection_" + section.id); QVERIFY(button);
            button->click(); QCOMPARE(stack->currentWidget()->objectName(), "minecraftPage_" + section.id);
            dialog.findChild<QPushButton*>("minecraftBack_" + section.id)->click(); QCOMPARE(stack->currentIndex(), 0);
        }
        dialog.findChild<QSpinBox*>("option_fov")->setValue(95);
        dialog.findChild<QSlider*>("option_soundCategory_master")->setValue(65);
        QCOMPARE(dialog.profile().values.size(), 2);
        QCOMPARE(dialog.profile().values.value("fov"), QString("95"));
        QCOMPARE(dialog.profile().values.value("soundCategory_master"), QString("0.65"));
        dialog.findChild<QPushButton*>("clear_key_key.forward")->click();
        QCOMPARE(dialog.profile().values.value("key_key.forward"), QString("key.keyboard.unknown"));
        dialog.findChild<QCheckBox*>("manage_fov")->setChecked(false);
        QVERIFY(!dialog.profile().values.contains("fov"));
        dialog.reject(); QVERIFY(profile.values.isEmpty());
    }
    void keyCaptureAcceptsKeyboardMouseAndEscapeWithoutClosingTheDialog()
    {
        MinecraftOptionsDialog dialog({});
        auto* stack = dialog.findChild<QStackedWidget*>("minecraftOptionsSections");
        dialog.findChild<QPushButton*>("minecraftSection_controls")->click();
        auto* binding = dialog.findChild<QPushButton*>("option_key_key.forward");
        QVERIFY(binding); QVERIFY(stack);
        binding->click(); QTest::keyClick(binding, Qt::Key_R);
        QCOMPARE(dialog.profile().values.value("key_key.forward"), QString("key.keyboard.r"));
        binding->click(); QTest::keyClick(binding, Qt::Key_Tab);
        QCOMPARE(dialog.profile().values.value("key_key.forward"), QString("key.keyboard.tab"));
        binding->click(); QTest::keyClick(binding, Qt::Key_Escape);
        QCOMPARE(dialog.profile().values.value("key_key.forward"), QString("key.keyboard.tab"));
        QCOMPARE(stack->currentWidget()->objectName(), QString("minecraftPage_controls"));
        binding->click(); QTest::mouseClick(binding, Qt::RightButton);
        QCOMPARE(dialog.profile().values.value("key_key.forward"), QString("key.mouse.right"));
    }
};
QTEST_MAIN(GameOptionsTest)
#include "GameOptions_test.moc"
