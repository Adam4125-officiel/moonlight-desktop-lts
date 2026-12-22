#include "otpauth.h"

#include <QCryptographicHash>
#include <QList>
#include <QRandomGenerator>

#include <algorithm>

namespace
{
    constexpr int PIN_LENGTH = 4;
    constexpr int MIN_PASSPHRASE_BYTES = 4;
    constexpr int SALT_HEX_LENGTH = 32;

    bool isHexDigit(char c)
    {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    }
}

bool OtpAuth::isValidPin(const QString& pin)
{
    // Not QChar::isDigit(), which also accepts digits of other scripts
    return pin.size() == PIN_LENGTH && std::all_of(pin.begin(), pin.end(), [](QChar c) {
        return c >= QLatin1Char('0') && c <= QLatin1Char('9');
    });
}

bool OtpAuth::isValidPassphrase(const QString& passphrase)
{
    return passphrase.toUtf8().size() >= MIN_PASSPHRASE_BYTES;
}

QByteArray OtpAuth::createSessionId()
{
    return QByteArray::number(QRandomGenerator::system()->generate64(), 16).rightJustified(16, '0').toUpper();
}

QByteArray OtpAuth::compute(const QString& pin, const QByteArray& saltHex, const QString& passphrase)
{
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(pin.toUtf8());
    hash.addData(saltHex);
    hash.addData(passphrase.toUtf8());
    return hash.result().toHex().toUpper();
}

bool OtpAuth::appendToQuery(QByteArray& query, const QString& pin, const QString& passphrase)
{
    if (!isValidPin(pin) || !isValidPassphrase(passphrase)) {
        return false;
    }

    int phrases = 0;
    int salts = 0;
    QByteArray salt;
    const QList<QByteArray> params = query.split('&');
    for (const QByteArray& param : params) {
        if (param == "phrase=getservercert") {
            phrases++;
        }
        else if (param.startsWith("salt=")) {
            salt = param.mid(5);
            salts++;
        }
        else if (param.startsWith("otpauth=")) {
            return false;
        }
    }

    // A plain hex salt also means that the host sees the same text after URL decoding
    if (phrases != 1 || salts != 1 || salt.size() != SALT_HEX_LENGTH ||
            !std::all_of(salt.begin(), salt.end(), isHexDigit)) {
        return false;
    }

    query += "&otpauth=" + compute(pin, salt, passphrase);
    return true;
}
