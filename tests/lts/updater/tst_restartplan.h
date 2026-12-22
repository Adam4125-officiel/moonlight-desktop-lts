#pragma once

#include <QObject>

// What MoonlightRestart.exe decides. The program itself runs in scripts/lts/test-coexistence.ps1.
class TestRestartPlan : public QObject
{
    Q_OBJECT

private slots:
    void results_data();
    void results();
    void plans_data();
    void plans();
};
