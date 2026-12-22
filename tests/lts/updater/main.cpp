#include "tst_ltsupdater.h"
#include "tst_restartplan.h"
#include "tst_updatecore.h"
#include "tst_updatedownloader.h"
#include "tst_updatefolder.h"
#ifdef Q_OS_WIN32
#include "tst_updatelauncher.h"
#endif

#include <QCoreApplication>
#include <QTest>

namespace {

template<typename T>
bool run(int argc, char* argv[])
{
    T test;
    return QTest::qExec(&test, argc, argv) == 0;
}

}

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    bool passed = run<TestUpdateCore>(argc, argv);
    passed &= run<TestUpdateDownloader>(argc, argv);
    passed &= run<TestUpdateFolder>(argc, argv);
    passed &= run<TestLtsUpdater>(argc, argv);
    passed &= run<TestRestartPlan>(argc, argv);
#ifdef Q_OS_WIN32
    passed &= run<TestUpdateLauncher>(argc, argv);
#endif
    return passed ? 0 : 1;
}
