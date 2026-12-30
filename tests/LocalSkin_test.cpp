// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QBuffer>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QAbstractItemView>
#include <QDir>
#include <QFile>
#include <QPushButton>
#include <QFontComboBox>
#include <QToolButton>
#include <QTemporaryDir>
#include <QScrollBar>
#include <QScrollArea>
#include <QLabel>
#include <QCheckBox>
#include <QGroupBox>
#include <QWheelEvent>
#include "minecraft/skins/LocalSkin.h"
#include "ui/dialogs/skins/LocalSkinCanvas.h"
#include "ui/dialogs/skins/LocalSkinDialog.h"
#include "ui/themes/LumenTheme.h"
#include "ui/themes/CustomFonts.h"
#include "ui/dialogs/ThemeEditorDialog.h"
#include "minecraft/skins/SkinLoaderArchive.h"
#include "translations/CatalogTranslator.h"

class LocalSkinTest : public QObject {
    Q_OBJECT
    static QByteArray png(const QImage& image) { QByteArray data;QBuffer buffer(&data);buffer.open(QIODevice::WriteOnly);image.save(&buffer,"PNG");return data; }
private slots:
    void boundedDecodeAndLegacyConversion()
    {
        QVERIFY(!LocalSkin::decode("not a png"));
        QVERIFY(!LocalSkin::decode(QByteArray(65537,'x')));
        QImage huge(128,128,QImage::Format_ARGB32);huge.fill(Qt::red);QVERIFY(!LocalSkin::decode(png(huge)));
        QImage legacy(64,32,QImage::Format_ARGB32);legacy.fill(Qt::red);legacy.setPixelColor(4,20,Qt::green);
        auto image=LocalSkin::decode(png(legacy));QVERIFY(image);QCOMPARE(image->size(),QSize(64,64));
        QCOMPARE(image->pixelColor(23,52),QColor(Qt::green));
        QCOMPARE(image->pixelColor(40,8).alpha(),0);
        QCOMPARE(image->pixelColor(63,31).alpha(),255);
        QCOMPARE(image->pixelColor(47,63).alpha(),255);
    }
    void immutablePngAndManifestRoundTrip()
    {
        QTemporaryDir directory;
        auto skin=LocalSkin::Skin{LocalSkin::blank(),true,true};skin.image.setPixelColor(8,8,Qt::red);
        QVERIFY(LocalSkin::save(directory.path(),skin));
        auto loaded=LocalSkin::read(directory.path());QVERIFY(loaded);QVERIFY(loaded->enabled);QVERIFY(loaded->slim);
        QCOMPARE(loaded->image.pixelColor(8,8),QColor(Qt::red));
        auto file=QDir(directory.path()).entryList({"*.png"},QDir::Files).first();
        QFile corrupt(directory.filePath(file));QVERIFY(corrupt.open(QIODevice::WriteOnly));corrupt.write("bad");corrupt.close();
        QVERIFY(!LocalSkin::read(directory.path()));
        QVERIFY(LocalSkin::save(directory.path(),{LocalSkin::blank(),false,false}));
        loaded=LocalSkin::read(directory.path());QVERIFY(loaded);QVERIFY(!loaded->enabled);
    }
    void snapshotDisabledNeverKeepsAnotherAccountsSkin()
    {
        QTemporaryDir source,game;
        QVERIFY(LocalSkin::save(source.path(),{LocalSkin::blank(),false,true}));
        QVERIFY(LocalSkin::prepare(source.path(),game.path(),true));
        const auto target=game.filePath("config/lumen-skins");
        QVERIFY(LocalSkin::read(target)->enabled);
        QVERIFY(LocalSkin::prepare(source.path(),game.path(),false));
        QVERIFY(!LocalSkin::read(target)->enabled);
    }
    void versionArchiveOnlyInstallsAnOptedInMatchingMod()
    {
        const auto path=qEnvironmentVariable("LUMEN_TEST_SKIN_ARCHIVE");
        if(path.isEmpty())QSKIP("Set LUMEN_TEST_SKIN_ARCHIVE to test the actual built archive");
        const auto archive=SkinLoaderArchive::open(path);QVERIFY2(archive,qPrintable(archive?QString():archive.error()));
        QVERIFY(archive->supports("1.12.2","forge"));QVERIFY(archive->supports("1.12.2","legacy-fabric"));
        QVERIFY(!archive->supports("1.12.2","neoforge"));
        QTemporaryDir cache,game;
        const auto args=archive->prepare("1.12.2","forge",cache.path(),game.path(),"11111111222233334444555555555555",true);
        QVERIFY2(args,qPrintable(args?QString():args.error()));
        QVERIFY(QFileInfo::exists(game.filePath("mods/lumen-local-skins.jar")));
        QVERIFY(args->contains("-Dlumen.skins.publish=true"));
        const auto before=QDir(game.filePath("mods")).entryList(QDir::Files);
        QVERIFY(!archive->prepare("1.12.2","neoforge",cache.path(),game.path(),"11111111222233334444555555555555",true));
        QCOMPARE(QDir(game.filePath("mods")).entryList(QDir::Files),before);
        // A previously installed, unmodified jar must be replaced at the next
        // launch so existing instances also receive the new pack metadata.
        QFile managed(game.filePath("mods/lumen-local-skins.jar"));
        QVERIFY(managed.open(QIODevice::ReadOnly));
        const auto original = managed.readAll();
        managed.close();
        QVERIFY(archive->prepare("1.21.1","forge",cache.path(),game.path(),"11111111222233334444555555555555",true));
        QVERIFY(managed.open(QIODevice::ReadOnly));
        const auto upgraded = managed.readAll();
        managed.close();
        QVERIFY(upgraded != original);
        QVERIFY(upgraded.contains("pack.mcmeta"));
        QFile receipt(game.filePath("config/lumen-skins/installed-mod.json"));
        QVERIFY(receipt.open(QIODevice::ReadOnly));
        QCOMPARE(QJsonDocument::fromJson(receipt.readAll()).object().value("sha256").toString(),
                 QString::fromLatin1(QCryptographicHash::hash(upgraded, QCryptographicHash::Sha256).toHex()));
        receipt.close();
        QFile edited(game.filePath("mods/lumen-local-skins.jar"));QVERIFY(edited.open(QIODevice::WriteOnly));edited.write("user-owned edited mod");edited.close();
        QVERIFY(!archive->prepare("1.12.2","forge",cache.path(),game.path(),"11111111222233334444555555555555",true));
        QVERIFY(edited.open(QIODevice::ReadOnly));QCOMPARE(edited.readAll(),QByteArray("user-owned edited mod"));
    }
    void fontSelectionHasAnArrowAndLocalImport()
    {
        QTemporaryDir root;
        ThemeEditorDialog dialog(LumenThemeData(),root.path());dialog.show();QApplication::processEvents();
        auto* fonts=dialog.findChild<QFontComboBox*>("themeFont");
        auto* arrow=dialog.findChild<QToolButton*>("themeFontPopup");
        auto* folder=dialog.findChild<QToolButton*>("themeFontImport");
        QVERIFY(fonts&&arrow&&folder);QVERIFY(!fonts->isEditable());
        QCOMPARE(arrow->arrowType(),Qt::DownArrow);QVERIFY(!folder->icon().isNull());
        const auto before=fonts->currentFont();
        const auto wheel=[](QWidget* target){
            const auto center=target->rect().center();
            QWheelEvent event(center,target->mapToGlobal(center),{},QPoint(0,-120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
            QCoreApplication::sendEvent(target,&event);
        };
        wheel(fonts);QCOMPARE(fonts->currentFont(),before);
        QTest::mouseClick(arrow,Qt::LeftButton);QApplication::processEvents();QVERIFY(fonts->view()->isVisible());
        fonts->view()->scrollTo(fonts->model()->index(0,0));
        const int scroll=fonts->view()->verticalScrollBar()->value();wheel(fonts->view()->viewport());
        QVERIFY(fonts->view()->verticalScrollBar()->value()>scroll);
        QTest::keyClick(fonts->view(),Qt::Key_Down);QTest::keyClick(fonts->view(),Qt::Key_Return);
        QVERIFY(!fonts->view()->isVisible());
        QFile invalid(root.filePath("bad.ttf"));QVERIFY(invalid.open(QIODevice::WriteOnly));invalid.write("not a font");invalid.close();
        QVERIFY(!CustomFonts::importFile(invalid.fileName(),root.filePath("_fonts")));
        const auto realFont=qEnvironmentVariable("LUMEN_TEST_FONT");
        if(!realFont.isEmpty()){
            const auto imported=CustomFonts::importFile(realFont,root.filePath("_fonts"));
            QVERIFY2(imported,qPrintable(imported?QString():imported.error()));QVERIFY(!imported->isEmpty());
            QCOMPARE(QDir(root.filePath("_fonts")).entryList(QDir::Files).size(),1);
            QVERIFY(CustomFonts::importFile(realFont,root.filePath("_fonts")));
            QCOMPARE(QDir(root.filePath("_fonts")).entryList(QDir::Files).size(),1);
            QFile source(realFont);QVERIFY(source.open(QIODevice::ReadOnly));
            QFile saved(root.filePath("_fonts/"+QDir(root.filePath("_fonts")).entryList(QDir::Files).first()));
            QVERIFY(saved.open(QIODevice::ReadOnly));QCOMPARE(saved.readAll(),source.readAll());
        }
        dialog.reject();
    }
    void cancelDoesNotCreateAnyFiles()
    {
        QTemporaryDir directory;
        LocalSkinDialog dialog(directory.filePath("skin"),"Tester");dialog.show();QApplication::processEvents();
        auto* cancel=dialog.findChild<QPushButton*>("localSkinCancel");QVERIFY(cancel);
        QTest::mouseClick(cancel,Qt::LeftButton);
        QVERIFY(!QFileInfo::exists(directory.filePath("skin")));
    }
    void controlsRemainReachableInSmallWindow()
    {
        QTemporaryDir directory;
        LocalSkinDialog dialog(directory.filePath("skin"),"Tester");
        dialog.resize(640,450);dialog.show();QApplication::processEvents();
        auto* scroll=dialog.findChild<QScrollArea*>("localSkinControls");
        auto* privacy=dialog.findChild<QLabel*>("localSkinPrivacy");
        QVERIFY(scroll&&privacy);QVERIFY(scroll->verticalScrollBar()->maximum()>0);
        scroll->ensureWidgetVisible(privacy);QApplication::processEvents();
        const auto top=privacy->mapTo(scroll->viewport(),QPoint(0,0));
        QVERIFY(top.y()>=0);QVERIFY(top.y()+privacy->height()<=scroll->viewport()->height());
        dialog.reject();QVERIFY(!QFileInfo::exists(directory.filePath("skin")));
    }
    void modelPaintUndoRotationAndThemes()
    {
        const auto oldPalette=qApp->palette();const auto oldStyle=qApp->styleSheet();
        for(const auto& theme : {LumenThemeData(),LumenThemeData::freesmTheme()}) {
            qApp->setPalette(theme.palette());qApp->setStyleSheet(theme.styleSheet());
            LocalSkinCanvas canvas;canvas.resize(600,600);canvas.setImage(LocalSkin::blank());canvas.show();QApplication::processEvents();
            std::optional<QPoint> pixel;QPoint point;
            for(int y=100;y<500&&!pixel;++y)for(int x=100;x<500;++x)if(auto p=canvas.texturePixel(QPoint(x,y));p){pixel=p;point={x,y};break;}
            QVERIFY(pixel);
            const auto before=canvas.image();canvas.setTool(LocalSkinCanvas::Tool::Brush);canvas.setColor(Qt::red);
            QTest::mouseClick(&canvas,Qt::LeftButton,Qt::NoModifier,point);
            QCOMPARE(canvas.image().pixelColor(*pixel),QColor(Qt::red));
            canvas.undo();QCOMPARE(canvas.image(),before);canvas.redo();QCOMPARE(canvas.image().pixelColor(*pixel),QColor(Qt::red));
            canvas.setFlat(true);canvas.resetView();QVERIFY(canvas.texturePixel({102,102}));
            canvas.setGrid(true);QVERIFY(!canvas.grab().isNull());
        }
        qApp->setPalette(oldPalette);qApp->setStyleSheet(oldStyle);
    }
    void hiddenPartsAndLayersAreNotPaintTargets()
    {
        using Part=LocalSkinCanvas::BodyPart;
        LocalSkinCanvas canvas;canvas.resize(640,640);canvas.setFlat(true);
        const auto original=canvas.image();canvas.setTool(LocalSkinCanvas::Tool::Brush);canvas.setColor(Qt::red);
        const auto point=[](int x,int y){return QPoint(qRound(12+(x+.5)*616/64.),qRound(12+(y+.5)*616/64.));};
        const auto arm=point(45,25),outerArm=point(45,41),torso=point(22,25);
        QCOMPARE(canvas.texturePixel(arm),std::optional<QPoint>(QPoint(45,25)));
        QTest::mouseClick(&canvas,Qt::LeftButton,Qt::NoModifier,torso);
        const auto painted=canvas.image();QVERIFY(painted!=original);
        canvas.setPartVisible(Part::RightArm,false);
        QVERIFY(!canvas.texturePixel(arm));QTest::mouseClick(&canvas,Qt::LeftButton,Qt::NoModifier,arm);
        QCOMPARE(canvas.image(),painted);
        canvas.setOverlay(true);QVERIFY(!canvas.texturePixel(outerArm));
        canvas.setPartVisible(Part::RightArm,true);QVERIFY(canvas.texturePixel(outerArm));
        canvas.setPartLayerVisible(Part::RightArm,true,false);QVERIFY(!canvas.texturePixel(outerArm));
        canvas.setOverlay(false);QVERIFY(canvas.texturePixel(arm));
        canvas.setShowBase(false);QVERIFY(!canvas.texturePixel(torso));
        canvas.setOverlay(true);QVERIFY(canvas.texturePixel(point(22,41)));
        canvas.setShowOverlay(false);QVERIFY(!canvas.texturePixel(point(22,41)));
        // Visibility changes and clicks on hidden texels do not pollute undo.
        QCOMPARE(canvas.image(),painted);canvas.undo();QCOMPARE(canvas.image(),original);
        canvas.redo();QCOMPARE(canvas.image(),painted);
    }
    void everyLimbCanBeIsolatedIn3D_data()
    {
        QTest::addColumn<bool>("slim");
        QTest::newRow("classic")<<false;QTest::newRow("slim")<<true;
    }
    void everyLimbCanBeIsolatedIn3D()
    {
        QFETCH(bool,slim);
        using Part=LocalSkinCanvas::BodyPart;
        LocalSkinCanvas canvas;canvas.resize(600,600);canvas.setSlim(slim);
        QImage opaque(64,64,QImage::Format_ARGB32);opaque.fill(Qt::blue);canvas.setImage(opaque);
        const auto hasTarget=[&]{
            for(int y=40;y<570;y+=16)for(int x=40;x<570;x+=16)if(canvas.texturePixel({x,y}))return true;
            return false;
        };
        for(int index=0;index<int(Part::Count);++index)canvas.setPartVisible(Part(index),false);
        QVERIFY(!hasTarget());
        for(int index=0;index<int(Part::Count);++index){
            const auto part=Part(index);canvas.setPartVisible(part,true);
            canvas.setOverlay(false);
            QVERIFY(!hasTarget()); // The opaque outer shell blocks base painting.
            canvas.setShowOverlay(false);QVERIFY(hasTarget());
            canvas.setPartLayerVisible(part,false,false);QVERIFY(!hasTarget());
            canvas.setPartLayerVisible(part,false,true);canvas.setShowOverlay(true);
            canvas.setOverlay(true);QVERIFY(hasTarget());
            canvas.setPartLayerVisible(part,true,false);QVERIFY(!hasTarget());
            canvas.setPartLayerVisible(part,true,true);canvas.setPartVisible(part,false);
        }
        QCOMPARE(canvas.image(),opaque);
    }
    void dialogVisibilityControlsRestoreWithoutEditingPng()
    {
        QTemporaryDir directory;LocalSkinDialog dialog(directory.filePath("skin"),"Tester");
        auto* canvas=dialog.findChild<LocalSkinCanvas*>();
        auto* parts=dialog.findChild<QGroupBox*>("localSkinParts");
        auto* base=dialog.findChild<QCheckBox*>("localSkinShowBase");
        auto* outer=dialog.findChild<QCheckBox*>("localSkinShowOverlay");
        auto* all=dialog.findChild<QPushButton*>("localSkinShowAll");
        QVERIFY(canvas&&parts&&base&&outer&&all);QCOMPARE(parts->findChildren<QCheckBox*>().size(),12);
        QVERIFY(parts->findChildren<QAbstractScrollArea*>().isEmpty());
        const auto original=canvas->image();
        for(int row=0;row<6;++row){
            auto* foundation=parts->findChild<QCheckBox*>("localSkinPartBase"+QString::number(row));
            auto* layer=parts->findChild<QCheckBox*>("localSkinPartOuter"+QString::number(row));
            auto* label=parts->findChild<QLabel*>("localSkinPartLabel"+QString::number(row));
            QVERIFY(foundation&&layer&&label);QVERIFY(label->wordWrap());
            QVERIFY(!parts->findChild<QCheckBox*>("localSkinPart"+QString::number(row)));
            const auto part=LocalSkinCanvas::BodyPart(row);layer->setChecked(false);
            QVERIFY(canvas->isPartVisible(part,false));QVERIFY(!canvas->isPartVisible(part,true));
            foundation->setChecked(false);QVERIFY(!canvas->isPartVisible(part,false));
        }
        base->setChecked(false);outer->setChecked(false);all->click();
        for(int row=0;row<6;++row)for(bool overlay:{false,true})QVERIFY(canvas->isPartVisible(LocalSkinCanvas::BodyPart(row),overlay));
        QCOMPARE(canvas->image(),original);dialog.reject();QVERIFY(!QFileInfo::exists(directory.filePath("skin")));
    }
    void visibilityGridHasNoClippedNamesOrNestedScrollbars_data()
    {
        QTest::addColumn<QString>("language");
        for(const auto* language:{"en_US","ru","uk"})QTest::newRow(language)<<QString(language);
    }
    void visibilityGridHasNoClippedNamesOrNestedScrollbars()
    {
        QFETCH(QString,language);CatalogTranslator translator(language);
        QCoreApplication::installTranslator(&translator);
        const auto oldStyle=qApp->styleSheet();qApp->setStyleSheet(LumenThemeData().styleSheet());
        const auto restore=qScopeGuard([&]{qApp->setStyleSheet(oldStyle);QCoreApplication::removeTranslator(&translator);});
        QTemporaryDir directory;LocalSkinDialog dialog(directory.path(),"Tester");
        dialog.resize(640,450);dialog.show();QApplication::processEvents();
        QCOMPARE(dialog.width(),640);
        auto* parts=dialog.findChild<QGroupBox*>("localSkinParts");
        auto* scroll=dialog.findChild<QScrollArea*>("localSkinControls");QVERIFY(parts&&scroll);
        QVERIFY(parts->findChildren<QAbstractScrollArea*>().isEmpty());
        QCOMPARE(scroll->horizontalScrollBar()->maximum(),0);
        for(int i=0;i<6;++i){
            auto* label=parts->findChild<QLabel*>("localSkinPartLabel"+QString::number(i));QVERIFY(label);
            const auto text=label->fontMetrics().boundingRect(QRect(0,0,label->width(),1000),Qt::TextWordWrap,label->text());
            QVERIFY2(text.height()<=label->height(),qPrintable(label->text()));
            QVERIFY(label->geometry().right()<parts->width());
        }
        dialog.reject();
    }
};
QTEST_MAIN(LocalSkinTest)
#include "LocalSkin_test.moc"
