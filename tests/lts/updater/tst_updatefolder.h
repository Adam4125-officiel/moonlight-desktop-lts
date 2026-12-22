#pragma once

#include <QObject>

// The temporary download folders and the install folder comparison
class TestUpdateFolder : public QObject
{
    Q_OBJECT

private slots:
    void createsNewFolders();
    void removesOnlyOurFiles();
    void ignoresOtherFolders();
    void removesOldFolders();
    void insideFolder();
};
