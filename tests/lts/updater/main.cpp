#include "tst_updatecore.h"
#include "tst_updatedownloader.h"

#include <QCoreApplication>
#include <QTest>

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    TestUpdateCore core;
    TestUpdateDownloader downloader;
    const int failures = QTest::qExec(&core, argc, argv) + QTest::qExec(&downloader, argc, argv);
    return failures ? 1 : 0;
}
