#pragma once

#include "updateversion.h"

#include <QByteArray>
#include <QIODevice>

// Release signatures: Ed25519 over the message below, with the keys in updatepubkeys.h.
// See docs/lts/FEATURE-updater.md. scripts/lts/sign-release.sh is the other side.

// Whether this build has a valid primary key. Without one, no update can be verified.
bool updatesEnabled();

// Hashes the installer from its start and checks the signature file against the embedded keys. Pass the open handle
// that stays locked until the installer runs, not a second one. On failure, error says why, for the log.
bool verifyUpdate(QIODevice& installer, const UpdateVersion& version, const QByteArray& signatureFile, QString* error);

// ---- The parts of verifyUpdate(), for the unit tests only ----

bool verifyUpdateWithKeys(QIODevice& installer, const UpdateVersion& version, const QByteArray& signatureFile,
                          const QByteArray& primaryKeyHex, const QByteArray& recoveryKeyHex, QString* error);

// 64 lowercase hex characters, or empty if the device can't be read
QByteArray hashUpdateInstaller(QIODevice& installer);

QByteArray buildUpdateMessage(const QByteArray& sha256Hex, const UpdateVersion& version);

// The 64 signature bytes, or empty unless the file is exactly 128 lowercase hex characters and \n
QByteArray parseUpdateSignature(const QByteArray& signatureFile);

// The 32 key bytes, or empty if the key is malformed or unsafe
QByteArray parseUpdatePublicKey(const QByteArray& hex);

// Accepts a signature by either key, but nothing without a valid primary key
bool verifyUpdateMessage(const QByteArray& message, const QByteArray& signature,
                         const QByteArray& primaryKeyHex, const QByteArray& recoveryKeyHex);
