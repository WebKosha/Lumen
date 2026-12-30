// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFontComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QDesktopServices>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QProgressBar>
#include <QPainter>
#include <QPushButton>
#include <QScopeGuard>
#include <QSpinBox>
#include <QSlider>
#include <QScrollArea>
#include <QScrollBar>
#include <QWheelEvent>
#include <QStandardItemModel>
#include <QTableView>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <QStyleFactory>
#include <QStyleOptionFocusRect>
#include <QStyleOptionToolButton>
#include <QToolButton>
#include <QTimer>
#include <QTreeView>
#include <QWizardPage>
#include "ui/GuiUtil.h"
#include "ui/SettingsWheelGuard.h"
#include "settings/INISettingsObject.h"
#include "ui/dialogs/ThemeEditorDialog.h"
#include "ui/dialogs/CatEditorDialog.h"
#include "ui/dialogs/ChooseOfflineNameDialog.h"
#include "ui/themes/ThemeManager.h"
#include "ui/themes/Wallpaper.h"
#include "ui/themes/WindowTheme.h"
#include "ui/themes/HintOverrideProxyStyle.h"
#include "ui/pages/global/LumenSettingsPage.h"
#include "ui/pages/global/MCPSettingsPage.h"
#include "ui/widgets/PageContainer_p.h"
#include "ui/widgets/PageContainer.h"
#include "ui/dialogs/ProgressDialog.h"
#include "ui/widgets/BackgroundSettingsWidget.h"
#include "ui/widgets/VersionListView.h"
#include "ui/widgets/EditableLabel.h"
#include "ui/setupwizard/SetupWizard.h"
#include "ui/setupwizard/LoginWizardPage.h"
#include "translations/CatalogTranslator.h"
#include "translations/LumenTranslator.h"
#include "translations/TranslationsModel.h"
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dwmapi.h>
#endif

class AppearanceProgressTask final : public Task {
   public:
    AppearanceProgressTask() : m_step(std::make_shared<TaskStepProgress>()) {}
    bool isMultiStep() const override { return true; }
    TaskStepProgressList getStepProgress() const override { return { m_step }; }
    void finish() { emitSucceeded(); }
    void executeTask() override
    {
        setAbortable(true);
        setStatus(QCoreApplication::translate("SequentialTask", "Executing task %1 out of %2").arg(5).arg(5));
        setDetails(QCoreApplication::translate("InstanceTask", "Downloading game files"));
        m_step->update(50, 100);
        m_step->status = QCoreApplication::translate("AssetUpdateTask", "Getting the asset files from %1...").arg("Mojang");
        m_step->details = QCoreApplication::translate("AssetUpdateTask", "Files: %1 / %2").arg(1500).arg(3000);
        setProgress(4, 5);
        emit stepProgress(*m_step);
    }

   private:
    std::shared_ptr<TaskStepProgress> m_step;
};

class AppearanceUrlReceiver final : public QObject {
    Q_OBJECT
   public:
    QUrl lastUrl;
   public slots:
    void capture(const QUrl& url) { lastUrl = url; }
};

class LumenAppearanceTest : public QObject {
    Q_OBJECT
   private slots:
    void initTestCase()
    {
        Q_INIT_RESOURCE(lumen);
        Q_INIT_RESOURCE(multimc);
        Q_INIT_RESOURCE(fluent_dark);
        Q_INIT_RESOURCE(flat_white);
        Q_INIT_RESOURCE(flat);
        Q_INIT_RESOURCE(backgrounds);
    }
    void instanceNameIncludesStylePaddingAndWrappedLines_data()
    {
        QTest::addColumn<int>("fontSize");
        QTest::addColumn<QString>("name");
        for (int points : { 9, 12, 18 }) {
            QTest::newRow(qPrintable(QString("empty-selection-%1").arg(points))) << points << QString("No Instance Selected");
            QTest::newRow(qPrintable(QString("cyrillic-%1").arg(points))) << points << QString("Сборка Minecraft 1.20.1 с модами");
            QTest::newRow(qPrintable(QString("unbroken-%1").arg(points))) << points << QString(60, QChar('W'));
        }
    }
    void instanceNameIncludesStylePaddingAndWrappedLines()
    {
        QFETCH(int,fontSize);QFETCH(QString,name);
        const auto oldStyle=qApp->styleSheet();qApp->setStyleSheet(LumenThemeData().styleSheet());
        const auto restore=qScopeGuard([&]{qApp->setStyleSheet(oldStyle);});
        QWidget window;window.resize(200,650);
        auto* layout=new QVBoxLayout(&window);
        auto* label=new EditableLabel(&window);
        QFont font=label->font();font.setPointSize(fontSize);label->setFont(font);
        layout->addWidget(label);layout->addStretch();label->setText(name);window.show();
        auto* edit=label->findChild<QTextEdit*>();QVERIFY(edit);
        const auto fits=[&]{return edit->document()->size().height()<=edit->viewport()->height()+0.5;};
        QTRY_VERIFY2(fits(),qPrintable(QString("Document %1, viewport %2, editor %3")
            .arg(edit->document()->size().height()).arg(edit->viewport()->height()).arg(edit->height())));
        QTRY_COMPARE(edit->verticalScrollBar()->maximum(),0);
        QCOMPARE(edit->horizontalScrollBar()->maximum(),0);
        QVERIFY(label->height()>=edit->height());
        const int wideHeight=edit->height();window.resize(155,650);
        QTRY_VERIFY(fits());QVERIFY(edit->height()>=wideHeight);
        label->setEnabled(false);QTRY_VERIFY(fits());
        label->setEnabled(true);font.setPointSize(fontSize+2);label->setFont(font);QTRY_VERIFY(fits());
    }
    void instanceNameCommitCancelAndQueuedResizeAreSafe()
    {
        QWidget window;auto* layout=new QVBoxLayout(&window);
        auto* label=new EditableLabel(&window);layout->addWidget(label);
        auto* other=new QLineEdit(&window);layout->addWidget(other);
        label->setText("Original");window.show();
        auto* edit=label->findChild<QTextEdit*>();QVERIFY(edit);
        QSignalSpy changes(label,&EditableLabel::textChanged);
        edit->setFocus();QTRY_VERIFY(edit->hasFocus());QApplication::processEvents();
        QTest::keyClick(edit,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(edit,"New name");
        QTest::keyClick(edit,Qt::Key_Return);QTRY_COMPARE(changes.size(),1);
        QCOMPARE(changes.at(0).at(0).toString(),QString("New name"));
        edit->setFocus();QTRY_VERIFY(edit->hasFocus());QApplication::processEvents();
        QTest::keyClick(edit,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(edit,"Cancelled name");
        QTest::keyClick(edit,Qt::Key_Escape);QCOMPARE(edit->toPlainText(),QString("New name"));
        QCOMPARE(changes.size(),1);
        // A pending resize must not capture a destroyed editor.
        label->setText(QString(100,'W'));delete label;QApplication::processEvents();
    }
    void themeRoundTrip()
    {
        LumenThemeData theme;
        theme.name = QStringLiteral("Моя тема");
        theme.colors["accent"] = QColor("#40b6d0");
        theme.colors["titleBar"] = QColor("#172a30");
        theme.radius = 11;
        const auto parsed = LumenThemeData::decode(theme.encode());
        QVERIFY(parsed.has_value());
        QCOMPARE(parsed->name, theme.name);
        QCOMPARE(parsed->colors, theme.colors);
        QCOMPARE(parsed->radius, 11);
        QCOMPARE(parsed->palette().highlight().color(), QColor("#40b6d0"));
        for (auto role : { QPalette::Light, QPalette::Midlight, QPalette::Mid, QPalette::Dark, QPalette::Shadow })
            QCOMPARE(parsed->palette().color(role), parsed->colors.value("border"));
        QVERIFY(!parsed->styleSheet().contains('$'));
        QTemporaryDir directory;
        const auto path = directory.filePath("theme.json");
        QVERIFY(theme.save(path).has_value());
        const auto loaded = LumenThemeData::load(path);
        QVERIFY(loaded.has_value());
        QCOMPARE(loaded->encode(), theme.encode());
    }
    void languageSelectionIsOneContinuousRow_data()
    {
        QTest::addColumn<QString>("language");
        QTest::addColumn<bool>("freesmTheme");
        for (const auto& language : { QString("en_US"), QString("ru"), QString("uk") }) {
            QTest::newRow(qPrintable(language + "-amoled")) << language << false;
            QTest::newRow(qPrintable(language + "-freesm")) << language << true;
        }
    }
    void languageSelectionIsOneContinuousRow()
    {
        if (QGuiApplication::platformName() != "offscreen")
            QSKIP("Language rows are rendered offscreen, without desktop windows");
        QFETCH(QString, language);
        QFETCH(bool, freesmTheme);
        const auto oldPalette = qApp->palette();
        const auto oldSheet = qApp->styleSheet();
        const auto oldLocale = QLocale();
        const auto restore = qScopeGuard([&] {
            qApp->setPalette(oldPalette);
            qApp->setStyleSheet(oldSheet);
            QLocale::setDefault(oldLocale);
        });
        const auto theme = freesmTheme ? LumenThemeData::freesmTheme() : LumenThemeData();
        qApp->setPalette(theme.palette());
        qApp->setStyleSheet(theme.styleSheet());
        QTemporaryDir dir;
        INISettingsObject settings(dir.filePath("settings.cfg"));
        settings.registerSetting("Language", language);
        settings.registerSetting("UseSystemLocale", false);
        TranslationsModel model(nullptr, &settings);
        QTreeView view;
        view.setObjectName("languageView");
        view.setModel(&model);
        view.setSelectionBehavior(QAbstractItemView::SelectRows);
        view.setRootIsDecorated(false);
        view.setUniformRowHeights(true);
        view.setFrameShape(QFrame::NoFrame);
        view.header()->setStretchLastSection(false);
        view.header()->setSectionResizeMode(QHeaderView::ResizeToContents);
        view.header()->setSectionResizeMode(0, QHeaderView::Stretch);
        view.resize(594, 140);
        view.show();
        view.activateWindow();
        view.setFocus();
        QApplication::processEvents();
        QCOMPARE(model.rowCount(), 3);
        for (int row = 0; row < model.rowCount(); ++row) {
            const auto first = model.index(row, 0);
            const auto second = model.index(row, 1);
            view.setCurrentIndex(first);
            QApplication::processEvents();
            const auto left = view.visualRect(first);
            const auto right = view.visualRect(second);
            QCOMPARE(left.right() + 1, right.left());
            const auto pixels = view.viewport()->grab().toImage();
            // Check both sides of the column seam near the upper/lower edges,
            // where per-cell rounded corners used to split the white row.
            for (int y : { left.top() + 1, left.bottom() - 1 })
                for (int x = right.left() - 3; x <= right.left() + 3; ++x)
                    QVERIFY2(pixels.pixelColor(x, y) == theme.colors["accent"],
                             qPrintable(QString("Selection has a gap: locale=%1 row=%2 x=%3 y=%4")
                                            .arg(language).arg(row).arg(x).arg(y)));
            const auto output = qEnvironmentVariable("LUMEN_LANGUAGE_ROWS_SCREENSHOT_DIR");
            if (!output.isEmpty() && row == model.selectedIndex().row()) {
                QVERIFY(QDir().mkpath(output));
                QVERIFY(view.grab().save(QDir(output).filePath(language + (freesmTheme ? "-freesm.png" : "-amoled.png"))));
            }
        }
        view.close();
    }
    void multiColumnSelectionsHaveNoCellGaps_data()
    {
        QTest::addColumn<QString>("viewType");
        QTest::addColumn<bool>("freesm");
        QTest::addColumn<int>("radius");
        for (const auto& type : { QString("tree"), QString("versions-accounts"), QString("table") })
            for (bool freesm : { false, true })
                for (int radius : { 6, 20 })
                    QTest::newRow(qPrintable(type + (freesm ? "-freesm-" : "-amoled-") + QString::number(radius)))
                        << type << freesm << radius;
    }
    void multiColumnSelectionsHaveNoCellGaps()
    {
        if (QGuiApplication::platformName() != "offscreen")
            QSKIP("Selection seams are rendered offscreen");
        QFETCH(QString, viewType);
        QFETCH(bool, freesm);
        QFETCH(int, radius);
        const auto palette = qApp->palette();
        const auto sheet = qApp->styleSheet();
        const auto restore = qScopeGuard([&] { qApp->setPalette(palette); qApp->setStyleSheet(sheet); });
        auto theme = freesm ? LumenThemeData::freesmTheme() : LumenThemeData();
        theme.radius = radius;
        qApp->setPalette(theme.palette());
        qApp->setStyleSheet(theme.styleSheet());
        QStandardItemModel model(3, 4);
        model.setHorizontalHeaderLabels({ "Name", "Type", "Status", "Version" });
        for (int row = 0; row < model.rowCount(); ++row)
            for (int column = 0; column < model.columnCount(); ++column)
                model.setData(model.index(row, column), QString("Row %1 / %2").arg(row).arg(column));
        std::unique_ptr<QAbstractItemView> view;
        if (viewType == "table") {
            auto* table = new QTableView;
            table->setShowGrid(false);
            table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
            view.reset(table);
        } else {
            auto* tree = viewType == "tree" ? new QTreeView : new VersionListView;
            tree->setRootIsDecorated(false);
            tree->header()->setSectionResizeMode(QHeaderView::Stretch);
            view.reset(tree);
        }
        view->setModel(&model);
        view->setSelectionBehavior(QAbstractItemView::SelectRows);
        view->setAlternatingRowColors(true);
        view->resize(680, 180);
        view->show();
        view->activateWindow();
        for (bool focus : { true, false }) {
            if (focus) view->setFocus(); else view->clearFocus();
            for (int row = 0; row < model.rowCount(); ++row) {
                view->selectionModel()->setCurrentIndex(model.index(row, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                QApplication::processEvents();
                const auto pixels = view->viewport()->grab().toImage();
                for (int column = 1; column < model.columnCount(); ++column) {
                    const auto left = view->visualRect(model.index(row, column - 1));
                    const auto right = view->visualRect(model.index(row, column));
                    QCOMPARE(left.right() + 1, right.left());
                    for (int y : { left.top() + 1, left.bottom() - 1 })
                        for (int x = right.left() - 3; x <= right.left() + 3; ++x)
                            QVERIFY2(pixels.pixelColor(x, y) == theme.colors["accent"],
                                     qPrintable(QString("Split selection: %1 row=%2 column=%3 focus=%4 x=%5 y=%6")
                                                    .arg(viewType).arg(row).arg(column).arg(focus).arg(x).arg(y)));
                }
            }
        }
        const auto output = qEnvironmentVariable("LUMEN_SELECTION_SCREENSHOT_DIR");
        if (!output.isEmpty()) {
            QVERIFY(QDir().mkpath(output));
            QVERIFY(view->grab().save(QDir(output).filePath(QString::fromLatin1(QTest::currentDataTag()) + ".png")));
        }
    }
    void invalidThemesAreRejected()
    {
        const auto valid = QJsonDocument::fromJson(LumenThemeData().encode()).object();
        auto object = valid;
        object["radius"] = 3.5;
        QVERIFY(!LumenThemeData::decode(QJsonDocument(object).toJson()));
        object = valid;
        object["fontSize"] = 500;
        QVERIFY(!LumenThemeData::decode(QJsonDocument(object).toJson()));
        object = valid;
        object["name"] = " ";
        QVERIFY(!LumenThemeData::decode(QJsonDocument(object).toJson()));
        object = valid;
        object["colors"] = QJsonObject{ { "text", "not-a-color" } };
        QVERIFY(!LumenThemeData::decode(QJsonDocument(object).toJson()));
        object["colors"] = QJsonObject{ { "titleBar", "#00112233" } };
        QVERIFY(!LumenThemeData::decode(QJsonDocument(object).toJson()));
        QVERIFY(!LumenThemeData::decode(QByteArray(70 * 1024, ' ')));
    }
    void mcpToggleAndBrandLinksAreVisible_data()
    {
        languageSelectionIsOneContinuousRow_data();
    }
    void mcpToggleAndBrandLinksAreVisible()
    {
        if (QGuiApplication::platformName() != "offscreen")
            QSKIP("Settings controls are verified offscreen");
        QFETCH(QString, language);
        QFETCH(bool, freesmTheme);
        const auto oldPalette = qApp->palette();
        const auto oldSheet = qApp->styleSheet();
        LumenTranslator translator(std::make_unique<CatalogTranslator>(language));
        QCoreApplication::installTranslator(&translator);
        const auto restore = qScopeGuard([&] {
            qApp->setPalette(oldPalette);
            qApp->setStyleSheet(oldSheet);
            QCoreApplication::removeTranslator(&translator);
        });
        const auto theme = freesmTheme ? LumenThemeData::freesmTheme() : LumenThemeData();
        qApp->setPalette(theme.palette());
        qApp->setStyleSheet(theme.styleSheet());
        GenericPageProvider provider("Settings");
        provider.addPage<MCPSettingsPage>();
        PageContainer container(&provider);
        auto* bottomButtons = new QWidget(&container);
        auto* buttons = new QHBoxLayout(bottomButtons);
        buttons->addStretch();
        buttons->addWidget(new QPushButton("OK", bottomButtons));
        buttons->addWidget(new QPushButton("Cancel", bottomButtons));
        container.addButtons(bottomButtons);
        container.addTelegramLink();
        container.addTelegramLink();
        QCOMPARE(container.findChildren<QToolButton*>("lumenTelegramLink").size(), 1);
        QCOMPARE(container.findChildren<QToolButton*>("lumenGithubLink").size(), 1);
        container.resize(1100, 900);
        container.show();
        QApplication::processEvents();
        auto* telegram = container.findChild<QToolButton*>("lumenTelegramLink");
        auto* github = container.findChild<QToolButton*>("lumenGithubLink");
        auto* toggle = container.findChild<QPushButton*>("mcpServerEnabled");
        auto* openCode = container.findChild<QPushButton*>("mcpConfigureOpenCode");
        QVERIFY(telegram && github && toggle && openCode);
        QCOMPARE(telegram->toolTip(), QStringLiteral("Telegram — @Project_Lumen"));
        QCOMPARE(telegram->accessibleName(), telegram->toolTip());
        QCOMPARE(github->toolTip(), QStringLiteral("GitHub — WebKosha/Lumen"));
        QCOMPARE(github->accessibleName(), github->toolTip());
        QVERIFY(toggle->isCheckable());
        QVERIFY(!toggle->isChecked());
        QVERIFY(!toggle->autoDefault());
        QVERIFY(toggle->width() >= 180);
        QVERIFY(toggle->height() >= 28);
        QVERIFY(toggle->text().contains("MCP"));
        QVERIFY(!openCode->icon().isNull());
        QVERIFY(openCode->text().contains("OpenCode"));
        QVERIFY(openCode->height() >= 30);
        const auto telegramRect = QRect(telegram->mapTo(&container, QPoint()), telegram->size());
        const auto githubRect = QRect(github->mapTo(&container, QPoint()), github->size());
        const auto pageRect = QRect(toggle->mapTo(&container, QPoint()), toggle->size());
        QVERIFY(telegramRect.right() < pageRect.left());
        QVERIFY(telegramRect.right() < githubRect.left());
        QVERIFY(githubRect.right() < pageRect.left());
        QCOMPARE(githubRect.top(), telegramRect.top());
        QVERIFY(telegramRect.bottom() >= container.height() - 20);
        auto hasColor = [](const QImage& image, const QColor& color) {
            for (int y = 0; y < image.height(); ++y)
                for (int x = 0; x < image.width(); ++x)
                    if (image.pixelColor(x, y) == color) return true;
            return false;
        };
        const auto off = toggle->grab().toImage();
        QVERIFY(hasColor(off, theme.colors["panel"]));
        QVERIFY(hasColor(off, theme.colors["border"]));
        QVERIFY(hasColor(telegram->grab().toImage(), QColor(Qt::white)));
        QVERIFY(hasColor(github->grab().toImage(), QColor(Qt::white)));
        const auto offText = toggle->text();
        QTest::mouseClick(toggle, Qt::LeftButton, Qt::NoModifier, toggle->rect().center());
        QVERIFY(toggle->isChecked());
        QVERIFY(toggle->text() != offText);
        const auto on = toggle->grab().toImage();
        QVERIFY(hasColor(on, theme.colors["accent"]));
        QVERIFY(hasColor(on, theme.colors["accentText"]));
        QVERIFY(on != off);
        const auto output = qEnvironmentVariable("LUMEN_CONTROLS_SCREENSHOT_DIR");
        if (!output.isEmpty()) {
            QVERIFY(QDir().mkpath(output));
            QVERIFY(container.grab().save(QDir(output).filePath(language + (freesmTheme ? "-freesm.png" : "-amoled.png"))));
        }
        AppearanceUrlReceiver receiver;
        QDesktopServices::setUrlHandler("https", &receiver, "capture");
        const auto resetUrlHandler = qScopeGuard([] { QDesktopServices::unsetUrlHandler("https"); });
        QTest::mouseClick(telegram, Qt::LeftButton, Qt::NoModifier, telegram->rect().center());
        QCOMPARE(receiver.lastUrl, QUrl("https://t.me/Project_Lumen"));
        QTest::mouseClick(github, Qt::LeftButton, Qt::NoModifier, github->rect().center());
        QCOMPARE(receiver.lastUrl, QUrl("https://github.com/WebKosha/Lumen"));
        container.close();
    }
    void amoledIsDefaultAndFreesmThemeIsSecondary()
    {
        QTemporaryDir directory;
        const auto previous = QDir::currentPath();
        const auto restore = qScopeGuard([previous] { QDir::setCurrent(previous); });
        QVERIFY(QDir::setCurrent(directory.path()));
        ThemeManager manager;
        const auto themes = manager.getValidApplicationThemes();
        QCOMPARE(themes.size(), 2);
        QCOMPARE(themes.first()->id(), QString("lumen"));
        QCOMPARE(themes.first()->name(), QString("AMOLED (default)"));
        QCOMPARE(themes.at(1)->id(), QString("freesm-theme"));
        QCOMPARE(themes.at(1)->name(), QString("FreesmTheme"));
        QVERIFY(!manager.isEditableTheme("lumen"));
        QVERIFY(!manager.isEditableTheme("freesm-theme"));
        for (const auto* key : { "window", "base", "titleBar" })
            QCOMPARE(manager.definitionForTheme("lumen").colors.value(key), QColor(Qt::black));
        const auto freesm = manager.definitionForTheme("freesm-theme");
        QCOMPARE(freesm.colors.value("window"), QColor("#11111b"));
        QCOMPARE(freesm.colors.value("base"), QColor("#181825"));
        QCOMPARE(freesm.colors.value("accent"), QColor("#cba6f7"));
        QCOMPARE(freesm.colors, LumenThemeData::freesmTheme().colors);
        QVERIFY(!manager.isValidApplicationTheme("windows"));
        QVERIFY(!manager.isValidApplicationTheme("dark"));
        QVERIFY(!manager.isValidApplicationTheme("lumen-light"));
        QVERIFY(QDir().mkpath("themes/aaa-custom"));
        LumenThemeData theme;
        theme.name = "Saved Theme";
        QVERIFY(theme.save("themes/aaa-custom/theme.json").has_value());
        manager.refresh();
        const auto withCustom = manager.getValidApplicationThemes();
        QCOMPARE(withCustom.size(), 3);
        QCOMPARE(withCustom.first()->id(), QString("lumen"));
        QCOMPARE(withCustom.at(1)->id(), QString("freesm-theme"));
        QCOMPARE(withCustom.at(2)->id(), QString("aaa-custom"));
        QVERIFY(manager.isEditableTheme("aaa-custom"));
        QCOMPARE(manager.definitionForTheme("aaa-custom").name, QString("Saved Theme"));
        QCOMPARE(manager.getValidCatPacks().size(), 1);
    }
    void onlyTheUploadedCatIsBundledAndItIsOffByDefault()
    {
        QTemporaryDir directory;
        const auto previous = QDir::currentPath();
        const auto restore = qScopeGuard([previous] { QDir::setCurrent(previous); });
        QVERIFY(QDir::setCurrent(directory.path()));
        ThemeManager manager;
        const auto cats = manager.getValidCatPacks();
        QCOMPARE(cats.size(), 1);
        QCOMPARE(cats.first()->id(), LumenCatPack::defaultId());
        QVERIFY(!LumenCatPack::defaultVisible());
        QCOMPARE(QDir(":/backgrounds").entryList(QDir::Files), QStringList{ "lumen-cat" });
        QFile image(cats.first()->path());
        QVERIFY(image.open(QIODevice::ReadOnly));
        const auto bytes = image.readAll();
        QCOMPARE(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex(),
                 QByteArray("bb70fbdc3099d9eb68a9a7346774cb59879729ae976c7df9ce7689a33c869fc8"));
        QCOMPARE(QImage::fromData(bytes).size(), QSize(286, 272));
        for (const auto* old : { "kitteh", "rory", "rory-flat", "teawie", "typescript", "miside-screenshot",
                                "maxwell-christmas-gif", "konata-gif", "cucumbers" }) {
            QVERIFY(!QFile::exists(":/backgrounds/" + QString::fromLatin1(old)));
            QCOMPARE(manager.getCatPack(old), cats.first()->path());
        }
    }
    void customCatImagesAndManifestPacksRemainAvailable()
    {
        QTemporaryDir directory;
        const auto previous = QDir::currentPath();
        const auto restore = qScopeGuard([previous] { QDir::setCurrent(previous); });
        QVERIFY(QDir::setCurrent(directory.path()));
        QVERIFY(QDir().mkpath("catpacks/nested"));
        QVERIFY(QDir().mkpath("catpacks/my-pack"));
        QImage image(16, 16, QImage::Format_ARGB32);
        image.fill(QColor("#44bb88"));
        QVERIFY(image.save("catpacks/aaa-custom.png"));
        QVERIFY(image.save("catpacks/nested/local.png"));
        QVERIFY(image.save("catpacks/my-pack/base.png"));
        QFile manifest("catpacks/my-pack/catpack.json");
        QVERIFY(manifest.open(QIODevice::WriteOnly));
        const auto json = QJsonDocument(QJsonObject{
            { "name", "Custom cat pack" }, { "default", "base.png" }, { "variants", QJsonArray{} }
        }).toJson();
        QCOMPARE(manifest.write(json), json.size());
        manifest.close();
        QFile gif("catpacks/custom-animation.gif");
        QVERIFY(gif.open(QIODevice::WriteOnly));
        const auto gifBytes = QByteArray::fromBase64("R0lGODlhAQABAIAAAAAAAP///yH5BAEAAAAALAAAAAABAAEAAAIBRAA7");
        QCOMPARE(gif.write(gifBytes), gifBytes.size());
        gif.close();
        ThemeManager manager;
        const auto cats = manager.getValidCatPacks();
        QCOMPARE(cats.size(), 5);
        QCOMPARE(cats.first()->id(), LumenCatPack::defaultId());
        QCOMPARE(manager.getCatPack("aaa-custom"), directory.filePath("catpacks/aaa-custom.png"));
        QCOMPARE(manager.getCatPack("local"), directory.filePath("catpacks/nested/local.png"));
        QCOMPARE(manager.getCatPack("my-pack"), directory.filePath("catpacks/my-pack/base.png"));
        QCOMPARE(manager.getCatPack("custom-animation"), directory.filePath("catpacks/custom-animation.gif"));
        QVERIFY(!QImage(manager.getCatPack("custom-animation")).isNull());
        QCOMPARE(manager.getCatPack("missing"), LumenCatPack().path());
        manager.refresh();
        QCOMPARE(manager.getValidCatPacks().size(), 5);
        QCOMPARE(manager.getCatPack("aaa-custom"), directory.filePath("catpacks/aaa-custom.png"));
        QCOMPARE(QImage(directory.filePath("catpacks/aaa-custom.png")).pixelColor(0, 0), QColor("#44bb88"));
    }
    void selectedMaterialSidebarIconsUseTheBlackVariant()
    {
        const auto palette = qApp->palette();
        const auto previous = QIcon::themeName();
        const auto paths = QIcon::themeSearchPaths();
        const auto restore = qScopeGuard([previous, paths, palette] {
            qApp->setPalette(palette);
            QIcon::setThemeSearchPaths(paths);
            QIcon::setThemeName(previous);
        });
        QIcon::setThemeSearchPaths({ ":/icons" });
        QIcon::setThemeName("flat_white");
        qApp->setPalette(LumenThemeData().palette());
        MCPSettingsPage mcp;
        PageModel model;
        model.setPages({ &mcp });
        const auto icon = qvariant_cast<QIcon>(model.data(model.index(0, 0), Qt::DecorationRole));
        QVERIFY(!icon.isNull());
        for (int size : { 24, 48 }) {
            const auto normal = icon.pixmap(QSize(size, size), QIcon::Normal).toImage();
            const auto selected = icon.pixmap(QSize(size, size), QIcon::Selected).toImage();
            QVERIFY(!normal.isNull() && !selected.isNull());
            auto hasColor = [](const QImage& image, const QColor& color) {
                for (int y = 0; y < image.height(); ++y)
                    for (int x = 0; x < image.width(); ++x)
                        if (image.pixelColor(x, y) == color)
                            return true;
                return false;
            };
            QVERIFY(hasColor(normal, QColor("#eeeeee")));
            QVERIFY(hasColor(selected, QColor("#333333")));
            QVERIFY(!hasColor(selected, QColor("#eeeeee")));
            QVERIFY(icon.pixmap(QSize(size, size), QIcon::Selected, QIcon::On).toImage() == selected);
        }
        QCOMPARE(QIcon::themeName(), QString("flat_white"));
        if (QGuiApplication::platformName() == "offscreen") {
            PageView view;
            view.setObjectName("settingsPageList");
            view.setPalette(LumenThemeData().palette());
            view.setStyleSheet(LumenThemeData().styleSheet());
            view.setIconSize(QSize(24, 24));
            view.setModel(&model);
            view.resize(220, 78);
            view.setCurrentIndex(model.index(0, 0));
            view.show();
            QApplication::processEvents();
            const auto screenshot = view.grab();
            const auto pixels = screenshot.toImage();
            bool hasBlackGlyph = false;
            for (int y = 0; y < pixels.height(); ++y)
                for (int x = 0; x < qMin(36, pixels.width()); ++x)
                    hasBlackGlyph |= pixels.pixelColor(x, y) == QColor("#333333");
            QVERIFY(hasBlackGlyph);
            const auto output = qEnvironmentVariable("LUMEN_SIDEBAR_SCREENSHOT");
            if (!output.isEmpty())
                QVERIFY(screenshot.save(output));
            view.close();
        }
    }
    void materialIconsFollowBackgroundLuminance_data()
    {
        QTest::addColumn<QColor>("background");
        QTest::addColumn<QColor>("accent");
        QTest::addColumn<QColor>("normalInk");
        QTest::addColumn<QColor>("selectedInk");
        const QColor light("#eeeeee"), dark("#333333");
        QTest::newRow("amoled") << QColor("#000000") << QColor("#ffffff") << light << dark;
        QTest::newRow("purple-accent") << QColor("#0b0a10") << QColor("#8061ed") << light << light;
        QTest::newRow("dark-blue-accent") << QColor("#0b1025") << QColor("#163568") << light << light;
        QTest::newRow("yellow-accent") << QColor("#151515") << QColor("#f5df36") << light << dark;
        QTest::newRow("light-surface-dark-selection") << QColor("#f5f5f5") << QColor("#181043") << dark << light;
    }
    void materialIconsFollowBackgroundLuminance()
    {
        QFETCH(QColor, background);
        QFETCH(QColor, accent);
        QFETCH(QColor, normalInk);
        QFETCH(QColor, selectedInk);
        const auto oldTheme = QIcon::themeName();
        const auto paths = QIcon::themeSearchPaths();
        const auto restore = qScopeGuard([&] { QIcon::setThemeName(oldTheme); QIcon::setThemeSearchPaths(paths); });
        QIcon::setThemeSearchPaths({ ":/icons" });
        QIcon::setThemeName("flat_white");
        auto palette = LumenThemeData().palette();
        palette.setColor(QPalette::Window, background);
        palette.setColor(QPalette::Highlight, accent);
        const auto icon = AdaptiveTheme::materialIcon(QIcon::fromTheme("settings"), palette);
        const auto hasInk = [](const QImage& image, const QColor& ink) {
            for (int y = 0; y < image.height(); ++y)
                for (int x = 0; x < image.width(); ++x)
                    if (image.pixelColor(x, y) == ink) return true;
            return false;
        };
        QVERIFY(hasInk(icon.pixmap(48, 48, QIcon::Normal).toImage(), normalInk));
        QVERIFY(hasInk(icon.pixmap(48, 48, QIcon::Selected).toImage(), selectedInk));
        QVERIFY(AdaptiveTheme::contrast(background, normalInk) >= AdaptiveTheme::contrast(background,
            normalInk == QColor("#eeeeee") ? QColor("#333333") : QColor("#eeeeee")));
    }
    void pageListSelectionMatchesMaterialIcon_data() { materialIconsFollowBackgroundLuminance_data(); }
    void pageListSelectionMatchesMaterialIcon()
    {
        QFETCH(QColor, background);
        QFETCH(QColor, accent);
        QFETCH(QColor, normalInk);
        QFETCH(QColor, selectedInk);
        const auto oldTheme = QIcon::themeName();
        const auto paths = QIcon::themeSearchPaths();
        const auto palette = qApp->palette();
        const auto oldSheet = qApp->styleSheet();
        const auto restore = qScopeGuard([&] {
            QIcon::setThemeName(oldTheme);
            QIcon::setThemeSearchPaths(paths);
            qApp->setPalette(palette);
            qApp->setStyleSheet(oldSheet);
        });
        QIcon::setThemeSearchPaths({ ":/icons" });
        QIcon::setThemeName("flat_white");
        LumenThemeData theme;
        theme.fontSize = 13;
        theme.colors["window"] = background;
        theme.colors["text"] = normalInk;
        theme.colors["accent"] = accent;
        // Deliberately choose the wrong foreground to catch a fallback to the
        // generic selected text color, even when the icon is already correct.
        theme.colors["accentText"] = selectedInk == QColor("#eeeeee") ? QColor("#333333") : QColor("#eeeeee");
        qApp->setPalette(theme.palette());
        qApp->setStyleSheet(theme.styleSheet());
        MCPSettingsPage mcp;
        struct TestPage final : BasePage {
            QString id() const override { return "appearance-settings"; }
            QString displayName() const override { return QStringLiteral("Внешний вид"); }
            QIcon icon() const override { return QIcon::fromTheme("settings"); }
        } settings;
        PageModel model;
        model.setPages({ &mcp, &settings });
        PageView list;
        list.setObjectName("settingsPageList");
        list.setFrameShape(QFrame::NoFrame);
        list.setIconSize(QSize(24, 24));
        list.setModel(&model);
        list.resize(280, 128);
        list.show();
        for (int row : { 0, 1 }) {
            list.setCurrentIndex(model.index(row, 0));
            QCoreApplication::processEvents();
            const auto image = list.viewport()->grab().toImage();
            const auto box = list.visualRect(model.index(row, 0));
            const auto hasInk = [&](int start, int end) {
                int inkPixels = 0;
                for (int y = box.top() + 3; y <= box.bottom() - 3; ++y) {
                    for (int x = start; x < end; ++x) {
                        const auto pixel = image.pixelColor(x, y);
                        if (qAbs(pixel.red() - selectedInk.red()) <= 12 && qAbs(pixel.green() - selectedInk.green()) <= 12 &&
                            qAbs(pixel.blue() - selectedInk.blue()) <= 12) ++inkPixels;
                    }
                }
                return inkPixels >= 3;
            };
            QVERIFY2(hasInk(5, 32), "Selected icon has the wrong ink");
            QVERIFY2(hasInk(38, box.right() - 10), "Selected label has the wrong ink");
            QCOMPARE(image.pixelColor(box.right() - 12, box.center().y()), accent);
        }
        QCOMPARE(qApp->palette().highlightedText().color(), theme.colors["accentText"]);
    }

    void catPlacementDefaultsAndDrag()
    {
        const QRect viewport(12, 25, 800, 600);
        const QSize frame(200, 100);
        CatPlacement cat;
        QCOMPARE(cat.target(frame, viewport), QRectF(612, 525, 200, 100));
        cat.scale = 150;
        cat.moveTo({ 262, 250 }, frame, viewport);
        QCOMPARE(cat.position, QPoint(500, 500));
        QCOMPARE(cat.target(frame, viewport), QRectF(262, 250, 300, 150));
        QCOMPARE(cat.target(frame, { 0, 0, 1200, 900 }), QRectF(450, 375, 300, 150));
        cat.moveTo({ -15, 900 }, frame, viewport);
        QCOMPARE(cat.position, QPoint(0, 1000));
        cat.fit = "cover";
        cat.reset();
        QCOMPARE(cat.target(frame, viewport), QRectF(-188, 25, 1200, 600));
        cat.moveTo({ -388, 75 }, frame, viewport);
        QCOMPARE(cat.position, QPoint(1000, 500));
        cat.fit = "fill";
        cat.reset();
        QCOMPARE(cat.target(frame, viewport), QRectF(12, 225, 800, 400));
        cat.fit = "stretch";
        QCOMPARE(cat.target(frame, viewport), QRectF(viewport));
        cat.scale = 50;
        QCOMPARE(cat.target(frame, viewport), QRectF(412, 325, 400, 300));
        QVERIFY(cat.target({}, viewport).isEmpty());
        QVERIFY(cat.target(frame, {}).isEmpty());
    }

    void catPlacementRoundTripAndLegacySettings()
    {
        QTemporaryDir dir;
        const auto filename = dir.filePath("test.cfg");
        const auto registerKeys = [](SettingsObject& settings) {
            settings.registerSetting("CatScale", 100);
            settings.registerSetting("CatPositionX", -1);
            settings.registerSetting("CatPositionY", -1);
            settings.registerSetting("CatFit", "fit");
            settings.registerSetting("CatOpacity", 100);
        };
        {
            INISettingsObject settings(filename);
            registerKeys(settings);
            settings.set("CatFit", "cover");
            QCOMPARE(CatPlacement::read(&settings).position, QPoint(500, 500));
            settings.set("CatFit", "strech");
            auto cat = CatPlacement::read(&settings);
            QCOMPARE(cat.fit, QString("stretch"));
            QCOMPARE(cat.position, QPoint(1000, 1000));
            cat.position = { 123, 987 };
            cat.opacity = 62;
            cat.scale = 135;
            cat.write(&settings);
        }
        INISettingsObject other(filename);
        registerKeys(other);
        const auto loaded = CatPlacement::read(&other);
        QCOMPARE(loaded.position, QPoint(123, 987));
        QCOMPARE(loaded.scale, 135);
        QCOMPARE(loaded.opacity, 62);
        other.set("CatPositionX", "bad input");
        other.set("CatPositionY", -15);
        other.set("CatScale", 1000000);
        QCOMPARE(CatPlacement::read(&other).position, QPoint(1000, 1000));
        QCOMPARE(CatPlacement::read(&other).scale, 100);
    }

    void catRendererClipsOversizeAndRestoresOpacity()
    {
        QTemporaryDir dir;
        QImage source(200, 100, QImage::Format_ARGB32);
        source.fill(Qt::red);
        QPainter fill(&source);
        fill.fillRect(100, 0, 100, 100, Qt::blue);
        fill.end();
        const auto filename = dir.filePath("cat.png");
        QVERIFY(source.save(filename));
        CatPainter cat(filename);
        QCOMPARE(cat.frameSize(), source.size());
        QImage target(120, 120, QImage::Format_ARGB32);
        target.fill(Qt::black);
        QPainter painter(&target);
        CatPlacement placement;
        placement.fit = "cover";
        placement.scale = 300;
        placement.position = { 0, 0 };
        cat.paint(&painter, { 10, 10, 100, 100 }, placement);
        QCOMPARE(target.pixelColor(50, 50), QColor(Qt::red));
        QCOMPARE(target.pixelColor(110, 20), QColor(Qt::black));
        placement.position = { 1000, 1000 };
        cat.paint(&painter, { 10, 10, 100, 100 }, placement);
        QCOMPARE(target.pixelColor(50, 50), QColor(Qt::blue));
        painter.setOpacity(0.5);
        placement.opacity = 50;
        placement.scale = 25;
        cat.paint(&painter, { 10, 10, 100, 100 }, placement);
        QCOMPARE(painter.opacity(), 0.5);
        QVERIFY(!painter.testRenderHint(QPainter::SmoothPixmapTransform));
    }

    void catEditorMovesResizesResetsAndReleasesViewport()
    {
        QWidget viewport;
        viewport.resize(800, 600);
        viewport.show();
        QDialog settings;
        settings.show();
        CatEditorDialog editor({}, QSize(200, 100), &viewport, false, &viewport);
        editor.showAlongside(&viewport, &settings);
        auto* handles = viewport.findChild<QWidget*>("catHandles");
        auto* percent = editor.findChild<QSpinBox*>("catScale");
        auto* slider = editor.findChild<QSlider*>("catScaleSlider");
        auto* x = editor.findChild<QDoubleSpinBox*>("catPositionX");
        auto* y = editor.findChild<QDoubleSpinBox*>("catPositionY");
        QVERIFY(handles && percent && slider && x && y);
        QVERIFY(handles->isVisible() && !settings.isVisible());
        QTest::mousePress(handles, Qt::LeftButton, {}, { 700, 550 });
        QTest::mouseMove(handles, { 400, 300 });
        QTest::mouseRelease(handles, Qt::LeftButton, {}, { 400, 300 });
        QCOMPARE(editor.placement().position, QPoint(500, 500));
        QCOMPARE(x->value(), 50.0);
        QCOMPARE(y->value(), 50.0);
        QTest::mousePress(handles, Qt::LeftButton, {}, { 494, 344 });
        QTest::mouseRelease(handles, Qt::LeftButton, {}, { 594, 394 });
        QCOMPARE(editor.placement().scale, 150);
        QCOMPARE(percent->value(), 150);
        QCOMPARE(slider->value(), 150);
        const auto box = editor.placement().target({ 200, 100 }, viewport.rect());
        QVERIFY((box.topLeft() - QPointF(300, 250)).manhattanLength() < 1.0);
        slider->setValue(80);
        QCOMPARE(editor.placement().scale, 80);
        x->setValue(63.4);
        QCOMPARE(editor.placement().position.x(), 634);
        editor.findChild<QPushButton*>("centerCat")->click();
        QCOMPARE(editor.placement().position, QPoint(500, 500));
        viewport.resize(950, 720);
        QTRY_COMPARE(handles->size(), viewport.size());
        editor.findChild<QPushButton*>("resetCat")->click();
        QCOMPARE(editor.placement().position, QPoint(1000, 1000));
        QCOMPARE(editor.placement().scale, 100);
        QTest::keyClick(handles, Qt::Key_Escape);
        QVERIFY(!handles->isVisible() && !editor.isVisible() && settings.isVisible());
        QCOMPARE(editor.result(), int(QDialog::Rejected));
    }

    void oversizedCatCanBeShrunkFromVisibleCorners()
    {
        QWidget viewport;
        viewport.resize(500, 400);
        viewport.show();
        CatPlacement placement;
        placement.fit = "cover";
        placement.reset();
        placement.scale = 200;
        CatEditorDialog editor(placement, QSize(200, 100), &viewport, true, &viewport);
        editor.showAlongside(&viewport);
        auto* handles = viewport.findChild<QWidget*>("catHandles");
        QVERIFY(handles && handles->isVisible());
        QTest::mousePress(handles, Qt::LeftButton, {}, { 494, 394 });
        QTest::mouseRelease(handles, Qt::LeftButton, {}, { 394, 344 });
        QVERIFY(editor.placement().scale < placement.scale);
        editor.accept();
        QVERIFY(!handles->isVisible());
    }

    void wheelScrollsSettingsWithoutChangingParameters()
    {
        SettingsWheelGuard guard;
        qApp->installEventFilter(&guard);
        QScrollArea area;
        area.setWidgetResizable(true);
        auto* form = new QWidget;
        form->setMinimumHeight(1800);
        auto* layout = new QVBoxLayout(form);
        auto* combo = new QComboBox(form);
        combo->addItems({ "First", "Second", "Third" });
        combo->setCurrentIndex(1);
        auto* font = new QFontComboBox(form);
        auto* number = new QSpinBox(form);
        number->setValue(40);
        auto* slider = new QSlider(Qt::Horizontal, form);
        slider->setValue(40);
        for (auto* control : QList<QWidget*>{ combo, font, number, slider }) layout->addWidget(control);
        layout->addStretch();
        area.setWidget(form);
        area.resize(520, 460);
        area.show();
        QCoreApplication::processEvents();
        const auto wheel = [](QWidget* target) {
            const auto center = target->rect().center();
            QWheelEvent event(center, target->mapToGlobal(center), {}, QPoint(0, -120), Qt::NoButton,
                              Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(target, &event);
        };
        const auto family = font->currentFont().family();
        for (auto* control : QList<QWidget*>{ combo, font, number, number->findChild<QLineEdit*>(), slider }) {
            QVERIFY(control);
            control->setFocus();
            const auto scroll = area.verticalScrollBar()->value();
            wheel(control);
            QCOMPARE(combo->currentIndex(), 1);
            QCOMPARE(font->currentFont().family(), family);
            QCOMPARE(number->value(), 40);
            QCOMPARE(slider->value(), 40);
            QVERIFY(area.verticalScrollBar()->value() > scroll);
        }
        QTest::keyClick(number, Qt::Key_Up);
        QCOMPARE(number->value(), 41);
        combo->showPopup();
        QCoreApplication::processEvents();
        QTest::keyClick(combo->view(), Qt::Key_Down);
        QTest::keyClick(combo->view(), Qt::Key_Return);
        QCOMPARE(combo->currentIndex(), 2);
    }
    void whiteDefaultIconsAreBundledAndMonochrome()
    {
        QCOMPARE(LumenTheme().id(), QString("lumen"));
        const auto id = LumenTheme::defaultIconThemeId();
        QCOMPARE(id, QString("flat_white"));
        IconTheme theme(id, ":/icons/" + id);
        QVERIFY(theme.load());
        QCOMPARE(theme.name(), QString("Material (White)"));
        for (const auto* name : { "new", "settings", "viewfolder", "launch" }) {
            QFile svg(":/icons/flat_white/scalable/" + QString::fromLatin1(name) + ".svg");
            QVERIFY(svg.open(QIODevice::ReadOnly));
            QVERIFY(svg.readAll().contains("fill=\"#eeeeee\""));
        }
    }
    void partialExistingCustomThemesKeepTheirPreviousFallbackColors()
    {
        const QJsonObject document{
            { "format", "lumen-theme" }, { "version", 1 }, { "name", "User theme" },
            { "colors", QJsonObject{ { "accent", "#22bbaa" } } }
        };
        const auto partial = LumenThemeData::decode(QJsonDocument(document).toJson());
        QVERIFY(partial.has_value());
        QCOMPARE(partial->colors.value("window"), QColor("#11111b"));
        QCOMPARE(partial->colors.value("accent"), QColor("#22bbaa"));
    }
    void builtInThemesCanOnlyBeSavedAsCopies()
    {
        QTemporaryDir directory;
        for (const auto* id : { "lumen", "freesm-theme" }) {
            ThemeEditorDialog editor({}, directory.path(), id);
            editor.findChild<QPushButton*>("saveTheme")->click();
            QVERIFY(editor.savedThemeId().isEmpty());
            QCOMPARE(editor.result(), int(QDialog::Rejected));
            QVERIFY(!editor.findChild<QLabel*>("themeError")->text().isEmpty());
        }
        QVERIFY(QDir(directory.path()).entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());
    }
    void editorPreviewIsLiveAndCancelRestoresOriginalTheme()
    {
        QTemporaryDir directory;
        const auto palette = qApp->palette();
        const auto stylesheet = qApp->styleSheet();
        ThemeEditorDialog editor({}, directory.path());
        auto* accent = editor.findChild<QLineEdit*>("color_accent");
        auto* title = editor.findChild<QLineEdit*>("color_titleBar");
        QVERIFY(accent && title);
        accent->setText("#20b5c8");
        title->setText("#102a34");
        QCOMPARE(qApp->palette().highlight().color(), QColor("#20b5c8"));
        QVERIFY(QDir(directory.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());
        editor.reject();
        QCOMPARE(qApp->palette(), palette);
        QCOMPARE(qApp->styleSheet(), stylesheet);
        QVERIFY(editor.savedThemeId().isEmpty());
        QVERIFY(QDir(directory.path()).entryList(QDir::Files).isEmpty());
    }
    void editorSavesAndCanReloadTheme()
    {
        QTemporaryDir directory;
        ThemeEditorDialog editor({}, directory.path());
        editor.findChild<QLineEdit*>("themeName")->setText(QStringLiteral("Тестовая тема"));
        editor.findChild<QLineEdit*>("color_accent")->setText("#33ccaa");
        editor.findChild<QPushButton*>("saveTheme")->click();
        QCOMPARE(editor.result(), int(QDialog::Accepted));
        QVERIFY(editor.savedThemeId().startsWith("lumen-"));
        const auto loaded = LumenThemeData::load(directory.filePath(editor.savedThemeId() + "/theme.json"));
        QVERIFY(loaded.has_value());
        QCOMPARE(loaded->name, QStringLiteral("Тестовая тема"));
        QCOMPARE(loaded->colors.value("accent"), QColor("#33ccaa"));
    }
    void separateEditorChangesTheOriginalWindowAndPreservesSettingsDrafts()
    {
        if (QGuiApplication::platformName() != "offscreen")
            QSKIP("Visible window checks use the offscreen platform only");
        const auto originalPalette = qApp->palette();
        QMainWindow main;
        auto* content = new QLabel("Existing user content", &main);
        main.setCentralWidget(content);
        main.resize(500, 500);
        main.show();
        const auto geometry = main.geometry();
        QDialog settings(&main);
        QVBoxLayout layout(&settings);
        QLineEdit draft("Unsaved Java flags", &settings);
        layout.addWidget(&draft);
        QSignalSpy settingsFinished(&settings, &QDialog::finished);
        QTemporaryDir directory;
        ThemeEditorDialog editor({}, directory.path(), {}, &main);
        bool wasModal = false, hidden = false, modeless = false, changed = false, restored = false;
        QTimer::singleShot(0, &settings, [&] {
            wasModal = QApplication::activeModalWidget() == &settings;
            editor.showAlongside(&main, &settings);
            hidden = !settings.isVisible() && settingsFinished.isEmpty();
            modeless = editor.isWindow() && editor.isVisible() && !editor.isModal() && !QApplication::activeModalWidget();
            editor.findChild<QLineEdit*>("color_accent")->setText("#2588dd");
            changed = main.palette().highlight().color() == QColor("#2588dd");
            editor.close(); // X/Escape use the same rollback path as Cancel.
            restored = settings.isVisible() && qApp->palette() == originalPalette;
            settings.reject();
        });
        QCOMPARE(GuiUtil::execDialogUntilFinished(settings), int(QDialog::Rejected));
        QVERIFY(wasModal);
        QVERIFY(hidden);
        QVERIFY(modeless);
        QVERIFY(changed);
        QVERIFY(restored);
        QCOMPARE(settingsFinished.size(), 1);
        QCOMPARE(draft.text(), QString("Unsaved Java flags"));
        QCOMPARE(main.centralWidget(), content);
        QCOMPARE(content->text(), QString("Existing user content"));
        QCOMPARE(main.geometry(), geometry);
        QVERIFY(!editor.findChild<QWidget*>("themePreview"));
        QVERIFY(editor.findChildren<QMainWindow*>().isEmpty());
        QVERIFY(QDir(directory.path()).entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());
    }
    void closingTheMainWindowCancelsEditingWithoutReopeningSettings()
    {
        if (QGuiApplication::platformName() != "offscreen")
            QSKIP("Visible window checks use the offscreen platform only");
        QMainWindow main;
        main.show();
        QDialog settings(&main);
        QTemporaryDir directory;
        const auto originalPalette = qApp->palette();
        ThemeEditorDialog editor({}, directory.path(), {}, &main);
        QSignalSpy finished(&editor, &QDialog::finished);
        QTimer::singleShot(0, &settings, [&] {
            editor.showAlongside(&main, &settings);
            editor.findChild<QLineEdit*>("color_accent")->setText("#ff6688");
            main.close();
        });
        QCOMPARE(GuiUtil::execDialogUntilFinished(settings), int(QDialog::Rejected));
        QVERIFY(!settings.isVisible());
        QVERIFY(!editor.isVisible());
        QCOMPARE(finished.size(), 1);
        QCOMPARE(qApp->palette(), originalPalette);
        QVERIFY(editor.savedThemeId().isEmpty());
    }
    void focusRectangleIsNotPaintedOverTheSelection()
    {
        HintOverrideProxyStyle style(QStyleFactory::create("Fusion"));
        QImage image(100, 30, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        const auto before = image;
        QStyleOptionFocusRect option;
        option.rect = image.rect();
        option.state = QStyle::State_Enabled | QStyle::State_HasFocus;
        QListWidget view;
        {
            QPainter painter(&image);
            style.drawPrimitive(QStyle::PE_FrameFocusRect, &option, &painter, view.viewport());
        }
        QCOMPARE(image, before);
    }
    void lumenSettingsGroupingKeepsMcpAsASeparatePage()
    {
        for (const auto* id : { "launcher-settings", "language-settings", "java-settings", "minecraft-settings", "updates-settings" })
            QVERIFY(LumenSettingsPage::containsSection(id));
        QVERIFY(!LumenSettingsPage::containsSection("mcp-settings"));
        QVERIFY(!LumenSettingsPage::containsSection("appearance-settings"));
        QVERIFY(!LumenSettingsPage::containsSection("lumen-background"));
        MCPSettingsPage mcp;
        QCOMPARE(mcp.id(), QString("mcp-settings"));
        QVERIFY(mcp.apply());
        QVERIFY(mcp.findChild<QLineEdit*>("mcpEndpoint")->isReadOnly());
        QCOMPARE(mcp.findChildren<QComboBox*>().size(), 5);
    }
    void globalProgressIsContinuousBoundedAndMonotonic()
    {
        OverallProgress progress;
        auto current = std::make_shared<TaskStepProgress>();
        current->state = TaskStepState::Running;
        current->current = 50;
        current->total = 100;
        QCOMPARE(progress.update(4, 5, { current }), 900);
        // A new small file must not reset the whole download to zero.
        current->current = 1;
        QCOMPARE(progress.update(4, 5, { current }), 900);
        QCOMPARE(progress.update(5, 5, {}), 999);
        QCOMPARE(progress.update(0, 0, {}), 999);
        progress.reset();
        QCOMPARE(progress.value(), 0);
    }
    void fileProgressDoesNotCreateWidgetsOrResizeTheDialog()
    {
        ProgressDialog dialog;
        const auto before = dialog.size();
        for (int i = 0; i < 1000; ++i) {
            TaskStepProgress step;
            step.current = i;
            step.total = 1000;
            dialog.changeStepProgress(step);
            dialog.changeProgress(i, 1000);
        }
        QCOMPARE(dialog.findChildren<QProgressBar*>().size(), 1);
        QCOMPARE(dialog.size(), before);
    }
    void progressDialogShowsTheCombinedFractionAndOnlyCompletesOnSuccess()
    {
        if (QGuiApplication::platformName() != "offscreen")
            QSKIP("Visible dialog rendering uses the offscreen platform only");
        const auto oldPalette = qApp->palette();
        const auto oldSheet = qApp->styleSheet();
        const auto restore = qScopeGuard([&] { qApp->setStyleSheet(oldSheet); qApp->setPalette(oldPalette); });
        qApp->setPalette(LumenThemeData().palette());
        qApp->setStyleSheet(LumenThemeData().styleSheet());
        LumenTranslator translator(std::make_unique<CatalogTranslator>("ru"));
        QCoreApplication::installTranslator(&translator);
        const auto language = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
        ProgressDialog dialog;
        dialog.showSkipButton();
        AppearanceProgressTask task;
        int duringValue = -1;
        QString percentage;
        QString details;
        QPixmap screenshot;
        QTimer::singleShot(250, &dialog, [&] {
            duringValue = dialog.findChild<QProgressBar*>("globalProgressBar")->value();
            percentage = dialog.findChild<QLabel*>("globalPercentageLabel")->text();
            details = dialog.findChild<QLabel*>("globalStatusDetailsLabel")->text();
            screenshot = dialog.grab();
            task.finish();
        });
        QCOMPARE(dialog.execWithTask(&task), int(QDialog::Accepted));
        QCOMPARE(duringValue, 900);
        QCOMPARE(percentage, QString("90%"));
        QVERIFY(details.contains(QStringLiteral("1500")));
        QCOMPARE(dialog.findChild<QProgressBar*>("globalProgressBar")->value(), 1000);
        QCOMPARE(dialog.findChild<QLabel*>("globalPercentageLabel")->text(), QString("100%"));
        const auto output = qEnvironmentVariable("LUMEN_PROGRESS_SCREENSHOT");
        if (!output.isEmpty())
            QVERIFY(screenshot.save(output));
    }
    void splitMenuButtonStaysInsideItsRoundedOutline()
    {
        const auto oldPalette = qApp->palette();
        const auto oldSheet = qApp->styleSheet();
        const auto restore = qScopeGuard([&] { qApp->setStyleSheet(oldSheet); qApp->setPalette(oldPalette); });
        for (int fontSize : { 10, 14, 20 }) {
            LumenThemeData theme;
            theme.fontSize = fontSize;
            qApp->setPalette(theme.palette());
            qApp->setStyleSheet(theme.styleSheet());
            QToolButton button;
            QMenu menu;
            menu.addAction("Offline");
            button.setText(QStringLiteral("Запустить"));
            button.setPopupMode(QToolButton::MenuButtonPopup);
            button.setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            button.setMenu(&menu);
            button.ensurePolished();
            button.resize(button.sizeHint().expandedTo(QSize(156, 32)));
            QStyleOptionToolButton option;
            option.initFrom(&button);
            option.rect = button.rect();
            option.features = QStyleOptionToolButton::MenuButtonPopup | QStyleOptionToolButton::HasMenu;
            option.subControls = QStyle::SC_ToolButton | QStyle::SC_ToolButtonMenu;
            const auto arrow = button.style()->subControlRect(QStyle::CC_ToolButton, &option, QStyle::SC_ToolButtonMenu, &button);
            const auto body = button.style()->subControlRect(QStyle::CC_ToolButton, &option, QStyle::SC_ToolButton, &button);
            QVERIFY2(button.rect().contains(arrow), qPrintable(QString::number(fontSize)));
            QVERIFY(arrow.width() >= 18);
            QVERIFY(body.width() >= button.fontMetrics().horizontalAdvance(button.text()));
            if (fontSize == 10 && QGuiApplication::platformName() == "offscreen") {
                const auto output = qEnvironmentVariable("LUMEN_SPLIT_BUTTON_SCREENSHOT");
                if (!output.isEmpty())
                    QVERIFY(button.grab().save(output));
            }
        }
    }
    void wallpaperSettingsNeverChangeCatSettings()
    {
        QTemporaryDir directory;
        INISettingsObject settings(directory.filePath("test.cfg"));
        const auto defaults = WallpaperConfig::defaults();
        for (auto it = defaults.cbegin(); it != defaults.cend(); ++it)
            settings.registerSetting(it.key(), it.value());
        settings.registerSetting("TheCat", false);
        settings.registerSetting("EnableCat", true);
        settings.registerSetting("BackgroundCat", "maxwell-christmas-gif");
        BackgroundSettingsWidget widget(&settings);
        auto* mode = widget.findChild<QComboBox*>("backgroundMode");
        mode->setCurrentIndex(mode->findData("color"));
        widget.findChild<QLineEdit*>("backgroundColor")->setText("#304050");
        widget.findChild<QSpinBox*>("backgroundDim")->setValue(0);
        QVERIFY(widget.applySettings().has_value());
        QCOMPARE(settings.get("TheCat").toBool(), false);
        QCOMPARE(settings.get("EnableCat").toBool(), true);
        QCOMPARE(settings.get("BackgroundCat").toString(), QString("maxwell-christmas-gif"));
        QCOMPARE(WallpaperConfig::read(&settings).mode, QString("color"));
    }
    void wallpaperCoverCropsInsteadOfDistorting()
    {
        const auto [source, target] = WallpaperPainter::layout(QSize(2000, 1000), QRect(0, 0, 400, 400), "cover");
        QCOMPARE(source.size(), QSize(1000, 1000));
        QCOMPARE(target.size(), QSize(400, 400));
        const auto contain = WallpaperPainter::layout(QSize(2000, 1000), QRect(0, 0, 400, 400), "contain");
        QCOMPARE(contain.second.size(), QSize(400, 200));
        QCOMPARE(contain.second.center(), QPoint(199, 199));
    }
    void wallpaperDecodeIsBoundedAndDisabledLayerIsReleased()
    {
        QTemporaryDir directory;
        QImage image(3200, 1800, QImage::Format_RGB32);
        image.fill(QColor("#446688"));
        const auto file = directory.filePath("wallpaper.png");
        QVERIFY(image.save(file));
        WallpaperConfig config;
        config.mode = "image";
        config.image = file;
        config.dim = 0;
        WallpaperPainter painter;
        QVERIFY(painter.setConfig(config).has_value());
        QVERIFY(painter.decodedSize().width() <= 2560);
        QImage output(400, 300, QImage::Format_RGB32);
        output.fill(Qt::black);
        {
            QPainter canvas(&output);
            painter.paint(&canvas, output.rect(), LumenThemeData().palette());
        }
        QCOMPARE(output.pixelColor(200, 150), QColor("#446688"));
        config.mode = "theme";
        QVERIFY(painter.setConfig(config).has_value());
        QVERIFY(painter.decodedSize().isEmpty());
    }
    void renderSeparateEditor()
    {
        if (QGuiApplication::platformName() != "offscreen")
            QSKIP("Editor screenshot is only rendered on the offscreen platform");
        QTemporaryDir directory;
        const auto previousPalette = qApp->palette();
        const auto previousStyleSheet = qApp->styleSheet();
        const auto restore = qScopeGuard([previousPalette, previousStyleSheet] {
            qApp->setStyleSheet(previousStyleSheet);
            qApp->setPalette(previousPalette);
        });
        qApp->setPalette(LumenThemeData().palette());
        qApp->setStyleSheet(LumenThemeData().styleSheet());
        LumenTranslator translator(std::make_unique<CatalogTranslator>("ru"));
        QCoreApplication::installTranslator(&translator);
        const auto language = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
        ThemeEditorDialog editor({}, directory.path());
        editor.show(); // offscreen only; never opens a desktop window
        QApplication::processEvents();
        const auto screenshot = editor.grab();
        QVERIFY(!screenshot.isNull());
        const auto output = qEnvironmentVariable("LUMEN_APPEARANCE_SCREENSHOT");
        if (!output.isEmpty())
            QVERIFY(screenshot.save(output));
        editor.close();
    }
    void setupWizardUsesApplicationChrome()
    {
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() != "windows")
            QSKIP("Wizard chrome verification runs separately with a hidden Windows widget");
        const auto oldPalette = qApp->palette();
        const auto oldSheet = qApp->styleSheet();
        const auto restore = qScopeGuard([&] { qApp->setPalette(oldPalette); qApp->setStyleSheet(oldSheet); });
        const LumenThemeData definition;
        qApp->setPalette(definition.palette());
        qApp->setStyleSheet(definition.styleSheet());
        WindowTheme theme;
        theme.setColors(definition.colors["titleBar"], definition.colors["titleText"], definition.colors["border"]);
        SetupWizard wizard;
        auto* page = new QWizardPage(&wizard);
        page->setTitle(QStringLiteral("Язык"));
        auto* pageLayout = new QVBoxLayout(page);
        pageLayout->addWidget(new QLabel(QStringLiteral("Выберите язык интерфейса Lumen"), page));
        wizard.addPage(page);
        auto* pages = wizard.findChild<QWizard*>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(pages);
        pages->restart();
        wizard.ensurePolished();
        QApplication::processEvents();
        QVERIFY2(wizard.property("lumenAuxiliaryChrome").toBool(),
                 qPrintable(QString("Wizard has no application caption: type=%1 layout=%2")
                                .arg(int(wizard.windowType())).arg(wizard.layout() != nullptr)));
        QVERIFY(wizard.windowFlags().testFlag(Qt::FramelessWindowHint));
        QVERIFY(wizard.windowFlags().testFlag(Qt::NoDropShadowWindowHint));
        auto* titleBar = wizard.findChild<QWidget*>("lumenDialogTitleBar");
        QVERIFY(titleBar);
        QCOMPARE(wizard.layout()->menuBar(), titleBar);
        const auto hwnd = reinterpret_cast<HWND>(wizard.winId());
        QVERIFY(!IsWindowVisible(hwnd));
        QVERIFY(theme.applyTo(&wizard));
        BOOL nonClientRendering = TRUE;
        QCOMPARE(DwmGetWindowAttribute(hwnd, DWMWA_NCRENDERING_ENABLED, &nonClientRendering,
                                      sizeof(nonClientRendering)), HRESULT(S_OK));
        QCOMPARE(nonClientRendering, BOOL(FALSE));
        QImage rendered(wizard.size(), QImage::Format_ARGB32);
        rendered.fill(Qt::transparent);
        wizard.render(&rendered);
        const auto captionPoint = QPoint(wizard.width() / 2, titleBar->geometry().center().y());
        QCOMPARE(rendered.pixelColor(captionPoint), definition.colors["titleBar"]);
        theme.setColors(QColor("#17324d"), QColor("#ffffff"), QColor("#506070"));
        QEvent systemThemeChange(QEvent::ThemeChange);
        QCoreApplication::sendEvent(&wizard, &systemThemeChange);
        QApplication::processEvents();
        rendered.fill(Qt::transparent);
        wizard.render(&rendered);
        QCOMPARE(rendered.pixelColor(captionPoint), QColor("#17324d"));
        theme.setColors(definition.colors["titleBar"], definition.colors["titleText"], definition.colors["border"]);
        const auto output = qEnvironmentVariable("LUMEN_SETUP_WIZARD_SCREENSHOT");
        if (!output.isEmpty())
            QVERIFY(wizard.grab().save(output));
        QVERIFY(!wizard.isVisible());
        wizard.close();
#else
        QSKIP("Windows-only test");
#endif
    }
    void setupWizardFinishAndCloseReachTheDialogShell()
    {
        if (QGuiApplication::platformName() != "offscreen")
            QSKIP("Wizard interaction is tested offscreen, without opening desktop windows");
        SetupWizard finish;
        finish.addPage(new QWizardPage);
        QSignalSpy accepted(&finish, &QDialog::accepted);
        finish.show();
        QApplication::processEvents();
        auto* pages = finish.findChild<QWizard*>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(pages);
        QVERIFY(!pages->isWindow());
        QVERIFY(pages->button(QWizard::FinishButton)->isEnabled());
        pages->button(QWizard::FinishButton)->click();
        QCOMPARE(accepted.count(), 1);
        QCOMPARE(finish.result(), int(QDialog::Accepted));
        QVERIFY(!finish.isVisible());
        SetupWizard close;
        close.addPage(new QWizardPage);
        QSignalSpy rejected(&close, &QDialog::rejected);
        close.show();
        QApplication::processEvents();
        close.close();
        QCOMPARE(rejected.count(), 1);
        QCOMPARE(close.result(), int(QDialog::Rejected));
        QVERIFY(!close.isVisible());
    }
    void setupWizardLoginHidesAndRestoresTheShell()
    {
        if (QGuiApplication::platformName() != "offscreen")
            QSKIP("Login dialog interaction is tested offscreen, without accounts");
        SetupWizard wizard;
        auto* page = new LoginWizardPage;
        wizard.addPage(page);
        wizard.show();
        QApplication::processEvents();
        QCOMPARE(wizard.getCurrentBasePage(), page);
        bool promptWasVisible = false;
        bool shellWasHidden = false;
        QTimer::singleShot(0, &wizard, [&] {
            auto* prompt = wizard.findChild<ChooseOfflineNameDialog*>();
            promptWasVisible = prompt && prompt->isVisible();
            shellWasHidden = !wizard.isVisible();
            if (prompt)
                prompt->reject();
        });
        QVERIFY(QMetaObject::invokeMethod(page, "on_addOfflineButton_clicked", Qt::DirectConnection));
        QVERIFY(promptWasVisible);
        QVERIFY(shellWasHidden);
        QVERIFY(wizard.isVisible());
        QCOMPARE(wizard.getCurrentBasePage(), page);
        wizard.close();
    }
    void nativeTitlebarUsesThemeColors()
    {
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() != "windows")
            QSKIP("Native DWM verification runs separately with a hidden Windows widget");
        const auto oldPalette = qApp->palette();
        const auto oldSheet = qApp->styleSheet();
        const auto restore = qScopeGuard([&] { qApp->setPalette(oldPalette); qApp->setStyleSheet(oldSheet); });
        qApp->setPalette(LumenThemeData().palette());
        qApp->setStyleSheet(LumenThemeData().styleSheet());
        QWidget window;
        window.setWindowTitle("Lumen hidden titlebar test");
        window.setWindowIcon(QIcon(":/branding/lumen-icon.png"));
        const auto hwnd = reinterpret_cast<HWND>(window.winId());
        WindowTheme theme;
        theme.setColors(QColor("#123456"), QColor("#fedcba"), QColor("#334455"));
        // Caption/text/border colors are setter-only DWM attributes. Their
        // getters return E_INVALIDARG even after a successful set on Win11.
        QVERIFY2(theme.applyTo(&window), "Windows must accept all three explicit theme colors");
        BOOL dark = FALSE;
        QCOMPARE(DwmGetWindowAttribute(hwnd, 20, &dark, sizeof(dark)), HRESULT(S_OK));
        QCOMPARE(dark, BOOL(TRUE));
        const auto smallIcon = reinterpret_cast<HICON>(SendMessageW(hwnd, WM_GETICON, ICON_SMALL, 0));
        const auto largeIcon = reinterpret_cast<HICON>(SendMessageW(hwnd, WM_GETICON, ICON_BIG, 0));
        QVERIFY(smallIcon);
        QVERIFY(largeIcon);
        QVERIFY(smallIcon != largeIcon);
        auto alpha = [](HICON icon, int x, int y) {
            ICONINFO info{};
            if (!GetIconInfo(icon, &info))
                return -1;
            const auto cleanup = qScopeGuard([&info] { DeleteObject(info.hbmColor); DeleteObject(info.hbmMask); });
            BITMAP bitmap{};
            if (!GetObject(info.hbmColor, sizeof(bitmap), &bitmap))
                return -1;
            BITMAPINFO dib{};
            dib.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            dib.bmiHeader.biWidth = bitmap.bmWidth;
            dib.bmiHeader.biHeight = -bitmap.bmHeight;
            dib.bmiHeader.biPlanes = 1;
            dib.bmiHeader.biBitCount = 32;
            dib.bmiHeader.biCompression = BI_RGB;
            QImage image(bitmap.bmWidth, bitmap.bmHeight, QImage::Format_ARGB32);
            const auto dc = GetDC(nullptr);
            const auto rows = GetDIBits(dc, info.hbmColor, 0, bitmap.bmHeight, image.bits(), &dib, DIB_RGB_COLORS);
            ReleaseDC(nullptr, dc);
            return rows ? image.pixelColor(x * bitmap.bmWidth / 16, y * bitmap.bmHeight / 16).alpha() : -1;
        };
        const auto smallAlpha = alpha(smallIcon, 8, 2);
        QVERIFY(smallAlpha >= 0 && smallAlpha <= 3);
        QCOMPARE(alpha(largeIcon, 8, 2), 255);
        QVERIFY(!window.isVisible());
        QDialog auxiliary;
        auxiliary.setWindowTitle(QStringLiteral("Выполнение задачи"));
        auto* auxiliaryLayout = new QVBoxLayout(&auxiliary);
        auxiliaryLayout->addWidget(new QLabel("Hidden dialog test", &auxiliary));
        auxiliary.ensurePolished();
        QVERIFY(auxiliary.windowFlags().testFlag(Qt::NoDropShadowWindowHint));
        QVERIFY(auxiliary.windowFlags().testFlag(Qt::FramelessWindowHint));
        QVERIFY(auxiliary.findChild<QWidget*>("lumenDialogTitleBar"));
        QVERIFY(auxiliary.findChild<QToolButton*>("lumenDialogClose"));
        const auto dialogHwnd = reinterpret_cast<HWND>(auxiliary.winId());
        QVERIFY(theme.applyTo(&auxiliary));
        BOOL nonClientRendering = TRUE;
        QCOMPARE(DwmGetWindowAttribute(dialogHwnd, DWMWA_NCRENDERING_ENABLED, &nonClientRendering,
                                      sizeof(nonClientRendering)), HRESULT(S_OK));
        QCOMPARE(nonClientRendering, BOOL(FALSE));
        QVERIFY(!auxiliary.isVisible());
        auxiliary.resize(400, 180);
        QVERIFY(theme.applyTo(&auxiliary));
        QImage contour(auxiliary.size(), QImage::Format_ARGB32);
        contour.fill(Qt::transparent);
        auxiliary.render(&contour);
        for (int x : { 0, contour.width() / 2, contour.width() - 1 }) {
            QCOMPARE(contour.pixelColor(x, 0), QColor("#334455"));
            QCOMPARE(contour.pixelColor(x, contour.height() - 1), QColor("#334455"));
        }
        for (int y : { 0, contour.height() / 2, contour.height() - 1 }) {
            QCOMPARE(contour.pixelColor(0, y), QColor("#334455"));
            QCOMPARE(contour.pixelColor(contour.width() - 1, y), QColor("#334455"));
        }
        auto* titleBar = auxiliary.findChild<QWidget*>("lumenDialogTitleBar");
        auto* outline = auxiliary.findChild<QWidget*>("lumenDialogOutline");
        QVERIFY(titleBar && outline);
        QVERIFY(outline->testAttribute(Qt::WA_TransparentForMouseEvents));
        QVERIFY(!titleBar->styleSheet().contains("border-bottom"));
        const auto captionPoint = QPoint(auxiliary.width() / 2, titleBar->geometry().center().y());
        QCOMPARE(contour.pixelColor(captionPoint), QColor("#123456"));
        // A simulated OS-palette/theme change must not supply the caption or
        // border colors. Only the chosen application theme is authoritative.
        QPalette unrelatedSystemPalette;
        unrelatedSystemPalette.setColor(QPalette::Window, QColor("#0066cc"));
        unrelatedSystemPalette.setColor(QPalette::WindowText, QColor("#ffff00"));
        qApp->setPalette(unrelatedSystemPalette);
        const LumenThemeData appTheme;
        theme.setColors(appTheme.colors["titleBar"], appTheme.colors["titleText"], appTheme.colors["border"]);
        QEvent systemThemeChange(QEvent::ThemeChange);
        QCoreApplication::sendEvent(&auxiliary, &systemThemeChange);
        QApplication::processEvents();
        QVERIFY(theme.applyTo(&auxiliary));
        contour.fill(Qt::transparent);
        auxiliary.render(&contour);
        QCOMPARE(contour.pixelColor(captionPoint), QColor(Qt::black));
        for (int x = 0; x < contour.width(); ++x) {
            QCOMPARE(contour.pixelColor(x, 0), appTheme.colors["border"]);
            QCOMPARE(contour.pixelColor(x, contour.height() - 1), appTheme.colors["border"]);
        }
        for (int y = 0; y < contour.height(); ++y) {
            QCOMPARE(contour.pixelColor(0, y), appTheme.colors["border"]);
            QCOMPARE(contour.pixelColor(contour.width() - 1, y), appTheme.colors["border"]);
        }
        const auto output = qEnvironmentVariable("LUMEN_DIALOG_OUTLINE_SCREENSHOT");
        if (!output.isEmpty())
            QVERIFY(contour.save(output));
        QVERIFY(!auxiliary.isVisible());
        theme.setColors(QColor("#d0e0f0"), QColor("#102030"), QColor("#aabbcc"));
        QVERIFY(theme.applyTo(&window));
        QCOMPARE(DwmGetWindowAttribute(hwnd, 20, &dark, sizeof(dark)), HRESULT(S_OK));
        QCOMPARE(dark, BOOL(FALSE));
        QVERIFY(!window.isVisible());
#else
        QSKIP("Windows-only test");
#endif
    }
};

QTEST_MAIN(LumenAppearanceTest)
#include "LumenAppearance_test.moc"
