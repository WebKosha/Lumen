// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QAbstractItemModelTester>
#include "launch/LogModel.h"
#include "ui/widgets/ThumbnailCache.h"

class LumenMemoryTest : public QObject {
    Q_OBJECT
   private slots:
    void ringResizeKeepsNewestEntries()
    {
        LogModel model; QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setMaxLines(5);
        for (int n = 0; n < 4; ++n) model.append(MessageLevel::Info, QString::number(n));
        model.setMaxLines(2); QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.toPlainText(), QString("2\n3\n"));
        model.append(MessageLevel::Warning, "4");
        model.append(MessageLevel::Error, "5");
        QCOMPARE(model.previousLevel(), MessageLevel(MessageLevel::Error));
        QCOMPARE(model.toPlainText(), QString("4\n5\n"));
        model.setMaxLines(10); QCOMPARE(model.toPlainText(), QString("4\n5\n"));
        model.clear(); QCOMPARE(model.rowCount(), 0); QCOMPARE(model.toPlainText(), QString());
        model.append(MessageLevel::Info, "new"); QCOMPARE(model.toPlainText(), QString("new\n"));
    }
    void invalidLimitsCannotCauseDivisionByZero()
    {
        LogModel model; model.setMaxLines(0); QCOMPARE(model.getMaxLines(), 1);
        model.append(MessageLevel::Info, "one"); model.append(MessageLevel::Info, "two");
        QCOMPARE(model.toPlainText(), QString("two\n"));
    }
    void thumbnailsAreBoundedAndEvictedByRecency()
    {
        ThumbnailCache cache(1); QImage image(512, 256, QImage::Format_ARGB32); image.fill(Qt::red);
        cache.insert("a", image); cache.insert("b", image);
        QImage found; QVERIFY(cache.get("a", found));
        cache.insert("c", image); QVERIFY(cache.costKiB() <= 1024);
        QVERIFY(!cache.get("b", found)); QVERIFY(cache.get("a", found)); QVERIFY(cache.get("c", found));
        QImage enormous(1024, 1024, QImage::Format_ARGB32); cache.insert("too-large", enormous);
        QVERIFY(!cache.get("too-large", found)); QVERIFY(cache.costKiB() <= 1024);
    }
};

QTEST_GUILESS_MAIN(LumenMemoryTest)
#include "LumenMemory_test.moc"
