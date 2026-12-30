// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QImage>
#include <QMediaPlayer>
#include <QMainWindow>
#include <QLineEdit>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QScrollArea>
#include <QMovie>
#include <QPainter>
#include <QSignalSpy>
#include <QScopeGuard>
#include <QTemporaryDir>
#include "settings/INISettingsObject.h"
#include "translations/CatalogTranslator.h"
#include "translations/LumenTranslator.h"
#include "ui/themes/AdaptiveTheme.h"
#include "ui/themes/ThemeManager.h"
#include "ui/themes/Wallpaper.h"
#include "ui/widgets/BackgroundSettingsWidget.h"
#include "ui/dialogs/BackgroundEditorDialog.h"
#include "ui_AppearanceWidget.h"
#include "ui_MainWindow.h"

class LumenWallpaperTest : public QObject {
    Q_OBJECT
   private:
    static void registerDefaults(SettingsObject& settings)
    {
        const auto defaults = WallpaperConfig::defaults();
        for (auto it = defaults.cbegin(); it != defaults.cend(); ++it)
            settings.registerSetting(it.key(), it.value());
    }
    static QString fixture(const QString& name)
    {
        return QDir(QFINDTESTDATA("testdata/LumenWallpaper")).filePath(name);
    }

   private slots:
    void initTestCase()
    {
        Q_INIT_RESOURCE(lumen);
        Q_INIT_RESOURCE(multimc);
        Q_INIT_RESOURCE(flat);
        Q_INIT_RESOURCE(flat_white);
        Q_INIT_RESOURCE(backgrounds);
    }
    void settingsRoundTripAndAutoColorsAreOptIn()
    {
        QTemporaryDir dir;
        INISettingsObject settings(dir.filePath("test.cfg"));
        registerDefaults(settings);
        QVERIFY(!WallpaperConfig::read(&settings).autoTheme);
        WallpaperConfig config;
        config.mode = "video";
        config.image = fixture("colors.mp4");
        config.autoTheme = true;
        config.write(&settings);
        const auto read = WallpaperConfig::read(&settings);
        QCOMPARE(read.mode, QString("video"));
        QCOMPARE(read.image, config.image);
        QVERIFY(read.autoTheme);
        QVERIFY(read.validate().has_value());
        config.mode = "gif";
        config.image = fixture("colors.gif");
        config.write(&settings);
        QCOMPARE(WallpaperConfig::read(&settings).mode, QString("gif"));
    }
    void missingRemoteAndWrongMediaAreRejected()
    {
        WallpaperConfig config;
        config.mode = "video";
        for (const auto* file : { "https://example.invalid/video.mp4", "missing.mp4", "file:///tmp/video.mp4" }) {
            config.image = file;
            QVERIFY(!config.validate());
        }
        config.mode = "gif";
        config.image = fixture("colors.mp4");
        QVERIFY(!config.validate());
        config.mode = "unsupported";
        QVERIFY(!config.validate());
    }
    void gifLoopsWithoutAnUnboundedFrameCache()
    {
        WallpaperConfig config;
        config.mode = "gif";
        config.image = fixture("colors.gif");
        config.autoTheme = true;
        WallpaperPainter player;
        QSignalSpy frames(&player, &WallpaperPainter::frameUpdated);
        QSignalSpy colors(&player, &WallpaperPainter::colorSampled);
        QVERIFY(player.setConfig(config).has_value());
        player.setActive(true);
        QTRY_VERIFY_WITH_TIMEOUT(frames.size() > 10, 5000);
        QVERIFY(player.lastError().isEmpty());
        QVERIFY(player.isPlaying());
        auto* movie = player.findChild<QMovie*>();
        QVERIFY(movie);
        QCOMPARE(movie->cacheMode(), QMovie::CacheNone);
        QVERIFY(colors.size() > 0);
        player.setActive(false);
        QVERIFY(!player.isPlaying());
        QVERIFY(player.setConfig({}).has_value());
        QVERIFY(!player.findChild<QMovie*>());
        QVERIFY(player.decodedSize().isEmpty());
    }
    void videoIsSilentLoopsAndKeepsPlayingWithoutWindowFocus_data()
    {
        QTest::addColumn<QString>("file");
        QTest::newRow("mp4-h264") << "colors.mp4";
        QTest::newRow("webm-vp9") << "colors.webm";
    }
    void videoIsSilentLoopsAndKeepsPlayingWithoutWindowFocus()
    {
        QFETCH(QString, file);
        QWidget owner;
        WallpaperPainter player(&owner);
        WallpaperConfig config;
        config.mode = "video";
        config.image = fixture(file);
        config.autoTheme = true;
        config.dim = 0;
        QSignalSpy frames(&player, &WallpaperPainter::frameUpdated);
        QSignalSpy colors(&player, &WallpaperPainter::colorSampled);
        QSignalSpy errors(&player, &WallpaperPainter::playbackError);
        QSet<QRgb> decodedColors;
        connect(&player, &WallpaperPainter::frameUpdated, this, [&] {
            QImage image(160, 90, QImage::Format_RGB32);
            image.fill(Qt::black);
            QPainter painter(&image);
            player.paint(&painter, image.rect(), LumenThemeData().palette());
            decodedColors.insert(image.pixel(5, 5));
        });
        QVERIFY(player.setConfig(config).has_value());
        player.setActive(true);
        QTRY_VERIFY_WITH_TIMEOUT(frames.size() > 2 || !errors.isEmpty(), 15000);
        QVERIFY2(errors.isEmpty(), qPrintable(player.lastError()));
        QVERIFY(player.isPlaying());
        auto* media = player.findChild<QMediaPlayer*>();
        QVERIFY(media);
        QVERIFY(!media->audioOutput());
        QCOMPARE(media->activeAudioTrack(), -1);
        QCOMPARE(media->loops(), int(QMediaPlayer::Infinite));
        QCOMPARE(player.decodedSize(), QSize(160, 90));
        const auto before = frames.size();
        QEvent deactivate(QEvent::WindowDeactivate);
        QCoreApplication::sendEvent(&owner, &deactivate);
        // No window was ever shown. Playback must not depend on focus/visibility.
        QTRY_VERIFY_WITH_TIMEOUT(frames.size() > before + 10, 6000);
        QVERIFY(player.isPlaying());
        QVERIFY(!colors.isEmpty());
        QVERIFY(decodedColors.size() > 1);
        QImage image(320, 180, QImage::Format_RGB32);
        image.fill(Qt::black);
        { QPainter canvas(&image); player.paint(&canvas, image.rect(), LumenThemeData().palette()); }
        QVERIFY(image.pixelColor(160, 90).red() > 150);
        player.setActive(false);
        QTRY_VERIFY(!player.isPlaying());
        QVERIFY(player.setConfig({}).has_value());
        QVERIFY(!player.findChild<QMediaPlayer*>());
        QVERIFY(player.decodedSize().isEmpty());
    }
    void invalidVideoReportsAnErrorWithoutCrashing()
    {
        QTemporaryDir dir;
        QFile file(dir.filePath("broken.mp4"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("not a video");
        file.close();
        WallpaperConfig config;
        config.mode = "video";
        config.image = file.fileName();
        WallpaperPainter player;
        QSignalSpy errors(&player, &WallpaperPainter::playbackError);
        QVERIFY(player.setConfig(config).has_value());
        player.setActive(true);
        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty(), 10000);
        QVERIFY(!player.lastError().isEmpty());
        QVERIFY(!player.isPlaying());
    }
    void applyingOtherSettingsDoesNotRequireReplayingAnUnchangedVideo()
    {
        QTemporaryDir dir;
        INISettingsObject settings(dir.filePath("test.cfg"));
        registerDefaults(settings);
        WallpaperConfig config;
        config.mode = "video";
        config.image = fixture("colors.mp4");
        config.write(&settings);
        BackgroundSettingsWidget widget(&settings); // Appearance was not opened.
        QVERIFY(!widget.isVisible());
        QVERIFY(widget.applySettings().has_value());
        widget.findChild<QLineEdit*>("backgroundImage")->setText(fixture("colors.webm"));
        QVERIFY(!widget.applySettings()); // A new file must first decode a frame.
        QCOMPARE(WallpaperConfig::read(&settings).image, config.image);
    }
    void backgroundControlsEmitOnlyValidUnsavedPreviews()
    {
        QTemporaryDir directory;
        INISettingsObject settings(directory.filePath("settings.cfg"));
        registerDefaults(settings);
        BackgroundSettingsWidget controls(&settings);
        QSignalSpy changes(&controls, &BackgroundSettingsWidget::configurationChanged);
        WallpaperConfig config;
        config.mode = "color";
        config.color = QColor("#116688");
        controls.setConfig(config);
        QCOMPARE(changes.size(), 1);
        QCOMPARE(qvariant_cast<WallpaperConfig>(changes.last().first()).color, config.color);
        QCOMPARE(WallpaperConfig::read(&settings).mode, QString("theme"));
        changes.clear();
        controls.findChild<QLineEdit*>("backgroundColor")->setText("#zz");
        QCOMPARE(changes.size(), 0);
        QVERIFY(!controls.findChild<QLabel*>("backgroundError")->text().isEmpty());
        QCOMPARE(WallpaperConfig::read(&settings).mode, QString("theme"));
    }
    void backgroundEditorIsModelessKeepsSettingsAndCancelsWithoutSaving()
    {
        QTemporaryDir directory;
        INISettingsObject settings(directory.filePath("settings.cfg"));
        registerDefaults(settings);
        QWidget main;
        main.resize(800, 540);
        main.show();
        QDialog settingsWindow(&main);
        auto* text = new QLineEdit("unsaved", &settingsWindow);
        settingsWindow.show();
        const auto original = WallpaperConfig::read(&settings);
        BackgroundEditorDialog editor(&settings, original, &main);
        QSignalSpy previews(&editor, &BackgroundEditorDialog::previewRequested);
        editor.showAlongside(&main, &settingsWindow);
        QVERIFY(editor.isVisible() && !editor.isModal());
        QVERIFY(!settingsWindow.isVisible());
        auto* controls = editor.findChild<BackgroundSettingsWidget*>();
        auto changed = original;
        changed.mode = "color";
        changed.color = QColor("#44aacc");
        controls->setConfig(changed);
        QVERIFY(!previews.isEmpty());
        QCOMPARE(qvariant_cast<WallpaperConfig>(previews.last().first()).color, changed.color);
        editor.reject();
        QVERIFY(settingsWindow.isVisible());
        QCOMPARE(text->text(), QString("unsaved"));
        QCOMPARE(WallpaperConfig::read(&settings).mode, original.mode);
        QCOMPARE(WallpaperConfig::read(&settings).color, original.color);
        settingsWindow.reject();
    }
    void backgroundEditorSavesValidatedSettings()
    {
        QTemporaryDir directory;
        INISettingsObject settings(directory.filePath("settings.cfg"));
        registerDefaults(settings);
        BackgroundEditorDialog editor(&settings, WallpaperConfig::read(&settings));
        auto config = editor.config();
        config.mode = "color";
        config.color = QColor("#7755aa");
        config.dim = 35;
        editor.findChild<BackgroundSettingsWidget*>()->setConfig(config);
        editor.findChild<QPushButton*>("saveBackground")->click();
        QCOMPARE(editor.result(), int(QDialog::Accepted));
        QCOMPARE(WallpaperConfig::read(&settings).color, config.color);
        QCOMPARE(WallpaperConfig::read(&settings).dim, 35);
    }
    void pausedGifAdaptsImmediatelyWhenEnabledAndClearsWhenDisabled()
    {
        WallpaperConfig config;
        config.mode = "gif";
        config.image = fixture("colors.gif");
        WallpaperPainter painter;
        QSignalSpy samples(&painter, &WallpaperPainter::colorSampled);
        QVERIFY(painter.setConfig(config));
        QVERIFY(!painter.decodedSize().isEmpty());
        QVERIFY(!painter.isPlaying());
        config.autoTheme = true;
        QVERIFY(painter.setConfig(config));
        QCOMPARE(samples.size(), 1);
        QVERIFY(qvariant_cast<QColor>(samples.first().first()).isValid());
        config.autoTheme = false;
        QVERIFY(painter.setConfig(config));
        QCOMPARE(samples.size(), 2);
        QVERIFY(!qvariant_cast<QColor>(samples.last().first()).isValid());
    }
    void automaticColorsFollowSceneChangesWithoutUpdatingEveryFrame()
    {
        WallpaperPainter player;
        WallpaperConfig config;
        config.mode = "video";
        config.image = fixture("scenes.mp4");
        config.autoTheme = true;
        QSignalSpy colors(&player, &WallpaperPainter::colorSampled);
        QSignalSpy errors(&player, &WallpaperPainter::playbackError);
        QVERIFY(player.setConfig(config).has_value());
        player.setActive(true);
        QTRY_VERIFY_WITH_TIMEOUT(!colors.isEmpty() || !errors.isEmpty(), 15000);
        QVERIFY2(errors.isEmpty(), qPrintable(player.lastError()));
        const auto first = qvariant_cast<QColor>(colors.first().first());
        QVERIFY(first.red() > first.blue());
        QTRY_VERIFY_WITH_TIMEOUT(colors.size() >= 2 || !errors.isEmpty(), 6000);
        QVERIFY2(errors.isEmpty(), qPrintable(player.lastError()));
        const auto second = qvariant_cast<QColor>(colors.at(1).first());
        QVERIFY(second.blue() > second.red());
        QCOMPARE(colors.size(), 2);
        config.autoTheme = false;
        QVERIFY(player.setConfig(config).has_value());
        QVERIFY(player.isPlaying());
        player.setActive(false);
    }
    void adaptiveThemeIsReadableAndDoesNotChangeTheBase()
    {
        const LumenThemeData base;
        const auto original = base.encode();
        for (const auto& color : { QColor(Qt::red), QColor(Qt::green), QColor(Qt::blue), QColor(Qt::black), QColor(Qt::white) }) {
            QImage frame(48, 32, QImage::Format_RGB32);
            frame.fill(color);
            const auto sampled = AdaptiveTheme::sample(frame);
            QVERIFY(sampled.isValid());
            const auto theme = AdaptiveTheme::fromColor(base, sampled);
            QVERIFY(AdaptiveTheme::contrast(theme.colors["text"], theme.colors["panel"]) >= 4.5);
            QVERIFY(AdaptiveTheme::contrast(theme.colors["muted"], theme.colors["window"]) >= 4.5);
            QVERIFY(AdaptiveTheme::contrast(theme.colors["accentText"], theme.colors["accent"]) >= 4.5);
            QCOMPARE(theme.fontFamily, base.fontFamily);
            QCOMPARE(theme.radius, base.radius);
        }
        QCOMPARE(base.encode(), original);
        QVERIFY(!AdaptiveTheme::sample({}).isValid());
    }
    void mediaColorsCanBeRemovedWithoutSavingATheme()
    {
        QTemporaryDir dir;
        const auto cwd = QDir::currentPath();
        const auto oldPalette = qApp->palette();
        const auto oldStyle = qApp->styleSheet();
        const auto restore = qScopeGuard([&] { QDir::setCurrent(cwd); qApp->setPalette(oldPalette); qApp->setStyleSheet(oldStyle); });
        QVERIFY(QDir::setCurrent(dir.path()));
        ThemeManager manager;
        const auto original = manager.definitionForTheme("lumen").encode();
        manager.setMediaThemeColor(QColor("#4466cc"));
        QVERIFY(qApp->palette().window().color() != QColor(Qt::black));
        const auto effective = manager.effectiveDefinition("lumen");
        QCOMPARE(effective.palette(), qApp->palette());
        QVERIFY(effective.encode() != original);
        auto corrected = effective;
        corrected.colors["accent"] = QColor("#37aacc");
        const auto filename = dir.filePath("corrected-auto-theme.json");
        QVERIFY(corrected.save(filename));
        const auto reloaded = LumenThemeData::load(filename);
        QVERIFY(reloaded);
        QCOMPARE(reloaded->colors.value("accent"), QColor("#37aacc"));
        QCOMPARE(reloaded->colors.value("panel").name(), effective.colors.value("panel").name());
        manager.setThemeEditing(true);
        const auto preview = qApp->palette();
        manager.setMediaThemeColor(Qt::red);
        QCOMPARE(qApp->palette(), preview);
        manager.setThemeEditing(false);
        manager.setMediaThemeColor({});
        QCOMPARE(qApp->palette(), LumenThemeData().palette());
        QCOMPARE(manager.definitionForTheme("lumen").encode(), original);
        QVERIFY(QDir("themes").entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());
    }
    void appearanceContainsCatsAndMediaButNoIconPreview()
    {
        const auto oldPalette = qApp->palette();
        const auto oldStyle = qApp->styleSheet();
        const auto oldIconTheme = QIcon::themeName();
        const auto restore = qScopeGuard([&] {
            qApp->setPalette(oldPalette);
            qApp->setStyleSheet(oldStyle);
            QIcon::setThemeName(oldIconTheme);
        });
        qApp->setPalette(LumenThemeData().palette());
        qApp->setStyleSheet(LumenThemeData().styleSheet());
        QIcon::setThemeName("flat_white");
        LumenTranslator translator(std::make_unique<CatalogTranslator>("ru"));
        QCoreApplication::installTranslator(&translator);
        const auto language = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
        QTemporaryDir dir;
        INISettingsObject settings(dir.filePath("test.cfg"));
        registerDefaults(settings);
        QWidget form;
        Ui::AppearanceWidget ui;
        ui.setupUi(&form);
        ui.widgetStyleComboBox->addItem(QCoreApplication::translate("ThemeManager", "AMOLED (default)"), "lumen");
        ui.iconsComboBox->addItem("Material (White)", "flat_white");
        ui.catPackComboBox->addItem(QCoreApplication::translate("CatPack", "Lumen Cat"), "lumen-cat");
        ui.catOpacitySlider->setValue(100);
        ui.enableCatCheckBox->setChecked(true);
        ui.animationsCheckBox->setChecked(true);
        ui.fontSizeBox->setValue(10);
        auto* background = new BackgroundSettingsWidget(&settings, &form);
        ui.verticalLayout->insertWidget(1, background);
        QVERIFY(!form.findChild<QWidget*>("previewBox"));
        QVERIFY(!form.findChild<QWidget*>("consolePreview"));
        QVERIFY(form.findChild<QWidget*>("catPackComboBox"));
        QVERIFY(form.findChild<QWidget*>("showCatCheckBox"));
        QVERIFY(form.findChild<QWidget*>("animationsCheckBox"));
        auto* mode = form.findChild<QComboBox*>("backgroundMode");
        QVERIFY(mode->findData("gif") >= 0 && mode->findData("video") >= 0);
        auto* toggle = form.findChild<QCheckBox*>("backgroundAutoTheme");
        QVERIFY(toggle && !toggle->isChecked());
        mode->setCurrentIndex(mode->findData("gif"));
        QVERIFY(toggle->isEnabled());
        mode->setCurrentIndex(mode->findData("theme"));
        QVERIFY(!toggle->isEnabled());
        if (QGuiApplication::platformName() == "offscreen") {
            mode->setCurrentIndex(mode->findData("video"));
            form.findChild<QLineEdit*>("backgroundImage")->setText(fixture("colors.mp4"));
            QVERIFY(QMetaObject::invokeMethod(form.findChild<QLineEdit*>("backgroundImage"), "editingFinished"));
            form.resize(700, form.sizeHint().height());
            form.show();
            auto* player = background->findChild<WallpaperPainter*>();
            QVERIFY(player);
            QTRY_VERIFY_WITH_TIMEOUT(!player->decodedSize().isEmpty() || !player->lastError().isEmpty(), 10000);
            QVERIFY2(player->lastError().isEmpty(), qPrintable(player->lastError()));
            const auto output = qEnvironmentVariable("LUMEN_WALLPAPER_SETTINGS_SCREENSHOT");
            if (!output.isEmpty())
                QVERIFY(form.grab().save(output));
        }
    }
    void hidingTheCatButtonDoesNotLeaveASeparator()
    {
        QMainWindow window;
        Ui::MainWindow ui;
        ui.setupUi(&window);
        ui.actionCAT->setVisible(false);
        const auto actions = ui.mainToolBar->actions();
        const auto help = actions.indexOf(ui.actionHelpButton);
        const auto accounts = actions.indexOf(ui.actionAccountsButton);
        QVERIFY(help >= 0 && accounts > help);
        for (auto i = help + 1; i < accounts; ++i)
            QVERIFY(!actions[i]->isSeparator());
        if (QGuiApplication::platformName() == "offscreen") {
            window.setPalette(LumenThemeData().palette());
            window.setStyleSheet(LumenThemeData().styleSheet());
            window.resize(960, 360);
            window.show();
            QApplication::processEvents();
            const auto output = qEnvironmentVariable("LUMEN_CAT_TOOLBAR_SCREENSHOT");
            if (!output.isEmpty())
                QVERIFY(ui.mainToolBar->grab().save(output));
        }
    }
};

QTEST_MAIN(LumenWallpaperTest)
#include "LumenWallpaper_test.moc"
