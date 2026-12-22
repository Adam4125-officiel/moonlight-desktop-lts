#pragma once

#include "updateversion.h"

#include <QByteArray>
#include <QIODevice>
#include <QList>

// Release signatures: Ed25519 over the message below, with the keys in updatepubkeys.h.
// See docs/lts/FEATURE-updater.md. scripts/lts/sign-release.sh is the other side.

// Whether this build has a valid primary key. Without one, no update can be verified.
bool updatesEnabled();

// Hashes the installer from its start and checks the signature file against the keys. One valid signature is enough. Pass the open handle that stays
// locked until the installer runs, not a second one. On failure, error says why, for the log.
//
// The app only calls this through UpdateLauncher::check(), with the embedded keys.
bool verifyUpdate(QIODevice& installer, const UpdateVersion& version, const QByteArray& signatureFile,
                  const QByteArray& primaryKeyHex, const QByteArray& recoveryKeyHex, QString* error);

// ---- The parts of verifyUpdate() ----

// 64 lowercase hex characters, or empty if the device can't be read
QByteArray hashUpdateInstaller(QIODevice& installer);

QByteArray buildUpdateMessage(const QByteArray& sha256Hex, const UpdateVersion& version);

// The signatures in the file, 64 bytes each. Empty unless the file has 1 to 4 lines, each of exactly 128 lowercase hex
// characters and \n: one bad line spoils the file.
//
// There are several while keys are being replaced, so that versions with the old and with the new keys accept the update.
QList<QByteArray> parseUpdateSignatures(const QByteArray& signatureFile);

// The 32 key bytes, or empty if the key is malformed or unsafe
QByteArray parseUpdatePublicKey(const QByteArray& hex);

// Accepts a signature by either key, but nothing without a valid primary key
bool verifyUpdateMessage(const QByteArray& message, const QByteArray& signature,
                         const QByteArray& primaryKeyHex, const QByteArray& recoveryKeyHex);
