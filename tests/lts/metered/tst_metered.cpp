#include <QtTest>

#include "meteredbitrate.h"

using namespace LtsMetered;

class TestMetered : public QObject
{
    Q_OBJECT

private slots:
    void lowBitrate_data()
    {
        QTest::addColumn<int>("normal");
        QTest::addColumn<int>("low");
        QTest::addColumn<int>("expected");

        QTest::newRow("a quarter") << 20000 << 0 << 5000;
        QTest::newRow("a quarter, rounded down") << 14999 << 0 << 3749;
        QTest::newRow("own value") << 20000 << 8000 << 8000;
        QTest::newRow("quarter below the minimum") << 1500 << 0 << 500;
        QTest::newRow("own value below the minimum") << 20000 << 100 << 500;
        QTest::newRow("own value above the normal one") << 10000 << 30000 << 10000;
        QTest::newRow("normal below the minimum") << 300 << 0 << 300;
        QTest::newRow("negative stored value") << 20000 << -1 << 5000;
    }

    void lowBitrate()
    {
        QFETCH(int, normal);
        QFETCH(int, low);
        QFETCH(int, expected);
        QCOMPARE(LtsMetered::lowBitrate(normal, low), expected);
    }

    void choice_data()
    {
        QTest::addColumn<int>("mode");
        QTest::addColumn<bool>("metered");
        QTest::addColumn<bool>("commandLine");
        QTest::addColumn<int>("expected");
        QTest::addColumn<bool>("tell");

        QTest::newRow("never") << int(Never) << false << false << 20000 << false;
        QTest::newRow("never, metered") << int(Never) << true << false << 20000 << false;
        QTest::newRow("on metered, not metered") << int(OnMetered) << false << false << 20000 << false;
        QTest::newRow("on metered, metered") << int(OnMetered) << true << false << 5000 << true;
        QTest::newRow("on metered, command line") << int(OnMetered) << true << true << 20000 << false;
        QTest::newRow("always") << int(Always) << false << false << 5000 << false;
        QTest::newRow("always, metered") << int(Always) << true << false << 5000 << false;
        QTest::newRow("always, command line") << int(Always) << false << true << 20000 << false;
        QTest::newRow("unknown stored mode") << 7 << true << false << 20000 << false;
    }

    void choice()
    {
        QFETCH(int, mode);
        QFETCH(bool, metered);
        QFETCH(bool, commandLine);
        QFETCH(int, expected);
        QFETCH(bool, tell);
        QCOMPARE(chooseBitrate(20000, 0, mode, metered, commandLine), expected);
        QCOMPARE(shouldTellUser(20000, 0, mode, metered, commandLine), tell);
    }

    // Nothing to announce if the stored low bitrate doesn't lower anything
    void noMessageWhenNotLowered()
    {
        QCOMPARE(chooseBitrate(5000, 9000, OnMetered, true, false), 5000);
        QVERIFY(!shouldTellUser(5000, 9000, OnMetered, true, false));
    }
};

QTEST_APPLESS_MAIN(TestMetered)
#include "tst_metered.moc"
