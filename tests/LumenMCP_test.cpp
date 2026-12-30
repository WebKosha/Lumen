// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QDir>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QScrollArea>
#include <QStyle>
#include <QStyleOptionComboBox>
#include <QTemporaryDir>
#include <QTimer>
#include <functional>
#include "mcp/AccessPolicy.h"
#include "mcp/OpenCodeIntegration.h"
#include "settings/INISettingsObject.h"
#include "translations/CatalogTranslator.h"
#include "translations/LumenTranslator.h"
#include "ui/dialogs/MCPApprovalDialog.h"
#include "ui/pages/global/LumenSettingsPage.h"
#include "ui/pages/global/MCPSettingsPage.h"
#include "ui/pages/global/MCPPage.h"
#include "ui/widgets/PageContainer.h"
#include <QListView>
#include "ui/themes/LumenTheme.h"
#if defined(Q_OS_WIN) && !defined(Q_MOC_RUN)
#include <qt_windows.h>
#include <aclapi.h>
#endif

class LumenMCPTest : public QObject {
    Q_OBJECT
   private:
    static MCP::ApprovalRequest example()
    {
        return { MCP::Capability::LauncherSettings, "Test Agent", {}, { { "Maximum memory", "4096 MiB", "6144 MiB" } }, {} };
    }
    static void answerNextDialog(const std::function<void(MCPApprovalDialog*)>& answer)
    {
        QTimer::singleShot(0, qApp, [answer] {
            auto* dialog = qobject_cast<MCPApprovalDialog*>(QApplication::activeModalWidget());
            if (dialog)
                answer(dialog);
        });
    }

   private slots:
    void initTestCase() { Q_INIT_RESOURCE(lumen); }
    void allCapabilitiesDefaultToDeniedAndTheServerIsOff()
    {
        QTemporaryDir dir;
        INISettingsObject settings(dir.filePath("settings.cfg"));
        MCP::registerSettings(&settings);
        const auto policy = MCP::AccessPolicy::read(&settings);
        QVERIFY(!policy.serverEnabled);
        QCOMPARE(MCP::AccessPolicy::defaults().size(), 7);
        for (const auto capability : MCP::capabilities) {
            QCOMPARE(policy.permission(capability), MCP::Permission::Deny);
            QCOMPARE(policy.decide(capability), MCP::Decision::Denied);
        }
    }
    void rulesAreIndependentAndUnknownValuesFailClosed()
    {
        for (const auto capability : MCP::capabilities) {
            MCP::AccessPolicy policy;
            policy.serverEnabled = true;
            policy.permissions[capability] = MCP::Permission::Allow;
            QCOMPARE(policy.decide(capability), MCP::Decision::Allowed);
            for (const auto other : MCP::capabilities)
                if (other != capability)
                    QCOMPARE(policy.decide(other), MCP::Decision::Denied);
            policy.permissions[capability] = MCP::Permission::Confirm;
            QCOMPARE(policy.decide(capability), MCP::Decision::NeedsConfirmation);
            policy.serverEnabled = false;
            QCOMPARE(policy.decide(capability), MCP::Decision::Denied);
        }
        MCP::AccessPolicy policy;
        policy.serverEnabled = true;
        policy.permissions[static_cast<MCP::Capability>(999)] = MCP::Permission::Allow;
        QCOMPARE(policy.decide(static_cast<MCP::Capability>(999)), MCP::Decision::Denied);
        for (const auto& value : { QString(), QString("yes"), QString("Allow"), QString("typo") })
            QCOMPARE(MCP::parsePermission(value), MCP::Permission::Deny);
        policy.permissions[MCP::Capability::ReadLogs] = static_cast<MCP::Permission>(999);
        QCOMPARE(policy.decide(MCP::Capability::ReadLogs), MCP::Decision::Denied);
    }
    void preferencesPersistAndAreNotResetWhenTheServerIsDisabled()
    {
        QTemporaryDir dir;
        const auto file = dir.filePath("settings.cfg");
        {
            INISettingsObject settings(file);
            MCPSettingsPage page(&settings);
            QCOMPARE(page.findChildren<QComboBox*>().size(), 5);
            auto* enabled = page.findChild<QPushButton*>("mcpServerEnabled");
            auto* logs = page.findChild<QComboBox*>(MCP::settingKey(MCP::Capability::ReadLogs));
            QVERIFY(enabled && logs);
            QVERIFY(!enabled->isChecked() && logs->isEnabled());
            enabled->setChecked(true);
            QVERIFY(logs->isEnabled());
            logs->setCurrentIndex(logs->findData("confirm"));
            page.findChild<QComboBox*>(MCP::settingKey(MCP::Capability::LauncherTheme))->setCurrentIndex(2);
            QVERIFY(page.apply());
            enabled->setChecked(false);
            QVERIFY(page.apply());
        }
        INISettingsObject reloaded(file);
        MCP::registerSettings(&reloaded);
        const auto policy = MCP::AccessPolicy::read(&reloaded);
        QVERIFY(!policy.serverEnabled);
        QCOMPARE(policy.permission(MCP::Capability::ReadLogs), MCP::Permission::Confirm);
        QCOMPARE(policy.permission(MCP::Capability::LauncherTheme), MCP::Permission::Allow);
        QCOMPARE(policy.decide(MCP::Capability::LauncherTheme), MCP::Decision::Denied);
        MCPSettingsPage page(&reloaded);
        page.findChild<QPushButton*>("mcpServerEnabled")->setChecked(true);
        QVERIFY(page.apply());
        QCOMPARE(MCP::AccessPolicy::read(&reloaded).decide(MCP::Capability::ReadLogs), MCP::Decision::NeedsConfirmation);
        QCOMPARE(MCP::AccessPolicy::read(&reloaded).decide(MCP::Capability::LauncherTheme), MCP::Decision::Allowed);
    }
    void editingControlsDoesNotSaveUntilApply()
    {
        QTemporaryDir dir;
        INISettingsObject settings(dir.filePath("settings.cfg"));
        MCP::registerSettings(&settings);
        {
            MCPSettingsPage page(&settings);
            page.findChild<QPushButton*>("mcpServerEnabled")->setChecked(true);
            for (auto* mode : page.findChildren<QComboBox*>())
                mode->setCurrentIndex(2);
        }
        const auto policy = MCP::AccessPolicy::read(&settings);
        QVERIFY(!policy.serverEnabled);
        for (const auto capability : MCP::capabilities)
            QCOMPARE(policy.permission(capability), MCP::Permission::Deny);
        settings.set("McpServerEnabled", "definitely-not-a-boolean");
        QVERIFY(!MCP::AccessPolicy::read(&settings).serverEnabled);
    }
    // moc's class scanner does not reliably skip these raw JSONC fixtures
    // (including deliberately unclosed comments). It only needs slot signatures.
#ifdef Q_MOC_RUN
    void openCodeConfigPreservesOtherSettingsAndComments_data();
    void openCodeConfigPreservesOtherSettingsAndComments();
    void invalidOrConflictingOpenCodeConfigurationsAreNotOverwritten();
    void openCodeInstallationBacksUpAndKeepsCredentialsOutOfJson();
    void failedOpenCodeInstallLeavesExistingFilesAlone();
#else
    void openCodeConfigPreservesOtherSettingsAndComments_data()
    {
        QTest::addColumn<QByteArray>("original");
        QTest::newRow("new") << QByteArray();
        QTest::newRow("empty-object") << QByteArray("{}");
        QTest::newRow("root-setting") << QByteArray(R"({"model":"example/model"})");
        QTest::newRow("empty-mcp") << QByteArray(R"({"mcp":{}})");
        QTest::newRow("empty-servers") << QByteArray(R"({"mcp":{"servers":{}}})");
        QTest::newRow("other-server") << QByteArray(R"({"mcp":{"servers":{"example":{"type":"local","command":["example"]}}}})");
        QTest::newRow("comments-and-trailing-commas") << QByteArray(
            "{\r\n  // keep this comment\r\n  \"model\": \"example/model\",\r\n"
            "  \"mcp\": {\r\n    \"servers\": {\r\n      /* keep block */ \"example\": {\"type\":\"local\",\"command\":[\"example\",],},\r\n    },\r\n  },\r\n}\r\n");
        QTest::newRow("inline-comments") << QByteArray("{\"mcp\":{\"servers\":{\"example\":{} // end comment\n}}}");
        QTest::newRow("escapes-and-comment-like-strings") << QByteArray(R"({"model":"http://example/\"/*not-comment*/","mcp":{"servers":{}}})");
        QTest::newRow("bom") << QByteArray("\xef\xbb\xbf{\"mcp\":{\"servers\":{}}}");
    }
    void openCodeConfigPreservesOtherSettingsAndComments()
    {
        QFETCH(QByteArray, original);
        QTemporaryDir dir;
        const auto credential = dir.filePath("private/access-token");
        const auto result = MCP::configureOpenCodeJsonc(original, QUrl("http://127.0.0.1:39570/mcp"), credential);
        QVERIFY2(result.has_value(), qPrintable(result ? QString() : result.error()));
        QVERIFY(result->contains("\"oauth\":false"));
        QVERIFY(result->contains("\"disabled\":false"));
        QVERIFY(result->contains("Bearer {file:"));
        QVERIFY(result->contains("http://127.0.0.1:39570/mcp"));
        if (original.contains("// keep this comment")) QVERIFY(result->contains("// keep this comment\r\n"));
        if (original.contains("/* keep block */")) QVERIFY(result->contains("/* keep block */"));
        if (original.contains("// end comment")) QVERIFY(result->contains("// end comment\n"));
        if (original.contains("\"model\": \"example/model\"")) QVERIFY(result->contains("\"model\": \"example/model\""));
        if (original.contains("\"example\":{\"type\":\"local\",\"command\":[\"example\"]}"))
            QVERIFY(result->contains("\"example\":{\"type\":\"local\",\"command\":[\"example\"]}"));
        // Re-parse with the same strict JSONC validation: malformed insertion
        // or accidental comment swallowing must fail rather than be saved.
        const auto repeated = MCP::configureOpenCodeJsonc(*result, QUrl("http://127.0.0.1:39570/mcp"), credential);
        QVERIFY(repeated.has_value());
        QCOMPARE(*repeated, *result);
        const auto moved = MCP::configureOpenCodeJsonc(*result, QUrl("http://127.0.0.1:39571/mcp"), credential);
        QVERIFY(moved.has_value());
        QVERIFY(moved->contains("http://127.0.0.1:39571/mcp"));
        QVERIFY(!moved->contains("http://127.0.0.1:39570/mcp"));
    }
    void invalidOrConflictingOpenCodeConfigurationsAreNotOverwritten()
    {
        QTemporaryDir dir;
        for (const auto& original : {
                 QByteArray("[]"), QByteArray("{"), QByteArray("{/* unterminated"),
                 QByteArray(R"({"mcp":false})"), QByteArray(R"({"mcp":{"servers":[]}})"),
                 QByteArray(R"({"mcp":{},"mcp":{}})"),
                 QByteArray(R"({"mcp":{"servers":{"lumen":{"type":"remote","url":"https://example.test/mcp"}}}})") }) {
            QVERIFY(!MCP::configureOpenCodeJsonc(original, QUrl("http://127.0.0.1:39570/mcp"), dir.filePath("token")));
        }
        for (const auto* url : { "https://127.0.0.1:39570/mcp", "http://example.test:39570/mcp", "http://127.0.0.1:80/mcp",
                                 "http://127.0.0.1:39570/other", "http://user:pass@127.0.0.1:39570/mcp" })
            QVERIFY(!MCP::configureOpenCodeJsonc({}, QUrl(url), dir.filePath("token")));
        QVERIFY(!MCP::configureOpenCodeJsonc({}, QUrl("http://127.0.0.1:39570/mcp"), "relative/token"));
    }
    void openCodeInstallationBacksUpAndKeepsCredentialsOutOfJson()
    {
        QTemporaryDir dir;
        const auto root = dir.filePath("OpenCode config");
        QVERIFY(QDir().mkpath(root));
        const auto configPath = QDir(root).filePath("opencode.jsonc");
        const auto original = QByteArray("{\n  // user's settings\n  \"model\": \"example/model\",\n}\n");
        QFile file(configPath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(original), original.size());
        file.close();
        const auto installed = MCP::installOpenCodeConnection(root, QUrl("http://127.0.0.1:39570/mcp"), QByteArray(64, 'a'));
        QVERIFY2(installed.has_value(), qPrintable(installed ? QString() : installed.error()));
        QCOMPARE(installed->configPath, configPath);
        QVERIFY(!installed->backupPath.isEmpty());
        QFile backup(installed->backupPath);
        QVERIFY(backup.open(QIODevice::ReadOnly));
        QCOMPARE(backup.readAll(), original);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto patched = file.readAll();
        file.close();
        QVERIFY(patched.contains("// user's settings\n"));
        QVERIFY(patched.contains("\"model\": \"example/model\""));
        QVERIFY(!patched.contains(QByteArray(64, 'a')));
        QFile credential(installed->credentialPath);
        QVERIFY(credential.open(QIODevice::ReadOnly));
        QCOMPARE(credential.readAll(), QByteArray(64, 'a'));
        credential.close();
#ifdef Q_OS_WIN
        auto native = QDir::toNativeSeparators(installed->credentialPath);
        PSECURITY_DESCRIPTOR descriptor = nullptr;
        PACL dacl = nullptr;
        PSID owner = nullptr;
        QCOMPARE(GetNamedSecurityInfoW(reinterpret_cast<LPWSTR>(native.data()), SE_FILE_OBJECT,
                                       OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
                                       &owner, nullptr, &dacl, nullptr, &descriptor), DWORD(ERROR_SUCCESS));
        const auto cleanup = qScopeGuard([&] { LocalFree(descriptor); });
        QVERIFY(dacl && dacl->AceCount > 0);
        for (DWORD i = 0; i < dacl->AceCount; ++i) {
            void* entry = nullptr;
            QVERIFY(GetAce(dacl, i, &entry));
            auto* ace = static_cast<ACCESS_ALLOWED_ACE*>(entry);
            QCOMPARE(ace->Header.AceType, BYTE(ACCESS_ALLOWED_ACE_TYPE));
            auto* sid = &ace->SidStart;
            QVERIFY(EqualSid(sid, owner) || IsWellKnownSid(sid, WinLocalSystemSid));
        }
#endif
        const auto again = MCP::installOpenCodeConnection(root, QUrl("http://127.0.0.1:39570/mcp"), QByteArray(64, 'b'));
        QVERIFY(again.has_value());
        QVERIFY(again->backupPath.isEmpty());
        QVERIFY(credential.open(QIODevice::ReadOnly));
        QCOMPARE(credential.readAll(), QByteArray(64, 'b'));
        credential.close();
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), patched);
        file.close();
        QLockFile lock(configPath + ".lumen-lock");
        QVERIFY(lock.tryLock());
        QVERIFY(!MCP::installOpenCodeConnection(root, QUrl("http://127.0.0.1:39570/mcp"), QByteArray(64, 'c')));
        QVERIFY(credential.open(QIODevice::ReadOnly));
        QCOMPARE(credential.readAll(), QByteArray(64, 'b'));
    }
    void failedOpenCodeInstallLeavesExistingFilesAlone()
    {
        QTemporaryDir dir;
        for (const auto* filename : { "opencode.json", "opencode.jsonc" }) {
            QFile file(dir.filePath(filename));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("{}");
        }
        QVERIFY(!MCP::installOpenCodeConnection(dir.path(), QUrl("http://127.0.0.1:39570/mcp"), QByteArray(64, 'a')));
        QVERIFY(!QFileInfo::exists(dir.filePath(".lumen/access-token")));
        QTemporaryDir fresh;
        const auto result = MCP::installOpenCodeConnection(fresh.path(), QUrl("http://127.0.0.1:39570/mcp"), QByteArray(64, 'a'));
        QVERIFY(result.has_value());
        QFile config(result->configPath);
        QVERIFY(config.open(QIODevice::ReadOnly));
        const auto json = QJsonDocument::fromJson(config.readAll()).object();
        QVERIFY(json.contains("$schema"));
        QCOMPARE(json["mcp"].toObject()["servers"].toObject()["lumen"].toObject()["oauth"].toBool(), false);
    }
#endif
    void permissionChoicesAreClickableWithTheServerOff_data()
    {
        QTest::addColumn<QString>("language");
        QTest::addColumn<bool>("freesmTheme");
        for (const auto& language : { QString("en_US"), QString("ru"), QString("uk") }) {
            QTest::newRow(qPrintable(language + "-amoled")) << language << false;
            QTest::newRow(qPrintable(language + "-freesm")) << language << true;
        }
    }
    void permissionChoicesAreClickableWithTheServerOff()
    {
        if (QGuiApplication::platformName() != "offscreen")
            QSKIP("Mouse interaction runs offscreen, without opening desktop windows");
        QFETCH(QString, language);
        QFETCH(bool, freesmTheme);
        LumenTranslator translator(std::make_unique<CatalogTranslator>(language));
        QCoreApplication::installTranslator(&translator);
        const auto oldPalette = qApp->palette();
        const auto oldSheet = qApp->styleSheet();
        const auto restore = qScopeGuard([&] {
            qApp->setPalette(oldPalette);
            qApp->setStyleSheet(oldSheet);
            QCoreApplication::removeTranslator(&translator);
        });
        const auto theme = freesmTheme ? LumenThemeData::freesmTheme() : LumenThemeData();
        qApp->setPalette(theme.palette());
        qApp->setStyleSheet(theme.styleSheet());
        QTemporaryDir dir;
        INISettingsObject settings(dir.filePath("settings.cfg"));
        QScrollArea scroll;
        scroll.setWidgetResizable(true);
        auto* page = new MCPSettingsPage(&settings);
        scroll.setWidget(page);
        scroll.resize(900, 760);
        scroll.show();
        QApplication::processEvents();
        auto* enabled = page->findChild<QPushButton*>("mcpServerEnabled");
        QVERIFY(enabled && !enabled->isChecked());
        QVERIFY(enabled->isCheckable());
        QVERIFY(!enabled->autoDefault());
        const auto offText = enabled->text();
        const auto offPixels = enabled->grab().toImage();
        for (const auto capability : MCP::capabilities) {
            auto* mode = page->findChild<QComboBox*>(MCP::settingKey(capability));
            QVERIFY(mode);
            QVERIFY2(mode->isEnabled(), "Permissions must be configurable before enabling the server");
            scroll.ensureWidgetVisible(mode);
            QApplication::processEvents();
            for (int choice : { 1, 0, 2 }) {
                QTest::mouseClick(mode, Qt::LeftButton, Qt::NoModifier, mode->rect().center());
                auto* popup = mode->view();
                QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible(), 1000);
                const auto index = mode->model()->index(choice, mode->modelColumn(), mode->rootModelIndex());
                const auto item = popup->visualRect(index);
                QVERIFY(popup->viewport()->rect().contains(item.center()));
                // Move from the combo to the item, as a real pointer does.
                // Qt intentionally ignores the opening click's immediate
                // release until the pointer moves or its double-click timer ends.
                auto* popupWindow = popup->window();
                const auto point = popup->viewport()->mapTo(popupWindow, item.center());
                QTest::mouseMove(popupWindow->windowHandle(), point);
                QTest::mouseClick(popupWindow->windowHandle(), Qt::LeftButton, Qt::NoModifier, point);
                QTRY_COMPARE_WITH_TIMEOUT(mode->currentIndex(), choice, 1000);
                QVERIFY(!popup->isVisible());
            }
        }
        // Editing choices is not permission to start the listener or bypass
        // the runtime policy: the separate master switch remains authoritative.
        QVERIFY(page->apply());
        const auto offline = MCP::AccessPolicy::read(&settings);
        QVERIFY(!offline.serverEnabled);
        for (const auto capability : MCP::capabilities) {
            QCOMPARE(offline.permission(capability), MCP::Permission::Allow);
            QCOMPARE(offline.decide(capability), MCP::Decision::Denied);
        }
        scroll.ensureWidgetVisible(enabled);
        QApplication::processEvents();
        QTest::mouseClick(enabled, Qt::LeftButton, Qt::NoModifier, QPoint(8, enabled->height() / 2));
        QVERIFY(enabled->isChecked());
        QVERIFY(enabled->text() != offText);
        QVERIFY(enabled->grab().toImage() != offPixels);
        QVERIFY(page->apply());
        for (const auto capability : MCP::capabilities)
            QCOMPARE(MCP::AccessPolicy::read(&settings).decide(capability), MCP::Decision::Allowed);
        QTest::mouseClick(enabled, Qt::LeftButton, Qt::NoModifier, QPoint(8, enabled->height() / 2));
        QVERIFY(!enabled->isChecked());
        QCOMPARE(enabled->text(), offText);
        for (auto* mode : page->findChildren<QComboBox*>())
            QVERIFY(mode->isEnabled());
        QVERIFY(page->apply());
        for (const auto capability : MCP::capabilities)
            QCOMPARE(MCP::AccessPolicy::read(&settings).decide(capability), MCP::Decision::Denied);
        scroll.close();
    }
    void denyAndAllowNeverOpenConfirmationDialogs()
    {
        QTemporaryDir dir;
        INISettingsObject settings(dir.filePath("settings.cfg"));
        MCP::registerSettings(&settings);
        const auto request = example();
        QVERIFY(!requestMCPPermission(&settings, request));
        MCP::AccessPolicy policy;
        policy.serverEnabled = true;
        policy.permissions[request.capability] = MCP::Permission::Allow;
        policy.write(&settings);
        QVERIFY(requestMCPPermission(&settings, request));
        auto invalid = request;
        invalid.changes.clear();
        QVERIFY(!requestMCPPermission(&settings, invalid));
        policy.serverEnabled = false;
        policy.write(&settings);
        QVERIFY(!requestMCPPermission(&settings, request));
        QVERIFY(!QApplication::activeModalWidget());
    }
    void confirmationIsPerOperationAndChecksForRevocation()
    {
        if (QGuiApplication::platformName() != "offscreen")
            QSKIP("Interactive confirmation widgets run offscreen only");
        QTemporaryDir dir;
        INISettingsObject settings(dir.filePath("settings.cfg"));
        MCP::registerSettings(&settings);
        const auto request = example();
        MCP::AccessPolicy policy;
        policy.serverEnabled = true;
        policy.permissions[request.capability] = MCP::Permission::Confirm;
        policy.write(&settings);
        QTimer safety;
        safety.setInterval(5000);
        connect(&safety, &QTimer::timeout, this, [] {
            if (auto* dialog = qobject_cast<MCPApprovalDialog*>(QApplication::activeModalWidget()))
                dialog->reject();
        });
        safety.start();
        int prompts = 0;
        auto approve = [&](MCPApprovalDialog* dialog) {
            ++prompts;
            dialog->findChild<QPushButton*>("mcpApproveRequest")->click();
        };
        for (int i = 0; i < 2; ++i) {
            answerNextDialog(approve);
            QVERIFY(requestMCPPermission(&settings, request));
        }
        QCOMPARE(prompts, 2);
        answerNextDialog([](MCPApprovalDialog* dialog) { dialog->findChild<QPushButton*>("mcpRejectRequest")->click(); });
        QVERIFY(!requestMCPPermission(&settings, request));
        answerNextDialog([&](MCPApprovalDialog* dialog) {
            settings.set("McpServerEnabled", false);
            dialog->findChild<QPushButton*>("mcpApproveRequest")->click();
        });
        QVERIFY(!requestMCPPermission(&settings, request));
        safety.stop();
    }
    void previewUsesPlainTextAndNeverReadsFiles()
    {
        auto request = example();
        request.changes.first().target = "<b>Not HTML</b>";
        MCPApprovalDialog changes(request);
        const auto text = changes.findChild<QPlainTextEdit*>("mcpOperationPreview")->toPlainText();
        QVERIFY(text.contains("<b>Not HTML</b>") && text.contains("4096 MiB") && text.contains("6144 MiB"));
        QVERIFY(changes.findChild<QPlainTextEdit*>("mcpOperationPreview")->isReadOnly());
        QVERIFY(changes.findChild<QPushButton*>("mcpRejectRequest")->isDefault());
        QVERIFY(!changes.findChild<QPushButton*>("mcpApproveRequest")->autoDefault());
        QTemporaryDir dir;
        const auto absentLog = dir.filePath("not-created.log");
        MCP::ApprovalRequest logs{ MCP::Capability::ReadLogs, "Test Agent", "1.20.1", {}, { absentLog } };
        MCPApprovalDialog reads(logs);
        QVERIFY(reads.findChild<QPlainTextEdit*>("mcpOperationPreview")->toPlainText().contains(absentLog));
        QVERIFY(!QFile::exists(absentLog));
        request.changes.first().after = QString(65 * 1024, 'x');
        QVERIFY(!request.hasCompletePreview());
        MCPApprovalDialog oversized(request);
        QVERIFY(!oversized.findChild<QPushButton*>("mcpApproveRequest")->isEnabled());
    }
    void mcpIsASeparateSidebarPageWithTheSameSafeDefaults()
    {
        QVERIFY(!LumenSettingsPage::containsSection("mcp-settings"));
        QTemporaryDir directory;
        INISettingsObject settings(directory.filePath("settings.cfg"));
        GenericPageProvider provider("Settings");
        provider.addPageCreator([&] { return new MCPPage(&settings); });
        PageContainer container(&provider, "mcp-settings");
        const auto* list = container.findChild<QListView*>("settingsPageList");
        QVERIFY(list);
        QCOMPARE(list->model()->rowCount(), 1);
        QCOMPARE(list->model()->index(0, 0).data().toString(), QString("MCP"));
        QCOMPARE(container.selectedPage()->id(), QString("mcp-settings"));
        auto* sidebar = container.findChild<MCPPage*>();
        QVERIFY(sidebar && sidebar->widgetResizable());
        const auto forms = sidebar->findChildren<MCPSettingsPage*>();
        QCOMPARE(forms.size(), 1);
        QCOMPARE(forms.first()->findChildren<QComboBox*>().size(), 5);
        QVERIFY(!forms.first()->findChild<QPushButton*>("mcpServerEnabled")->isChecked());
        const auto policy = MCP::AccessPolicy::read(&settings);
        QVERIFY(!policy.serverEnabled);
        for (const auto capability : MCP::capabilities) QCOMPARE(policy.permission(capability), MCP::Permission::Deny);
        QVERIFY(sidebar->apply());
        QVERIFY(!MCP::AccessPolicy::read(&settings).serverEnabled);
    }
    void mcpHasThreeTranslatedPermissionChoices()
    {
        QVERIFY(!LumenSettingsPage::containsSection("mcp-settings"));
        QTemporaryDir dir;
        INISettingsObject settings(dir.filePath("settings.cfg"));
        LumenTranslator translator(std::make_unique<CatalogTranslator>("ru"));
        QCoreApplication::installTranslator(&translator);
        const auto cleanup = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
        QScrollArea scroll;
        scroll.setWidgetResizable(true);
        auto& page = *new MCPSettingsPage(&settings);
        scroll.setWidget(&page);
        auto* modes = page.findChild<QComboBox*>(MCP::settingKey(MCP::Capability::LauncherSettings));
        QCOMPARE(modes->count(), 3);
        QCOMPARE(modes->itemText(0), QStringLiteral("Нет"));
        QCOMPARE(modes->itemText(1), QStringLiteral("Подтвердить"));
        QCOMPARE(modes->itemText(2), QStringLiteral("Да"));
        QVERIFY(!page.findChild<QLabel*>("mcpImplementationStatus")->text().isEmpty());
        if (QGuiApplication::platformName() == "offscreen") {
            const auto oldPalette = qApp->palette();
            const auto oldStyle = qApp->styleSheet();
            const auto restore = qScopeGuard([&] { qApp->setPalette(oldPalette); qApp->setStyleSheet(oldStyle); });
            qApp->setPalette(LumenThemeData().palette());
            qApp->setStyleSheet(LumenThemeData().styleSheet());
            scroll.resize(750, 500);
            scroll.show();
            QApplication::processEvents();
            auto* form = page.findChild<QGroupBox*>("mcpPermissions")->findChild<QFormLayout*>();
            QVERIFY(form);
            const auto sections = page.findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly);
            for (auto* section : sections) {
                for (auto* other : sections) {
                    if (section != other)
                        QTRY_VERIFY2_WITH_TIMEOUT(
                            !section->geometry().intersects(other->geometry()),
                            qPrintable(QString("Settings sections overlap: %1 / %2")
                                           .arg(section->objectName(), other->objectName())),
                            1000);
                }
            }
            for (auto* mode : page.findChildren<QComboBox*>()) {
                auto* label = qobject_cast<QLabel*>(form->labelForField(mode));
                QVERIFY(label);
                QVERIFY2(label->height() >= label->sizeHint().height(), qPrintable(label->text()));
                QVERIFY2(label->width() >= label->sizeHint().width(), qPrintable(label->text()));
                QStyleOptionComboBox option;
                option.initFrom(mode);
                option.rect = mode->rect();
                const auto textRect =
                    mode->style()->subControlRect(QStyle::CC_ComboBox, &option, QStyle::SC_ComboBoxEditField, mode);
                QVERIFY2(textRect.height() >= mode->fontMetrics().height(),
                         qPrintable(QString("Permission text is clipped: content=%1 font=%2 widget=%3")
                                        .arg(textRect.height()).arg(mode->fontMetrics().height()).arg(mode->height())));
                for (auto* other : page.findChildren<QComboBox*>()) {
                    if (mode != other)
                        QTRY_VERIFY2_WITH_TIMEOUT(!mode->geometry().intersects(other->geometry()),
                                                 "Permission fields must not overlap after a theme change", 1000);
                }
            }
            const auto output = qEnvironmentVariable("LUMEN_MCP_SETTINGS_SCREENSHOT");
            if (!output.isEmpty())
                QVERIFY(page.grab().save(output));
        }
    }
};

QTEST_MAIN(LumenMCPTest)
#include "LumenMCP_test.moc"
