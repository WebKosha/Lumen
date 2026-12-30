// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include "HardwareInfo.h"
#include "java/JavaPerformance.h"
#include "launch/LaunchTask.h"
#include "minecraft/launch/LauncherPartLaunch.h"
#include "settings/INISettingsObject.h"

namespace {
// Exercise the real launch and log pipeline with a tiny Java program. No game
// download, account, profile, inherited Java options or large allocation needed.
class HeapProbeInstance : public MinecraftInstance {
   public:
    using MinecraftInstance::MinecraftInstance;
    void loadSpecificSettings() override {}  // The fixture registers its own memory and JVM settings.
    QStringList extraArguments(AuthSessionPtr) override { return {}; }
    QSet<QString> traits() const override { return {}; }
    QProcessEnvironment createLaunchEnvironment() override
    {
        auto env = QProcessEnvironment::systemEnvironment();
        for (const auto* name : { "JAVA_TOOL_OPTIONS", "_JAVA_OPTIONS", "JDK_JAVA_OPTIONS" }) env.remove(name);
        return env;
    }
    void useSmallTestHeap()
    {
        memoryLimits(true);
        m_automaticMemory = JavaPerformance::MemoryLimits{ 16, 32, 64 };
    }
};

class HeapProbeLaunch : public LauncherPartLaunch {
   public:
    using LauncherPartLaunch::LauncherPartLaunch;
    void executeTask() override
    {
        auto* instance = m_parent->instance();
        setWorkingDirectory(instance->instanceRoot());
        auto args = instance->javaArguments(nullptr);
        args << "-XX:+UseSerialGC" << "HeapProbe.java";
        launchProcess(qEnvironmentVariable("LUMEN_TEST_JAVA"), args);
    }
};
}  // namespace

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
        QTest::newRow("modern-vanilla-16g") << quint64(16384) << quint64(12000) << 0 << true << true << 8192;
        QTest::newRow("legacy-vanilla") << quint64(8192) << quint64(6000) << 0 << false << true << 4096;
        QTest::newRow("large-pack") << quint64(32768) << quint64(24000) << 600 << true << true << 16384;
        QTest::newRow("half-of-physical-ram") << quint64(16253) << quint64(5000) << 20 << true << true << 8126;
        QTest::newRow("preflight-raise") << quint64(8192) << quint64(7500) << 300 << true << true << 6144;
        QTest::newRow("native-reserve") << quint64(8192) << quint64(6656) << 300 << true << true << 5632;
        QTest::newRow("no-free-ram-reading") << quint64(8192) << quint64(0) << 600 << true << true << 4096;
        QTest::newRow("reserve-os") << quint64(4096) << quint64(3000) << 400 << true << true << 2048;
        QTest::newRow("other-apps") << quint64(16384) << quint64(2048) << 400 << true << true << 8192;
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
        QVERIFY(memory.minimum <= memory.maximum);
    }
    void explicitRecommendationAndSuccessfulRetryUseTheSameBounds()
    {
        QCOMPARE(JavaPerformance::recommendMemory(16384, 15360, 0, true, true, 9216).maximum, 9216);
        QCOMPARE(JavaPerformance::recommendMemory(16384, 15360, 0, true, true, 55000).maximum, 12288);
        QCOMPARE(JavaPerformance::recommendMemory(16384, 8192, 0, true, true, 11000).maximum, 8192);
        QCOMPARE(JavaPerformance::recommendMemory(16384, 15360, 0, true, false, 11000).maximum, 1536);
        QCOMPARE(JavaPerformance::recommendMemory(16384, 15360, 0, true, true, -1).maximum, 8192);
    }
    void freshHeapErrorRequiredForEachRetry()
    {
        JavaPerformance::StartupHeap startup;
        QVERIFY(!startup.retried());
        QCOMPARE(startup.nextMaximum(8192, 16384, 15360, 3000), 0);
        startup.observe("Caused by: java.lang.OutOfMemoryError: Java heap space");
        QCOMPARE(startup.nextMaximum(8192, 16384, 15360, 3000), 10240);
        QVERIFY(startup.retried());
        QCOMPARE(startup.nextMaximum(10240, 16384, 15360, 6000), 0);
        startup.observe("Exception in thread \"main\" java.lang.OutOfMemoryError: GC overhead limit exceeded");
        QCOMPARE(startup.nextMaximum(10240, 16384, 12544, 6000), 11520);
        startup.observe("java.lang.OutOfMemoryError: Java heap space");
        QCOMPARE(startup.nextMaximum(11520, 16384, 15360, 9000), 0);
    }
    void noGrowthWithoutHeadroomOrAfterStartup()
    {
        JavaPerformance::StartupHeap startup;
        startup.observe("java.lang.OutOfMemoryError: Java heap space");
        QCOMPARE(startup.nextMaximum(4096, 8192, 0, 1000), 0);
        QCOMPARE(startup.nextMaximum(4096, 8192, 5000, 1000), 0);
        QCOMPARE(startup.nextMaximum(4096, 0, 8000, 1000), 0);
        QCOMPARE(startup.nextMaximum(4096, 8192, 8000, 600001), 0);
        QCOMPARE(startup.nextMaximum(6144, 8192, 8000, 1000), 0);
        QVERIFY(!startup.retried());
    }
    void unrelatedErrorsAndGameplayNeverRestart()
    {
        for (const auto* line : { "java.lang.OutOfMemoryError: Metaspace", "java.lang.OutOfMemoryError: Direct buffer memory",
                                 "java.lang.OutOfMemoryError: unable to create native thread", "Native memory allocation (malloc) failed",
                                 "Could not reserve enough space for object heap", "os::commit_memory failed",
                                 "[CHAT] hello", "Starting integrated minecraft server version 1.21", "Connecting to localhost, 25565",
                                 "[Render thread/INFO]: Created: 512x512x0 minecraft:textures/atlas/gui.png-atlas" }) {
            JavaPerformance::StartupHeap startup;
            startup.observe(line);
            startup.observe("java.lang.OutOfMemoryError: Java heap space");
            QCOMPARE(startup.nextMaximum(4096, 8192, 8000, 1000), 0);
        }
        JavaPerformance::StartupHeap startup;
        startup.observe("java.lang.IllegalStateException: wrong mod version");
        startup.observe("A previous crash reported low memory");
        QCOMPARE(startup.nextMaximum(4096, 8192, 8000, 1000), 0);
    }
    void realJavaHeapFailureAndSecondProcess()
    {
        const auto java = qEnvironmentVariable("LUMEN_TEST_JAVA");
        if (java.isEmpty()) QSKIP("Set LUMEN_TEST_JAVA to a JDK 17+ java executable to run the JVM integration test");
        if (HardwareInfo::availableRamMiB() < 2048 || HardwareInfo::totalRamMiB() < 4096)
            QSKIP("Insufficient free memory for a safe Java retry test");
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        QFile source(temp.filePath("HeapProbe.java"));
        QVERIFY(source.open(QIODevice::WriteOnly));
        source.write(R"(class HeapProbe {
          public static void main(String[] args) throws Exception {
            if (!"launch".equals(new java.io.BufferedReader(new java.io.InputStreamReader(System.in)).readLine())) System.exit(2);
            System.out.println("test JVM started");
            byte[] bytes = new byte[64*1024*1024];
            System.out.println(bytes.length);
          }
        })");
        source.close();
        INISettingsObject global(temp.filePath("global.ini"));
        for (const auto* key : { "ShowGameTime", "RecordGameTime", "PreLoadCommand", "PreLaunchCommand", "WrapperCommand",
                                 "PostExitCommand", "ShowConsole", "AutoCloseConsole", "ShowConsoleOnError", "LogPrePostOutput",
                                 "ConsoleOverflowStop", "EnableDiscordRichPresence" }) global.registerSetting(key, QString());
        global.registerSetting("ConsoleMaxLines", 500);
        auto config = std::make_unique<INISettingsObject>(temp.filePath("instance.cfg"));
        config->registerSetting("UseLatestMinecraftVersion", false);
        config->registerSetting("AutomaticMemory", true);
        config->registerSetting("AutomaticHeapHint", QString());
        config->registerSetting("PackRecommendedMemory", 0);
        config->registerSetting("JavaArchitecture", "64");
        config->registerSetting("JavaVersion", "17");
        config->registerSetting("GarbageCollectorPreset", "Automatic");
        config->registerSetting("MinMemAlloc", 640);
        config->registerSetting("MaxMemAlloc", 3456);
        HeapProbeInstance instance(&global, std::move(config), temp.path());
        const int baseline = JavaPerformance::defaultHeapMiB(HardwareInfo::totalRamMiB());
        QVERIFY(instance.javaArguments(nullptr).contains(QString("-Xmx%1m").arg(baseline)));
        instance.settings()->set("JavaArchitecture", "32");
        QVERIFY(instance.javaArguments(nullptr).contains("-Xmx1536m"));
        instance.settings()->set("JavaArchitecture", "64");
        instance.useSmallTestHeap();
        auto task = LaunchTask::create(&instance);
        task->appendStep(makeShared<HeapProbeLaunch>(task.get()));
        connect(task.get(), &LaunchTask::readyForLaunch, task.get(), &LaunchTask::proceed);
        task->start();
        QTRY_VERIFY_WITH_TIMEOUT(task->isFinished(), 30000);
        const auto output = task->getLogModel()->toPlainText();
        QVERIFY2(task->wasSuccessful(), qPrintable(output));
        QCOMPARE(output.count("test JVM started"), 2);
        QVERIFY(output.contains("java.lang.OutOfMemoryError: Java heap space"));
        QVERIFY(output.contains("67108864"));
        QCOMPARE(task->pid(), -1);
        QCOMPARE(instance.memoryLimits().maximum, 544);
        const auto hint = instance.settings()->get("AutomaticHeapHint").toString();
        QVERIFY(hint.endsWith(":544"));
        instance.settings()->set("AutomaticMemory", false);
        const auto manual = instance.javaArguments(nullptr);
        QVERIFY(manual.contains("-Xms640m") && manual.contains("-Xmx3456m"));
        instance.settings()->set("MinMemAlloc", 16);
        instance.settings()->set("MaxMemAlloc", 32);
        auto manualTask = LaunchTask::create(&instance);
        manualTask->appendStep(makeShared<HeapProbeLaunch>(manualTask.get()));
        connect(manualTask.get(), &LaunchTask::readyForLaunch, manualTask.get(), &LaunchTask::proceed);
        manualTask->start();
        QTRY_VERIFY_WITH_TIMEOUT(manualTask->isFinished(), 30000);
        const auto manualLog = manualTask->getLogModel()->toPlainText();
        QVERIFY(!manualTask->wasSuccessful());
        QVERIFY(manualLog.contains("java.lang.OutOfMemoryError: Java heap space"));
        QCOMPARE(manualLog.count("test JVM started"), 1);
        QCOMPARE(instance.settings()->get("AutomaticHeapHint").toString(), hint);
        instance.settings()->set("AutomaticMemory", true);
        instance.settings()->set("AutomaticHeapHint", hint.section(':', 0, 0) + ":99999");
        QCOMPARE(instance.memoryLimits(true).recommended, 99999);
        QVERIFY(QDir().mkpath(instance.modsRoot()));
        QFile mod(QDir(instance.modsRoot()).filePath("different-pack.jar"));
        QVERIFY(mod.open(QIODevice::WriteOnly));
        mod.close();
        QCOMPARE(instance.memoryLimits(true).recommended, 3072);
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
