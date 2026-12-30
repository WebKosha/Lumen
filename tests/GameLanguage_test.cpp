// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QFile>
#include <QTemporaryDir>
#include "minecraft/GameLanguage.h"

class GameLanguageTest : public QObject {
    Q_OBJECT
   private slots:
    void localeCodes_data()
    {
        QTest::addColumn<QString>("language"); QTest::addColumn<QString>("version"); QTest::addColumn<QString>("expected");
        QTest::newRow("ru-modern") << "ru_RU" << "1.21.11" << "ru_ru";
        QTest::newRow("ru-short") << "ru" << "26.4.1" << "ru_ru";
        QTest::newRow("ru-legacy") << "ru_RU" << "1.10.2" << "ru_RU";
        QTest::newRow("ru-new-format") << "ru" << "1.11" << "ru_ru";
        QTest::newRow("legacy-snapshot") << "en_US" << "15w32a" << "en_US";
        QTest::newRow("modern-snapshot") << "en_GB" << "24w14a" << "en_gb";
        QTest::newRow("portuguese") << "pt_BR" << "1.20.1" << "pt_br";
        QTest::newRow("traditional-chinese") << "zh_TW" << "1.20.1" << "zh_tw";
    }
    void localeCodes()
    {
        QFETCH(QString, language); QFETCH(QString, version); QFETCH(QString, expected);
        QCOMPARE(GameLanguage::codeFor(language, version), expected);
    }
    void atomicUpdatePreservesEveryOtherByte()
    {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path = dir.filePath("options.txt");
        const QByteArray before = "\xEF\xBB\xBF" "fov:0.5\r\nlang:en_us\r\nresourcePacks:[\"custom.zip\"]\r\n# custom:\xff\r\n";
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly)); QCOMPARE(file.write(before), before.size()); file.close();
        QString error; QVERIFY2(GameLanguage::synchronize(path, "ru_ru", &error), qPrintable(error));
        QVERIFY(file.open(QIODevice::ReadOnly)); const auto after = file.readAll(); file.close();
        auto expected = before; expected.replace("lang:en_us", "lang:ru_ru"); QCOMPARE(after, expected);
        const auto modified = QFileInfo(path).lastModified();
        QVERIFY(GameLanguage::synchronize(path, "ru_ru", &error)); QCOMPARE(QFileInfo(path).lastModified(), modified);
    }
    void createsOptionsAndRejectsInjection()
    {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const auto path = dir.filePath("options.txt");
        QVERIFY(GameLanguage::synchronize(path, "ru_ru"));
        QFile file(path); QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), QByteArray("lang:ru_ru\n")); file.close();
        QVERIFY(!GameLanguage::synchronize(path, "ru_ru\nfov:900"));
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), QByteArray("lang:ru_ru\n"));
    }
    void collapsesDuplicateLanguageKeysOnly()
    {
        QTemporaryDir dir; QVERIFY(dir.isValid()); const auto path = dir.filePath("options.txt");
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("lang:en_us\nfov:1\nlang:de_de\n"); file.close();
        QVERIFY(GameLanguage::synchronize(path, "ru_ru"));
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), QByteArray("lang:ru_ru\nfov:1\n"));
    }
};

QTEST_GUILESS_MAIN(GameLanguageTest)
#include "GameLanguage_test.moc"
