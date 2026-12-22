#include "updatesignature.h"
#include "updatepubkeys.h"

#include <QCryptographicHash>

#include <openssl/err.h>
#include <openssl/evp.h>

#include <memory>

namespace {

bool isLowerHex(const QByteArray& text, int size)
{
    if (text.size() != size) {
        return false;
    }
    for (char c : text) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
            return false;
        }
    }
    return true;
}

// Anyone can forge signatures for a public key of small order, for example an all-zero one, and OpenSSL accepts such
// keys. A key is the little-endian y coordinate, with the sign of x in the top bit.
bool isSmallOrderOrNotCanonical(QByteArray key)
{
    // The y coordinates of all 8 points of small order
    static const char* const k_SmallOrder[] = {
        "0000000000000000000000000000000000000000000000000000000000000000",
        "0100000000000000000000000000000000000000000000000000000000000000",
        "26e8958fc2b227b045c3f489f2ef98f0d5dfac05d3c63339b13802886d53fc05",
        "c7176a703d4dd84fba3c0b760d10670f2a2053fa2c39ccc64ec7fd7792ac037a",
        "ecffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f",
    };

    key[31] = static_cast<char>(key[31] & 0x7f);
    const QByteArray hex = key.toHex();
    for (const char* smallOrder : k_SmallOrder) {
        if (hex == smallOrder) {
            return true;
        }
    }

    // y must be below 2^255 - 19, which is ed ff .. ff 7f
    return static_cast<unsigned char>(key[0]) >= 0xed && hex.mid(2) == QByteArray(60, 'f') + "7f";
}

bool verifyEd25519(const QByteArray& message, const QByteArray& signature, const QByteArray& key)
{
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> pkey(
        EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr,
                                    reinterpret_cast<const unsigned char*>(key.constData()),
                                    static_cast<size_t>(key.size())),
        EVP_PKEY_free);
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(), EVP_MD_CTX_free);

    // Only 1 means valid: errors are 0 or negative
    const bool valid = pkey && context &&
        EVP_DigestVerifyInit(context.get(), nullptr, nullptr, nullptr, pkey.get()) == 1 &&
        EVP_DigestVerify(context.get(),
                         reinterpret_cast<const unsigned char*>(signature.constData()),
                         static_cast<size_t>(signature.size()),
                         reinterpret_cast<const unsigned char*>(message.constData()),
                         static_cast<size_t>(message.size())) == 1;

    // Leftover errors would confuse the other users of OpenSSL on this thread
    ERR_clear_error();
    return valid;
}

}

bool updatesEnabled()
{
    return !parseUpdatePublicKey(UPDATE_PUBKEY_PRIMARY).isEmpty();
}

bool verifyUpdate(QIODevice& installer, const UpdateVersion& version, const QByteArray& signatureFile,
                  const QByteArray& primaryKeyHex, const QByteArray& recoveryKeyHex, QString* error)
{
    const QList<QByteArray> signatures = parseUpdateSignatures(signatureFile);
    if (signatures.isEmpty()) {
        *error = QStringLiteral("the signature file is malformed");
        return false;
    }

    const QByteArray hash = hashUpdateInstaller(installer);
    if (hash.isEmpty()) {
        *error = QStringLiteral("the installer could not be read");
        return false;
    }

    const QByteArray message = buildUpdateMessage(hash, version);
    for (const QByteArray& signature : signatures) {
        if (verifyUpdateMessage(message, signature, primaryKeyHex, recoveryKeyHex)) {
            error->clear();
            return true;
        }
    }

    *error = QStringLiteral("the signature does not match this installer and version");
    return false;
}

QByteArray hashUpdateInstaller(QIODevice& installer)
{
    // In text mode, reading would hide \r bytes from the hash
    if (!installer.isReadable() || installer.isTextModeEnabled() || installer.isSequential() || !installer.seek(0)) {
        return QByteArray();
    }

    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray buffer(64 * 1024, Qt::Uninitialized);
    qint64 size;
    while ((size = installer.read(buffer.data(), buffer.size())) > 0) {
        hash.addData(QByteArrayView(buffer.constData(), size));
    }
    return size == 0 ? hash.result().toHex() : QByteArray();
}

QByteArray buildUpdateMessage(const QByteArray& sha256Hex, const UpdateVersion& version)
{
    return "moonlight-desktop-lts-update-sig-v1\n"
           "sha256=" + sha256Hex + "\n"
           "version=" + version.toString().toLatin1() + "\n"
           "channel=" + version.channel().toLatin1() + "\n";
}

QList<QByteArray> parseUpdateSignatures(const QByteArray& signatureFile)
{
    constexpr int k_LineSize = 129;
    if (signatureFile.size() % k_LineSize != 0 || signatureFile.size() > 4 * k_LineSize) {
        return {};
    }

    QList<QByteArray> signatures;
    for (qsizetype start = 0; start < signatureFile.size(); start += k_LineSize) {
        const QByteArray hex = signatureFile.mid(start, k_LineSize - 1);
        if (!isLowerHex(hex, k_LineSize - 1) || signatureFile[start + k_LineSize - 1] != '\n') {
            return {};
        }
        signatures += QByteArray::fromHex(hex);
    }
    return signatures;
}

QByteArray parseUpdatePublicKey(const QByteArray& hex)
{
    if (!isLowerHex(hex, 64)) {
        return QByteArray();
    }
    const QByteArray key = QByteArray::fromHex(hex);
    return isSmallOrderOrNotCanonical(key) ? QByteArray() : key;
}

bool verifyUpdateMessage(const QByteArray& message, const QByteArray& signature,
                         const QByteArray& primaryKeyHex, const QByteArray& recoveryKeyHex)
{
    const QByteArray primaryKey = parseUpdatePublicKey(primaryKeyHex);
    if (primaryKey.isEmpty()) {
        return false;
    }
    if (verifyEd25519(message, signature, primaryKey)) {
        return true;
    }

    const QByteArray recoveryKey = parseUpdatePublicKey(recoveryKeyHex);
    return !recoveryKey.isEmpty() && verifyEd25519(message, signature, recoveryKey);
}
