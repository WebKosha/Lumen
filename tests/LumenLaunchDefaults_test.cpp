// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include "java/JavaPerformance.h"

class LumenLaunchDefaultsTest : public QObject {
    Q_OBJECT
   private slots:
    void automaticUsesVendorDefaults_data()
    {
        QTest::addColumn<QString>("version");
        for (const auto* version : { "1.7.0_80", "1.8.0_20", "11.0.25", "17.0.13", "21.0.5", "25", "26-ea" })
            QTest::newRow(version) << QString(version);
    }
    void automaticUsesVendorDefaults()
    {
        QFETCH(QString, version);
        const auto preset = JavaPerformance::GarbageCollectorPreset::Automatic;
        QVERIFY(JavaPerformance::getCompletePerformanceArgs(JavaVersion(version), true, preset).isEmpty());
        QCOMPARE(JavaPerformance::presetFromString(JavaPerformance::presetToString(preset)), preset);
    }
    void memoryBudgets_data()
    {
        QTest::addColumn<quint64>("total"); QTest::addColumn<quint64>("available");
        QTest::addColumn<int>("mods"); QTest::addColumn<bool>("modern"); QTest::addColumn<bool>("wide");
        QTest::addColumn<int>("expected");
        QTest::newRow("modern-vanilla-16g") << quint64(16384) << quint64(12000) << 0 << true << true << 2048;
        QTest::newRow("legacy-vanilla") << quint64(8192) << quint64(6000) << 0 << false << true << 1024;
        QTest::newRow("large-pack") << quint64(32768) << quint64(24000) << 600 << true << true << 8192;
        QTest::newRow("reserve-os") << quint64(4096) << quint64(3000) << 400 << true << true << 2048;
        QTest::newRow("other-apps") << quint64(16384) << quint64(2048) << 400 << true << true << 1536;
        QTest::newRow("32bit") << quint64(32768) << quint64(24000) << 600 << true << false << 1536;
        QTest::newRow("unknown-hardware") << quint64(0) << quint64(0) << 600 << true << true << 2048;
    }
    void memoryBudgets()
    {
        QFETCH(quint64, total); QFETCH(quint64, available); QFETCH(int, mods);
        QFETCH(bool, modern); QFETCH(bool, wide); QFETCH(int, expected);
        const auto memory = JavaPerformance::recommendMemory(total, available, mods, modern, wide);
        QCOMPARE(memory.minimum, 512);
        QCOMPARE(memory.maximum, expected);
        QVERIFY(memory.recommended >= memory.maximum);
    }
    void customCollectorsAreNotMixedWithPresets()
    {
        QVERIFY(JavaPerformance::hasCustomCollector({ "-XX:+UseZGC" }));
        QVERIFY(JavaPerformance::hasCustomCollector({ "-XX:+UseG1GC" }));
        QVERIFY(JavaPerformance::hasCustomCollector({ "-Xgcpolicy:gencon" }));
        QVERIFY(JavaPerformance::hasCustomCollector({ "-XX:-UseParallelGC" }));
        QVERIFY(!JavaPerformance::hasCustomCollector({ "-Xmx2G", "-Dexample=UseZGC" }));
    }
};

QTEST_GUILESS_MAIN(LumenLaunchDefaultsTest)
#include "LumenLaunchDefaults_test.moc"
