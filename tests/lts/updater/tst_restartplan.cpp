#include "tst_restartplan.h"

#include "restartplan.h"

#include <QTest>

using namespace RestartPlan;

void TestRestartPlan::results_data()
{
    QTest::addColumn<quint32>("exitCode");
    QTest::addColumn<int>("result");
    QTest::newRow("installed") << 0u << int(Result::Installed);
    QTest::newRow("restart required") << 3010u << int(Result::WindowsMustRestart);
    QTest::newRow("restart required, HRESULT") << 0x80070BC2u << int(Result::WindowsMustRestart);
    QTest::newRow("restart started") << 1641u << int(Result::WindowsMustRestart);
    QTest::newRow("cancelled") << 1602u << int(Result::Cancelled);
    QTest::newRow("cancelled, HRESULT") << 0x80070642u << int(Result::Cancelled);
    QTest::newRow("failed") << 1603u << int(Result::Failed);
    QTest::newRow("newer version installed") << 0x80070666u << int(Result::Failed);
    QTest::newRow("killed") << 1u << int(Result::Failed);
    QTest::newRow("crashed") << 0xC0000005u << int(Result::Failed);
    QTest::newRow("other HRESULT") << 0x80040BC2u << int(Result::Failed);
}

void TestRestartPlan::results()
{
    QFETCH(quint32, exitCode);
    QTEST(int(resultOf(exitCode)), "result");
}

void TestRestartPlan::plans_data()
{
    // The situation: whether the session ends, the old Moonlight hangs, Moonlight is installed, and it runs
    QTest::addColumn<int>("result");
    QTest::addColumn<QList<bool>>("situation");
    QTest::addColumn<bool>("start");
    QTest::addColumn<int>("message");

    const QList<bool> normal = { false, false, true, false };
    const QList<bool> opened = { false, false, true, true };
    const QList<bool> missing = { false, false, false, false };
    const QList<bool> hanging = { false, true, true, true };
    QTest::newRow("installed") << int(Result::Installed) << normal << true << int(Message::None);
    QTest::newRow("installed, opened by hand") << int(Result::Installed) << opened << false << int(Message::None);
    QTest::newRow("installed, missing") << int(Result::Installed) << missing << false << int(Message::Broken);
    QTest::newRow("cancelled") << int(Result::Cancelled) << normal << true << int(Message::None);
    QTest::newRow("cancelled, opened by hand") << int(Result::Cancelled) << opened << false << int(Message::None);
    QTest::newRow("failed") << int(Result::Failed) << normal << true << int(Message::NotInstalled);
    QTest::newRow("failed, opened by hand") << int(Result::Failed) << opened << false << int(Message::NotInstalled);
    QTest::newRow("failed, missing") << int(Result::Failed) << missing << false << int(Message::Broken);
    QTest::newRow("installed, old one hangs") << int(Result::Installed) << hanging << false << int(Message::StillRuns);
    QTest::newRow("failed, old one hangs") << int(Result::Failed) << hanging << false << int(Message::StillRuns);
    for (const QList<bool>& situation : { normal, opened, missing, hanging }) {
        QTest::addRow("restart Windows %d%d%d", situation[1], situation[2], situation[3])
            << int(Result::WindowsMustRestart) << situation << false << int(Message::WindowsMustRestart);
    }

    // Nothing at all may happen at sign-out or shutdown
    for (const Result result : { Result::Installed, Result::WindowsMustRestart, Result::Cancelled, Result::Failed }) {
        for (int i = 0; i < 8; i++) {
            QTest::addRow("session ends %d %d", int(result), i)
                << int(result) << QList<bool>({ true, (i & 1) != 0, (i & 2) != 0, (i & 4) != 0 }) << false << int(Message::None);
        }
    }
}

void TestRestartPlan::plans()
{
    QFETCH(int, result);
    QFETCH(QList<bool>, situation);
    const Plan actual = plan(Result(result), Situation { situation[0], situation[1], situation[2], situation[3] });
    QTEST(actual.start, "start");
    QTEST(int(actual.message), "message");
}
