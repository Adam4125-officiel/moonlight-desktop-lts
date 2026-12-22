#include "tst_updatecore.h"

#include "testkey.h"
#include "updatepubkeys.h"
#include "updaterelease.h"
#include "updatesignature.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryFile>
#include <QTest>

#include <openssl/err.h>
#include <openssl/evp.h>

#include <functional>
#include <memory>

namespace {

UpdateVersion version(const char* text)
{
    const auto parsed = UpdateVersion::parse(text);
    if (!parsed) {
        qFatal("Invalid version in a test: %s", text);
    }
    return *parsed;
}

const QString k_DownloadUrl = "https://github.com/Adam4125-officiel/moonlight-desktop-lts/releases/download/";

QJsonObject asset(const QString& tag, const QString& name, qint64 size)
{
    return { { "name", name }, { "size", size }, { "browser_download_url", k_DownloadUrl + tag + "/" + name } };
}

QJsonObject release(const QString& tag)
{
    const QString installer = "MoonlightDesktopLTS-Setup-" + tag.mid(1) + ".exe";
    return {
        { "tag_name", tag },
        { "draft", false },
        { "prerelease", false },
        { "assets", QJsonArray { asset(tag, "SHA256SUMS.txt", 400),
                                 asset(tag, installer, 90000000),
                                 asset(tag, installer + ".sig", 129) } }
    };
}

QByteArray json(const QJsonArray& releases)
{
    return QJsonDocument(releases).toJson();
}

// The selected version, or an empty string
QString selected(const QJsonArray& releases, const char* running)
{
    const auto selection = selectUpdate(json(releases), version(running));
    return selection.release ? selection.release->version.toString() : QString();
}

// Changes one field of one asset. Index 1 is the installer and 2 the signature.
QJsonObject withAssetField(QJsonObject object, int index, const QString& field, const QJsonValue& value)
{
    QJsonArray assets = object["assets"].toArray();
    QJsonObject changed = assets[index].toObject();
    changed[field] = value;
    assets[index] = changed;
    object["assets"] = assets;
    return object;
}

// What OpenSSL alone says about a signature
bool opensslAccepts(const QByteArray& message, const QByteArray& signature, const QByteArray& key)
{
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> pkey(
        EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, reinterpret_cast<const unsigned char*>(key.data()), 32),
        EVP_PKEY_free);
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    const bool valid = pkey && EVP_DigestVerifyInit(context.get(), nullptr, nullptr, nullptr, pkey.get()) == 1 &&
        EVP_DigestVerify(context.get(), reinterpret_cast<const unsigned char*>(signature.data()), 64,
                         reinterpret_cast<const unsigned char*>(message.data()),
                         static_cast<size_t>(message.size())) == 1;
    ERR_clear_error();
    return valid;
}

// Fails after the first read, like a file on a disconnected drive
class BrokenDevice : public QBuffer
{
protected:
    qint64 readData(char* data, qint64 maxSize) override
    {
        return m_Reads++ ? -1 : QBuffer::readData(data, qMin<qint64>(maxSize, 10));
    }

private:
    int m_Reads = 0;
};

}

// ---- Versions. The same cases are in scripts/lts/test-sign-release.sh ----

void TestUpdateCore::validVersions()
{
    for (const QString text : { "0.0.0", "1.0.0-rc.1", "1.0.0-rc.98", "1.0.0", "255.255.654", "255.255.655-rc.35",
                                "10.20.30-rc.40" }) {
        const auto parsed = UpdateVersion::parse(text);
        QVERIFY2(parsed, qPrintable(text));
        QCOMPARE(parsed->toString(), text);
        QCOMPARE(parsed->tag(), "v" + text);
        QCOMPARE(parsed->isRc(), text.contains("rc"));
        QCOMPARE(parsed->channel(), QString(text.contains("rc") ? "rc" : "stable"));
    }
}

void TestUpdateCore::invalidVersions_data()
{
    QTest::addColumn<QString>("text");
    for (const char* text : { "", "1", "1.0", "1.0.0.0", "v1.0.0", " 1.0.0", "1.0.0 ", "1.0.0\n", "1.0.0\nchannel=rc",
                              "1.0.0-rc", "1.0.0-rc.", "1.0.0-rc1", "1.0.0-RC.1", "1.0.0-beta.1", "1.0.0-rc.0",
                              "1.0.0-rc.99", "1.0.0-rc.100", "1.0.0-rc.01", "1.0.0-rc.1.1", "1.0.0-rc.1-rc.1",
                              "1.0.0+1", "01.0.0", "1.00.0", "1.0.01", "-1.0.0", "+1.0.0", "1..0", "256.0.0",
                              "1.256.0", "1.0.655", "1.0.655-rc.36", "1.0.656-rc.1", "99999999999.0.0",
                              "1.0.0-rc.a", "1.0.:", "1.0./", "4294967297.0.0", "1.0.18446744073709551617", "1.0.0-rc.4294967297" }) {
        QTest::newRow(text) << QString(text);
    }
    QTest::newRow("NUL") << QString("1.0.0").append(QChar(0));
    QTest::newRow("Arabic digit") << QString("1.0.").append(QChar(0x0661));
    QTest::newRow("full width digit") << QString("1.0.").append(QChar(0xff11));
}

void TestUpdateCore::invalidVersions()
{
    QFETCH(QString, text);
    QVERIFY(!UpdateVersion::parse(text));
    QVERIFY(!UpdateVersion::parseTag("v" + text));
}

void TestUpdateCore::tags()
{
    QCOMPARE(UpdateVersion::parseTag("v1.2.3-rc.4")->toString(), "1.2.3-rc.4");
    QCOMPARE(UpdateVersion::parseTag("v1.2.3")->toString(), "1.2.3");
    for (const char* tag : { "", "v", "1.2.3", "V1.2.3", "vv1.2.3", " v1.2.3", "v1.2.3/../v1.2.4", "refs/tags/v1.2.3" }) {
        QVERIFY2(!UpdateVersion::parseTag(tag), tag);
    }
}

void TestUpdateCore::versionOrder()
{
    const char* const sorted[] = { "0.9.9", "1.0.0-rc.1", "1.0.0-rc.2", "1.0.0-rc.10", "1.0.0-rc.98", "1.0.0",
                                   "1.0.1-rc.1", "1.0.1", "1.0.10", "1.1.0-rc.1", "1.9.0", "1.10.0", "2.0.0-rc.1",
                                   "2.0.0", "10.0.0" };
    const int count = static_cast<int>(std::size(sorted));
    for (int i = 0; i < count; i++) {
        for (int j = 0; j < count; j++) {
            QCOMPARE(version(sorted[i]) < version(sorted[j]), i < j);
            QCOMPARE(version(sorted[i]) == version(sorted[j]), i == j);
        }
    }
}

// ---- Release selection ----

void TestUpdateCore::selectsHighestVersion()
{
    const QStringList tags = { "v1.0.1", "v1.0.10", "v1.0.9", "v1.0.2-rc.1" };
    for (int first = 0; first < tags.size(); first++) {
        QJsonArray releases;
        for (int i = 0; i < tags.size(); i++) {
            releases.append(release(tags[(first + i) % tags.size()]));
        }
        QCOMPARE(selected(releases, "1.0.0"), "1.0.10");
    }

    const auto selection = selectUpdate(json({ release("v1.1.0-rc.2") }), version("1.0.0-rc.1"));
    QVERIFY(selection.release);
    QVERIFY(selection.details.isEmpty());
    const QString installer = "MoonlightDesktopLTS-Setup-1.1.0-rc.2.exe";
    QCOMPARE(selection.release->installerName, installer);
    QCOMPARE(selection.release->installerUrl, QUrl(k_DownloadUrl + "v1.1.0-rc.2/" + installer));
    QCOMPARE(selection.release->installerSize, 90000000);
    QCOMPARE(selection.release->signatureUrl, QUrl(k_DownloadUrl + "v1.1.0-rc.2/" + installer + ".sig"));
    QCOMPARE(selection.release->pageUrl,
             QUrl("https://github.com/Adam4125-officiel/moonlight-desktop-lts/releases/tag/v1.1.0-rc.2"));
}

void TestUpdateCore::channelRules()
{
    // A stable install only gets stable versions
    QCOMPARE(selected({ release("v1.1.0-rc.1") }, "1.0.0"), "");
    QCOMPARE(selected({ release("v1.1.0-rc.1"), release("v1.0.1") }, "1.0.0"), "1.0.1");

    // An RC install gets both
    QCOMPARE(selected({ release("v1.0.0-rc.2") }, "1.0.0-rc.1"), "1.0.0-rc.2");
    QCOMPARE(selected({ release("v1.0.0-rc.2"), release("v1.0.0") }, "1.0.0-rc.1"), "1.0.0");
    QCOMPARE(selected({ release("v1.1.0-rc.1"), release("v1.0.0") }, "1.0.0-rc.1"), "1.1.0-rc.1");

    // GitHub's own flag changes nothing
    QJsonObject mislabeled = release("v1.1.0-rc.1");
    mislabeled["prerelease"] = false;
    QCOMPARE(selected({ mislabeled }, "1.0.0"), "");
    mislabeled = release("v1.1.0");
    mislabeled["prerelease"] = true;
    QCOMPARE(selected({ mislabeled }, "1.0.0"), "1.1.0");
}

void TestUpdateCore::neverSameOrLower()
{
    const QJsonArray releases = { release("v1.0.0-rc.1"), release("v1.0.0-rc.2"), release("v0.9.0") };
    QCOMPARE(selected(releases, "1.0.0-rc.2"), "");
    QCOMPARE(selected(releases, "1.0.0-rc.3"), "");
    QCOMPARE(selected({ release("v1.0.0") }, "1.0.0"), "");
    QCOMPARE(selected({ release("v1.0.0") }, "1.0.1-rc.1"), "");
}

void TestUpdateCore::skipsUnusableReleases_data()
{
    QTest::addColumn<QJsonValue>("bad");

    const QString tag = "v1.0.9";
    const QString installer = "MoonlightDesktopLTS-Setup-1.0.9.exe";
    const QJsonObject good = release(tag);
    const QJsonArray assets = good["assets"].toArray();

    auto withField = [&](const QString& field, const QJsonValue& value) {
        QJsonObject object = good;
        object[field] = value;
        return QJsonValue(object);
    };
    auto withAssets = [&](const QJsonArray& value) { return withField("assets", value); };
    auto withUrl = [&](const QString& url) {
        return QJsonValue(withAssetField(good, 1, "browser_download_url", url));
    };
    auto withSize = [&](int index, const QJsonValue& size) {
        return QJsonValue(withAssetField(good, index, "size", size));
    };

    QTest::newRow("not an object") << QJsonValue("v1.0.9");
    QTest::newRow("null") << QJsonValue();
    QTest::newRow("draft") << withField("draft", true);
    QTest::newRow("draft is not a bool") << withField("draft", "false");
    QTest::newRow("draft missing") << withField("draft", QJsonValue(QJsonValue::Undefined));
    QTest::newRow("tag is a number") << withField("tag_name", 109);
    QTest::newRow("tag missing") << withField("tag_name", QJsonValue(QJsonValue::Undefined));
    QTest::newRow("tag without v") << withField("tag_name", "1.0.9");
    QTest::newRow("tag and assets differ") << withField("tag_name", "v1.0.8");
    QTest::newRow("assets missing") << withField("assets", QJsonValue(QJsonValue::Undefined));
    QTest::newRow("assets is an object") << withField("assets", QJsonObject());
    QTest::newRow("assets are junk") << withAssets({ 1, "x", QJsonArray() });
    QTest::newRow("no installer") << withAssets({ assets[0], assets[2] });
    QTest::newRow("no signature") << withAssets({ assets[0], assets[1] });
    QTest::newRow("two installers") << withAssets({ assets[1], assets[1], assets[2] });
    QTest::newRow("two signatures") << withAssets({ assets[1], assets[2], assets[2] });
    QTest::newRow("name in another case") << QJsonValue(withAssetField(good, 1, "name", installer.toUpper()));
    QTest::newRow("name of another version")
        << QJsonValue(withAssetField(good, 1, "name", "MoonlightDesktopLTS-Setup-1.0.8.exe"));

    QTest::newRow("http") << withUrl("http://github.com/Adam4125-officiel/moonlight-desktop-lts/releases/download/v1.0.9/" + installer);
    QTest::newRow("other host") << withUrl("https://github.com.example.com/Adam4125-officiel/moonlight-desktop-lts/releases/download/v1.0.9/" + installer);
    QTest::newRow("user info") << withUrl("https://github.com@example.com/Adam4125-officiel/moonlight-desktop-lts/releases/download/v1.0.9/" + installer);
    QTest::newRow("port") << withUrl("https://github.com:444/Adam4125-officiel/moonlight-desktop-lts/releases/download/v1.0.9/" + installer);
    QTest::newRow("other repo") << withUrl("https://github.com/Adam4125-officiel/apollo-lts/releases/download/v1.0.9/" + installer);
    QTest::newRow("other tag") << withUrl(k_DownloadUrl + "v1.0.8/" + installer);
    QTest::newRow("path traversal") << withUrl(k_DownloadUrl + "v1.0.9/../v1.0.8/" + installer);
    QTest::newRow("encoded") << withUrl(k_DownloadUrl + "v1.0.9/%4d" + installer.mid(1));
    QTest::newRow("query") << withUrl(k_DownloadUrl + "v1.0.9/" + installer + "?a=b");
    QTest::newRow("fragment") << withUrl(k_DownloadUrl + "v1.0.9/" + installer + "#a");
    QTest::newRow("URL is a number") << QJsonValue(withAssetField(good, 1, "browser_download_url", 1));
    QTest::newRow("signature URL") << QJsonValue(withAssetField(good, 2, "browser_download_url", k_DownloadUrl + "v1.0.9/" + installer));

    QTest::newRow("installer too large") << withSize(1, k_MaxUpdateInstallerSize + 1);
    QTest::newRow("signature too large") << withSize(2, k_MaxUpdateSignatureSize + 1);
    QTest::newRow("empty installer") << withSize(1, 0);
    QTest::newRow("negative size") << withSize(1, -1);
    QTest::newRow("fractional size") << withSize(1, 1.5);
    QTest::newRow("huge size") << withSize(1, 1e300);
    QTest::newRow("size is a string") << withSize(1, "90000000");
    QTest::newRow("size missing") << withSize(1, QJsonValue(QJsonValue::Undefined));
}

void TestUpdateCore::skipsUnusableReleases()
{
    QFETCH(QJsonValue, bad);
    QCOMPARE(selected({ bad }, "1.0.0"), "");

    // It must not hide a good release, wherever it is in the list
    QCOMPARE(selected({ bad, release("v1.0.1") }, "1.0.0"), "1.0.1");
    QCOMPARE(selected({ release("v1.0.1"), bad }, "1.0.0"), "1.0.1");
}

void TestUpdateCore::ignoresUnrelatedFields()
{
    QJsonObject object = release("v1.0.1");
    object["body"] = "<script>v9.9.9</script>";
    object["name"] = "v9.9.9";
    object["html_url"] = "https://example.com/";
    object = withAssetField(object, 0, "browser_download_url", "https://example.com/");
    const auto selection = selectUpdate(json({ object }), version("1.0.0"));
    QVERIFY(selection.release);
    QCOMPARE(selection.release->version.toString(), "1.0.1");
    QCOMPARE(selection.release->pageUrl.host(), "github.com");

    // The largest allowed sizes
    object = withAssetField(object, 1, "size", k_MaxUpdateInstallerSize);
    object = withAssetField(object, 2, "size", k_MaxUpdateSignatureSize);
    QCOMPARE(selected({ object }, "1.0.0"), "1.0.1");

    // A skipped release is reported even if there is another one
    object = release("v1.0.2");
    object["assets"] = QJsonArray();
    QVERIFY(selectUpdate(json({ object, release("v1.0.1") }), version("1.0.0")).details.contains("v1.0.2"));
}

void TestUpdateCore::rejectsBadJson()
{
    const QByteArray good = json({ release("v1.0.1") });
    const QByteArray inputs[] = {
        "", "null", "{}", "\"v1.0.1\"", "[", good.left(good.size() / 2), good + "x", QByteArray(100000, '['),
        QByteArray(1000, '\0'), "\xff\xfe", "{\"message\":\"API rate limit exceeded\"}",
        good + QByteArray(k_MaxReleasesJsonSize, ' ')
    };
    for (const QByteArray& input : inputs) {
        const auto selection = selectUpdate(input, version("1.0.0"));
        QVERIFY2(!selection.release, input.left(100).constData());
        QVERIFY(!selection.details.isEmpty());
    }
    QVERIFY(!selectUpdate("[]", version("1.0.0")).release);
    QVERIFY(selectUpdate("[]", version("1.0.0")).validList);
    QVERIFY(!selectUpdate("{\"message\":\"x\"}", version("1.0.0")).validList);

    const QByteArray largest = good + QByteArray(k_MaxReleasesJsonSize - good.size(), ' ');
    QVERIFY(selectUpdate(largest, version("1.0.0")).release);
}

// ---- Signatures ----

void TestUpdateCore::messageBytes()
{
    const QByteArray hash(64, 'a');
    QCOMPARE(buildUpdateMessage(hash, version("1.0.0-rc.1")),
             "moonlight-desktop-lts-update-sig-v1\nsha256=" + hash + "\nversion=1.0.0-rc.1\nchannel=rc\n");
    QCOMPARE(buildUpdateMessage(hash, version("1.0.0")),
             "moonlight-desktop-lts-update-sig-v1\nsha256=" + hash + "\nversion=1.0.0\nchannel=stable\n");
}

void TestUpdateCore::hashing()
{
    // More than one read, and not a multiple of the buffer size
    QByteArray data(200001, 'x');
    data[70000] = '\r';
    data[70001] = '\n';
    const QByteArray expected = QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();

    QTemporaryFile file;
    QVERIFY(file.open());
    QCOMPARE(file.write(data), data.size());
    QVERIFY(file.flush());

    // Starts from the beginning, wherever the handle is
    QCOMPARE(hashUpdateInstaller(file), expected);
    QCOMPARE(hashUpdateInstaller(file), expected);

    QFile textMode(file.fileName());
    QVERIFY(textMode.open(QIODevice::ReadOnly | QIODevice::Text));
    QCOMPARE(hashUpdateInstaller(textMode), "");

    QFile closed(file.fileName());
    QCOMPARE(hashUpdateInstaller(closed), "");

    BrokenDevice broken;
    broken.setData(data);
    QVERIFY(broken.open(QIODevice::ReadOnly | QIODevice::Unbuffered));
    QCOMPARE(hashUpdateInstaller(broken), "");
}

void TestUpdateCore::acceptsEitherKey()
{
    const TestKey primary, recovery, other;
    const QByteArray message = buildUpdateMessage(QByteArray(64, 'a'), version("1.0.0"));

    QVERIFY(verifyUpdateMessage(message, primary.sign(message), primary.publicHex(), recovery.publicHex()));
    QVERIFY(verifyUpdateMessage(message, recovery.sign(message), primary.publicHex(), recovery.publicHex()));
    QVERIFY(verifyUpdateMessage(message, primary.sign(message), primary.publicHex(), ""));
    QVERIFY(!verifyUpdateMessage(message, other.sign(message), primary.publicHex(), recovery.publicHex()));
}

void TestUpdateCore::rejectsTamperedMessages()
{
    const TestKey key;
    const QByteArray hash = QCryptographicHash::hash("installer", QCryptographicHash::Sha256).toHex();
    const QByteArray otherHash = QCryptographicHash::hash("Installer", QCryptographicHash::Sha256).toHex();
    const QByteArray expected = buildUpdateMessage(hash, version("1.0.0-rc.1"));
    QVERIFY(verifyUpdateMessage(expected, key.sign(expected), key.publicHex(), ""));

    // Signed with the right key, but not for what is being installed
    const QByteArray prefix = "moonlight-desktop-lts-update-sig-v1\n";
    const QByteArray signedMessages[] = {
        prefix + "sha256=" + otherHash + "\nversion=1.0.0-rc.1\nchannel=rc\n",
        prefix + "sha256=" + hash + "\nversion=1.0.0-rc.2\nchannel=rc\n",
        prefix + "sha256=" + hash + "\nversion=1.0.0\nchannel=stable\n",
        prefix + "sha256=" + hash + "\nversion=1.0.0-rc.1\nchannel=stable\n",
        prefix + "sha256=" + hash + "\nversion=1.0.0-rc.1\nchannel=rc",
        prefix + "sha256=" + hash + "\r\nversion=1.0.0-rc.1\r\nchannel=rc\r\n",
        "apollo-lts-update-sig-v1\nsha256=" + hash + "\nversion=1.0.0-rc.1\nchannel=rc\n",
        "moonlight-desktop-lts-update-sig-v2\nsha256=" + hash + "\nversion=1.0.0-rc.1\nchannel=rc\n",
        "sha256=" + hash + "\nversion=1.0.0-rc.1\nchannel=rc\n",
        "",
    };
    for (const QByteArray& message : signedMessages) {
        QVERIFY2(!verifyUpdateMessage(expected, key.sign(message), key.publicHex(), ""), message.constData());
    }

    // Every bit of the signature counts
    const QByteArray signature = key.sign(expected);
    for (int bit = 0; bit < 64 * 8; bit++) {
        QByteArray changed = signature;
        changed[bit / 8] = static_cast<char>(changed[bit / 8] ^ (1 << (bit % 8)));
        QVERIFY(!verifyUpdateMessage(expected, changed, key.publicHex(), ""));
    }
    QVERIFY(!verifyUpdateMessage(expected, "", key.publicHex(), ""));
    QVERIFY(!verifyUpdateMessage(expected, signature.left(63), key.publicHex(), ""));
    QVERIFY(!verifyUpdateMessage(expected, signature + '\0', key.publicHex(), ""));
}

void TestUpdateCore::rejectsUnusableKeys()
{
    const TestKey key;
    const QByteArray hex = key.publicHex();
    const QByteArray message = "message";
    const QByteArray signature = key.sign(message);
    QCOMPARE(parseUpdatePublicKey(hex).toHex(), hex);

    for (const QByteArray& bad : { QByteArray(), QByteArray(""), hex.left(62), hex.left(63), hex + "00", hex + "\n",
                                   " " + hex, hex.toUpper(), "0x" + hex.mid(2), QByteArray(64, 'g') }) {
        QCOMPARE(parseUpdatePublicKey(bad), "");

        // Without a valid primary key, the recovery key alone is not enough
        QVERIFY(!verifyUpdateMessage(message, signature, bad, hex));
        QVERIFY(!verifyUpdateMessage(message, signature, bad, bad));

        // An unusable recovery key doesn't disable the primary one
        QVERIFY(verifyUpdateMessage(message, signature, hex, bad));
    }
}

void TestUpdateCore::rejectsSmallOrderKeys()
{
    // Every encoding of a point of small order that OpenSSL accepts, with y also written as y + 2^255 - 19 where that
    // fits. The second column is the same with the sign bit set.
    const char* const keys[][2] = {
        { "0000000000000000000000000000000000000000000000000000000000000000",
          "0000000000000000000000000000000000000000000000000000000000000080" },
        { "0100000000000000000000000000000000000000000000000000000000000000",
          "0100000000000000000000000000000000000000000000000000000000000080" },
        { "26e8958fc2b227b045c3f489f2ef98f0d5dfac05d3c63339b13802886d53fc05",
          "26e8958fc2b227b045c3f489f2ef98f0d5dfac05d3c63339b13802886d53fc85" },
        { "c7176a703d4dd84fba3c0b760d10670f2a2053fa2c39ccc64ec7fd7792ac037a",
          "c7176a703d4dd84fba3c0b760d10670f2a2053fa2c39ccc64ec7fd7792ac03fa" },
        { "ecffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f",
          "ecffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff" },
        { "edffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f",
          "edffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff" },
        { "eeffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f",
          "eeffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff" },
    };

    // R is the neutral element and S is zero: valid without any private key whenever the hash of the message is a
    // multiple of the order of the public key, which is at most 8
    const QByteArray forged = "\x01" + QByteArray(63, '\0');
    const QByteArray goodKey = TestKey().publicHex();

    int forgeries = 0;
    for (const auto& pair : keys) {
        for (const char* hex : pair) {
            QByteArray message;
            bool accepted = false;
            for (int i = 0; i < 1000 && !accepted; i++) {
                message = buildUpdateMessage(QByteArray::number(i).rightJustified(64, '0'), version("1.0.0"));
                accepted = opensslAccepts(message, forged, QByteArray::fromHex(hex));
            }
            forgeries += accepted;

            QCOMPARE(parseUpdatePublicKey(hex), "");
            QVERIFY(!verifyUpdateMessage(message, forged, hex, ""));
            QVERIFY(!verifyUpdateMessage(message, forged, goodKey, hex));
        }
    }

    // Otherwise this test proves nothing
    QVERIFY2(forgeries >= 8, qPrintable(QString::number(forgeries)));

    // The first canonical key above and below the limits
    QVERIFY(!parseUpdatePublicKey("ebffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f").isEmpty());
    QVERIFY(!parseUpdatePublicKey("0200000000000000000000000000000000000000000000000000000000000000").isEmpty());
}

void TestUpdateCore::signatureFileFormat()
{
    const QByteArray hex = QByteArray(64, 'a') + QByteArray(64, '7');
    const QByteArray line = hex + "\n";
    const QByteArray otherLine = QByteArray(128, '0') + "\n";
    QCOMPARE(parseUpdateSignatures(line), QList<QByteArray>({ QByteArray::fromHex(hex) }));
    QCOMPARE(parseUpdateSignatures(line + otherLine), QList<QByteArray>({ QByteArray::fromHex(hex), QByteArray(64, '\0') }));
    QCOMPARE(parseUpdateSignatures(line + otherLine + line + line).size(), 4);

    for (const QByteArray& bad : { QByteArray(), QByteArray("\n"), hex, hex + "\r\n", hex + "\n\n", " " + hex + "\n",
                                   hex + " ", hex + "a", hex + "\r", hex + '\0',
                                   hex + " \n", hex.mid(1) + "\n", hex + "aa\n", hex.toUpper() + "\n",
                                   "g" + hex.mid(1) + "\n", "\xef\xbb\xbf" + hex + "\n", "-" + hex.mid(1) + "\n",
                                   hex.left(64) + '\0' + hex.mid(65) + "\n",
                                   // Several lines
                                   line.repeated(5), line + hex, line + "\n", "\n" + line, line + "\n" + line,
                                   hex + "\r\n" + hex + "\r\n", line + "x", line + hex.mid(1) + "\n",
                                   line + hex.toUpper() + "\n", "g" + hex.mid(1) + "\n" + line, hex + "a" + line,
                                   hex + " " + line, line + hex.mid(1) + "\n0", line + QByteArray(129, '\0') }) {
        QVERIFY2(parseUpdateSignatures(bad).isEmpty(), bad.constData());
    }
}

// The procedure in docs/lts/FEATURE-updater.md. 1.0.0 trusts the old keys, and 1.1.0 replaces the primary one.
void TestUpdateCore::keyRotation()
{
    const TestKey oldPrimary, newPrimary, recovery, stranger;
    struct Client { QByteArray primary; QByteArray recovery; };
    const Client v100 { oldPrimary.publicHex(), recovery.publicHex() };
    const Client v110 { newPrimary.publicHex(), recovery.publicHex() };

    QBuffer installer;
    installer.setData("installer");
    QVERIFY(installer.open(QIODevice::ReadOnly));
    const auto line = [&](const TestKey& key, const char* number) {
        return key.sign(buildUpdateMessage(hashUpdateInstaller(installer), version(number))).toHex() + "\n";
    };
    const auto accepts = [&](const Client& client, const char* number, const QByteArray& file) {
        QString error;
        return verifyUpdate(installer, version(number), file, client.primary, client.recovery, &error);
    };

    // A release that is only signed with the new key would strand 1.0.0
    QVERIFY(!accepts(v100, "1.1.0", line(newPrimary, "1.1.0")));

    // 1.1.0 and every later version also get a signature by the recovery key. 1.0.0 may skip 1.1.0.
    for (const char* number : { "1.1.0", "1.2.0" }) {
        const QByteArray first = line(newPrimary, number);
        const QByteArray second = line(recovery, number);
        for (const QByteArray& file : { first + second, second + first }) {
            QVERIFY(accepts(v100, number, file));
            QVERIFY(accepts(v110, number, file));
        }
    }

    // The old primary key is worth nothing to the new version
    QVERIFY(!accepts(v110, "1.2.0", line(oldPrimary, "1.2.0")));

    // More lines don't add up to trust, and a bad line spoils a good one
    QVERIFY(!accepts(v110, "1.2.0", line(stranger, "1.2.0") + line(oldPrimary, "1.2.0")));
    QVERIFY(!accepts(v110, "1.2.0", line(newPrimary, "1.1.0") + line(recovery, "1.1.0")));
    QVERIFY(accepts(v110, "1.2.0", line(stranger, "1.2.0") + line(oldPrimary, "1.2.0") + line(stranger, "1.2.0") +
                                       line(newPrimary, "1.2.0")));
    QVERIFY(!accepts(v110, "1.2.0", line(newPrimary, "1.2.0") + "x\n"));
}

void TestUpdateCore::vectorFromScript()
{
    // Made by scripts/lts/sign-release.sh and also checked by test-sign-release.sh. The private key was destroyed.
    const QByteArray key = "2fb3b7780a8468cf41f4da19142ac19d379d22a96300aa49d2a8c1406173a226";
    const QByteArray rcSignature = QByteArray::fromHex(
        "78e11a764103c6af8ec68c17d0e524dc92d8a3d3d0ab72fae7c67ea429b86041"
        "8ee2e6ba355c80dfff71e35b8949809dfaf9cc7321002cb6dd4d18a2327f7d05");
    const QByteArray stableSignature = QByteArray::fromHex(
        "0ad7f7379c2125bb47ebcecca78c2f71b7bd7a358cde6008c801cf6666dd3c9e"
        "a53958f56a1fdec911548cdcebaa2eca7d6e2917626728b8141d6e8b2b3dd80d");

    QBuffer installer;
    installer.setData("moonlight-desktop-lts updater test vector\n");
    QVERIFY(installer.open(QIODevice::ReadOnly));
    const QByteArray hash = hashUpdateInstaller(installer);
    QCOMPARE(hash, "eb1497cd96d3264a5ac4f1a2df66e51093641a98d851466abeec46a8580fd8a0");

    const QByteArray rcMessage = buildUpdateMessage(hash, version("1.2.3-rc.4"));
    const QByteArray stableMessage = buildUpdateMessage(hash, version("1.2.3"));
    QVERIFY(verifyUpdateMessage(rcMessage, rcSignature, key, ""));
    QVERIFY(verifyUpdateMessage(stableMessage, stableSignature, key, ""));
    QVERIFY(!verifyUpdateMessage(stableMessage, rcSignature, key, ""));
    QVERIFY(!verifyUpdateMessage(rcMessage, stableSignature, key, ""));

    // The same through the whole check
    const QByteArray file = rcSignature.toHex() + "\n";
    QString error;
    QVERIFY2(verifyUpdate(installer, version("1.2.3-rc.4"), file, key, "", &error), qPrintable(error));
    QVERIFY(error.isEmpty());
    QVERIFY(!verifyUpdate(installer, version("1.2.3-rc.5"), file, key, "", &error));
    QVERIFY(error.contains("does not match"));
    QVERIFY(!verifyUpdate(installer, version("1.2.3-rc.4"), file.chopped(1), key, "", &error));
    QVERIFY(error.contains("malformed"));

    // This key must never become an embedded one
    QVERIFY(!verifyUpdate(installer, version("1.2.3-rc.4"), file, UPDATE_PUBKEY_PRIMARY, UPDATE_PUBKEY_RECOVERY, &error));
    QVERIFY(error.contains("does not match"));

    installer.close();
    QVERIFY(!verifyUpdate(installer, version("1.2.3-rc.4"), file, key, "", &error));
    QVERIFY(error.contains("could not be read"));

    QBuffer tampered;
    tampered.setData("Moonlight-desktop-lts updater test vector\n");
    QVERIFY(tampered.open(QIODevice::ReadOnly));
    QVERIFY(!verifyUpdate(tampered, version("1.2.3-rc.4"), file, key, "", &error));
    QVERIFY(error.contains("does not match"));
}

void TestUpdateCore::embeddedKeys()
{
    const QByteArray primary = UPDATE_PUBKEY_PRIMARY;
    const QByteArray recovery = UPDATE_PUBKEY_RECOVERY;

    // Empty until the owner adds them, but never malformed
    QCOMPARE(updatesEnabled(), !primary.isEmpty());
    QCOMPARE(parseUpdatePublicKey(recovery).isEmpty(), recovery.isEmpty());
    QVERIFY(primary.isEmpty() || primary != recovery);
}

void TestUpdateCore::clearsOpenSslErrors()
{
    const TestKey key;
    const QByteArray message = "message";
    const QByteArray signature = key.sign(message);

    ERR_raise(ERR_LIB_USER, 1);
    QVERIFY(ERR_peek_error() != 0);
    QVERIFY(verifyUpdateMessage(message, signature, key.publicHex(), ""));
    QCOMPARE(ERR_peek_error(), 0ul);

    ERR_raise(ERR_LIB_USER, 1);
    QVERIFY(!verifyUpdateMessage("other", signature, key.publicHex(), ""));
    QCOMPARE(ERR_peek_error(), 0ul);

    QVERIFY(!verifyUpdateMessage(message, signature.left(10), key.publicHex(), ""));
    QCOMPARE(ERR_peek_error(), 0ul);
}
