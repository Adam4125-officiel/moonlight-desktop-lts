#pragma once

#include <QByteArray>

#include <openssl/evp.h>

#include <memory>

// A key that only exists while the test runs
class TestKey
{
public:
    TestKey() : m_Key(EVP_PKEY_Q_keygen(nullptr, nullptr, "ED25519"), EVP_PKEY_free) {}

    QByteArray publicHex() const
    {
        QByteArray raw(32, 0);
        size_t size = 32;
        if (EVP_PKEY_get_raw_public_key(m_Key.get(), reinterpret_cast<unsigned char*>(raw.data()), &size) != 1) {
            qFatal("Could not export the test key");
        }
        return raw.toHex();
    }

    QByteArray sign(const QByteArray& message) const
    {
        QByteArray signature(64, 0);
        size_t size = 64;
        std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
        if (EVP_DigestSignInit(context.get(), nullptr, nullptr, nullptr, m_Key.get()) != 1 ||
            EVP_DigestSign(context.get(), reinterpret_cast<unsigned char*>(signature.data()), &size,
                           reinterpret_cast<const unsigned char*>(message.constData()),
                           static_cast<size_t>(message.size())) != 1) {
            qFatal("Could not sign with the test key");
        }
        return signature;
    }

private:
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> m_Key;
};
