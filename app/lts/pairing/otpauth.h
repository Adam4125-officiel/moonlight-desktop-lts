#pragma once

#include <QByteArray>
#include <QString>

// Client side of Apollo's one-time-PIN (OTP) pairing. Pure functions, tested in tests/lts/pairing.
// None of them log their arguments, and callers must not either: with a log of the salt and otpauth, a short
// passphrase can be guessed offline.
namespace OtpAuth
{
    // The host generates exactly 4 ASCII digits
    bool isValidPin(const QString& pin);

    // The host refuses passphrases shorter than 4 bytes of UTF-8. Nothing else is restricted or normalized.
    bool isValidPassphrase(const QString& passphrase);

    // A random uniqueid parameter for the pairing requests, in the form of Moonlight's own IDs. The host uses it only
    // to tell pairing sessions apart.
    QByteArray createSessionId();

    // Uppercase hex SHA-256 of pin + saltHex + passphrase. saltHex must be the exact text of the salt parameter:
    // the host hashes the text it received, so its letter case matters.
    QByteArray compute(const QString& pin, const QByteArray& saltHex, const QString& passphrase);

    // Adds otpauth to the query string of a getservercert request. Returns false and leaves the query unchanged if
    // the query is anything else or the PIN or passphrase is invalid. The request must not be sent then: without
    // otpauth the host would start a normal pairing.
    bool appendToQuery(QByteArray& query, const QString& pin, const QString& passphrase);
}
