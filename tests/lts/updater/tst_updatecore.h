#pragma once

#include <QObject>

// Versions, release selection and signatures
class TestUpdateCore : public QObject
{
    Q_OBJECT

private slots:
    void validVersions();
    void invalidVersions_data();
    void invalidVersions();
    void tags();
    void versionOrder();

    void selectsHighestVersion();
    void channelRules();
    void neverSameOrLower();
    void skipsUnusableReleases_data();
    void skipsUnusableReleases();
    void ignoresUnrelatedFields();
    void rejectsBadJson();

    void messageBytes();
    void hashing();
    void acceptsEitherKey();
    void rejectsTamperedMessages();
    void rejectsUnusableKeys();
    void rejectsSmallOrderKeys();
    void signatureFileFormat();
    void keyRotation();
    void vectorFromScript();
    void embeddedKeys();
    void clearsOpenSslErrors();
};
