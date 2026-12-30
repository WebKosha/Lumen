// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QAbstractItemModelTester>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include "translations/CatalogTranslator.h"
#include "translations/LumenTranslator.h"
#include "translations/TranslationsModel.h"
#include "settings/INISettingsObject.h"

class LumenTranslationsTest : public QObject {
    Q_OBJECT
   private slots:
    void initTestCase() { Q_INIT_RESOURCE(lumen); }
    void onlyThreeLanguagesIncludingOfflineAndOldIndexes()
    {
        QTemporaryDir directory;
        QFile oldIndex(directory.filePath("index_v2.json"));
        QVERIFY(oldIndex.open(QIODevice::WriteOnly));
        oldIndex.write(R"({"file_type":"MMC-TRANSLATION-INDEX","version":2,"languages":{"af":{},"de":{}}})");
        oldIndex.close();
        INISettingsObject settings(directory.filePath("settings.ini"));
        settings.registerSetting("Language", "af");
        settings.registerSetting("UseSystemLocale", false);
        TranslationsModel model(nullptr, &settings);
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(model.selectedLanguage(), QString("en_US"));
        QStringList actual;
        for (int i = 0; i < model.rowCount(); ++i)
            actual.append(model.data(model.index(i, 0), Qt::UserRole).toString());
        QCOMPARE(actual, CatalogTranslator::supportedLanguages());
        QVERIFY(oldIndex.open(QIODevice::ReadOnly));
        QVERIFY(oldIndex.readAll().contains("MMC-TRANSLATION-INDEX"));
        QVERIFY(model.selectLanguage("uk_UA"));
        QCOMPARE(model.selectedLanguage(), QString("uk"));
        QCOMPARE(QCoreApplication::translate("LumenSettingsPage", "Lumen settings"), QString::fromUtf8("Налаштування Lumen"));
        QVERIFY(model.selectLanguage("ru-RU"));
        QCOMPARE(model.selectedLanguage(), QString("ru"));
        QCOMPARE(QCoreApplication::translate("ProgressDialog", "Task progress"), QString::fromUtf8("Выполнение задачи"));
        QVERIFY(model.selectLanguage("de"));
        QCOMPARE(model.selectedLanguage(), QString("en_US"));
    }
    void everyCatalogEntryIsNonemptyAndPreservesArguments()
    {
        static const QRegularExpression placeholder("%L?\\d+|%n");
        auto arguments = [](const QString& value) {
            QStringList result;
            auto matches = placeholder.globalMatch(value);
            while (matches.hasNext())
                result.append(matches.next().captured());
            result.removeDuplicates();
            result.sort();
            return result;
        };
        for (const auto* language : { "ru", "uk" }) {
            QFile file(":/translations/catalog-" + QString(language) + ".json");
            QVERIFY(file.open(QIODevice::ReadOnly));
            const auto catalog = QJsonDocument::fromJson(file.readAll()).object();
            const auto entries = catalog.value("entries").toArray();
            QCOMPARE(entries.size(), 2463);
            for (const auto& value : entries) {
                const auto entry = value.toArray();
                for (const auto& form : entry[3].toArray()) {
                    QVERIFY2(!form.toString().isEmpty(), qPrintable(entry[1].toString()));
                    QCOMPARE(arguments(form.toString()), arguments(entry[1].toString()));
                }
            }
            CatalogTranslator translator(language);
            QVERIFY(translator.entryCount() > 2400);
        }
    }
    void ukrainianPluralsAndFailureMessagesAreComplete()
    {
        CatalogTranslator translator("uk");
        const auto* source = "%n search results";
        QCOMPARE(translator.translate("ExternalResourcesPage", source, nullptr, 1), QString::fromUtf8("%n результат пошуку"));
        QCOMPARE(translator.translate("ExternalResourcesPage", source, nullptr, 2), QString::fromUtf8("%n результати пошуку"));
        QCOMPARE(translator.translate("ExternalResourcesPage", source, nullptr, 5), QString::fromUtf8("%n результатів пошуку"));
        QCOMPARE(translator.translate("ExternalResourcesPage", source, nullptr, 11), QString::fromUtf8("%n результатів пошуку"));
        QCOMPARE(translator.translate("ExternalResourcesPage", source, nullptr, 21), QString::fromUtf8("%n результат пошуку"));
        QCOMPARE(translator.translate("LauncherPartLaunch", "Could not launch Minecraft: %1"), QString::fromUtf8("Не вдалося запустити Minecraft: %1"));
        const auto enabled = translator.translate("ModFolderModel", "%n mod(s) will be enabled\n", nullptr, 2);
        QVERIFY(enabled.contains("%n"));
        QVERIFY(enabled.endsWith('\n'));
        QCOMPARE(translator.translate("CustomLoginDialog", "Password"), QString::fromUtf8("Пароль"));
        QVERIFY(translator.translate("QObject", "unknown source text").isNull());
    }
    void skinEditorLabelsAreTranslated()
    {
        CatalogTranslator russian("ru"), ukrainian("uk");
        QCOMPARE(russian.translate("LocalSkinDialog", "Color"), QString::fromUtf8("Цвет"));
        QCOMPARE(russian.translate("LocalSkinDialog", "View"), QString::fromUtf8("Вид"));
        QCOMPARE(ukrainian.translate("LocalSkinDialog", "Color"), QString::fromUtf8("Колір"));
        QCOMPARE(ukrainian.translate("LocalSkinDialog", "View"), QString::fromUtf8("Вигляд"));
    }
};

QTEST_MAIN(LumenTranslationsTest)
#include "LumenTranslations_test.moc"
