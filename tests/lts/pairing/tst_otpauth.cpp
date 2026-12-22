#include "otpauth.h"

#include <QtTest>

static const QByteArray SALT = "00112233445566778899aabbccddeeff";

class TestOtpAuth : public QObject
{
    Q_OBJECT

private slots:
    // Expected values from both of:
    //   printf '%s' "$pin$salt$passphrase" | openssl dgst -sha256
    //   python3 -c 'import hashlib,sys; print(hashlib.sha256("".join(sys.argv[1:]).encode()).hexdigest().upper())' ...
    void compute_data()
    {
        QTest::addColumn<QString>("pin");
        QTest::addColumn<QByteArray>("salt");
        QTest::addColumn<QString>("passphrase");
        QTest::addColumn<QByteArray>("expected");

        QTest::newRow("ascii") << "1234" << SALT << "abcd"
            << QByteArray("EBC85914E4CDC73514665DC7A59ACBF80F1DBF9E21B76FF60CB00FE68652AE56");
        QTest::newRow("leading zeros, URL characters") << "0007" << SALT << "a b&c=d%20+#/?"
            << QByteArray("D26DD60347A1BF90DF15AF89B49C764E4FBA1F53E062980E3575DF4276EC2F93");
        QTest::newRow("non-ASCII") << "9876" << SALT
            << QString::fromUtf8("p\xC3\xA4ssw\xC3\xB6rd-\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E-\xF0\x9F\x8E\xAE")
            << QByteArray("458077CC55B8DA19C2DA4967599B0C2E80FACD549A84D83AEAAE00D8037BAAE2");
        QTest::newRow("salt is not case-folded") << "1234" << SALT.toUpper() << "abcd"
            << QByteArray("CBEA8A6262CDE136A495A3C469DB15D9357B90BA3F2FD87DC267706E1B0B194D");
    }

    void compute()
    {
        QFETCH(QString, pin);
        QFETCH(QByteArray, salt);
        QFETCH(QString, passphrase);
        QTEST(OtpAuth::compute(pin, salt, passphrase), "expected");
    }

    void pin_data()
    {
        QTest::addColumn<QString>("pin");
        QTest::addColumn<bool>("valid");

        QTest::newRow("digits") << "0123" << true;
        QTest::newRow("empty") << "" << false;
        QTest::newRow("short") << "123" << false;
        QTest::newRow("long") << "12345" << false;
        QTest::newRow("letter") << "12a4" << false;
        QTest::newRow("space") << "123 " << false;
        QTest::newRow("sign") << "-123" << false;
        QTest::newRow("Arabic-Indic digits") << QString(4, QChar(0x0661)) << false;
        QTest::newRow("fullwidth digits") << QString(4, QChar(0xFF11)) << false;
    }

    void pin()
    {
        QFETCH(QString, pin);
        QTEST(OtpAuth::isValidPin(pin), "valid");
    }

    void passphrase()
    {
        QVERIFY(!OtpAuth::isValidPassphrase(QString()));
        QVERIFY(!OtpAuth::isValidPassphrase("abc"));
        QVERIFY(OtpAuth::isValidPassphrase("abcd"));
        QVERIFY(OtpAuth::isValidPassphrase("    "));
        // The host counts bytes: one e-acute is 2, one emoji is 4
        QVERIFY(!OtpAuth::isValidPassphrase(QString(1, QChar(0xE9))));
        QVERIFY(OtpAuth::isValidPassphrase(QString(2, QChar(0xE9))));
        QVERIFY(OtpAuth::isValidPassphrase(QString::fromUtf8("\xF0\x9F\x8E\xAE")));
    }

    void sessionId()
    {
        const QByteArray first = OtpAuth::createSessionId();
        QCOMPARE(first.size(), 16);
        QCOMPARE(QByteArray::fromHex(first).toHex().toUpper(), first);
        QVERIFY(OtpAuth::createSessionId() != first);
    }

    void appendToQuery()
    {
        const QByteArray original = "uniqueid=0123&uuid=ab&devicename=roth&updateState=1&phrase=getservercert&salt="
                + SALT + "&clientcert=2d2d";
        QByteArray query = original;
        QVERIFY(OtpAuth::appendToQuery(query, "1234", "abcd"));
        QCOMPARE(query, original + "&otpauth=EBC85914E4CDC73514665DC7A59ACBF80F1DBF9E21B76FF60CB00FE68652AE56");

        // A second otpauth must not be added
        QByteArray again = query;
        QVERIFY(!OtpAuth::appendToQuery(again, "1234", "abcd"));
        QCOMPARE(again, query);
    }

    void appendToQueryRefuses_data()
    {
        QTest::addColumn<QByteArray>("query");
        QTest::addColumn<QString>("pin");
        QTest::addColumn<QString>("passphrase");

        const QByteArray good = "phrase=getservercert&salt=" + SALT;
        QTest::newRow("bad PIN") << good << "123" << "abcd";
        QTest::newRow("bad passphrase") << good << "1234" << "abc";
        QTest::newRow("empty query") << QByteArray() << "1234" << "abcd";
        QTest::newRow("other phrase") << QByteArray("phrase=pairchallenge&salt=" + SALT) << "1234" << "abcd";
        QTest::newRow("other step") << QByteArray("clientchallenge=00") << "1234" << "abcd";
        QTest::newRow("no salt") << QByteArray("phrase=getservercert") << "1234" << "abcd";
        QTest::newRow("short salt") << QByteArray("phrase=getservercert&salt=0011") << "1234" << "abcd";
        QTest::newRow("salt not hex") << QByteArray("phrase=getservercert&salt=%30" + SALT.mid(3)) << "1234" << "abcd";
        QTest::newRow("two salts") << QByteArray(good + "&salt=" + SALT) << "1234" << "abcd";
    }

    void appendToQueryRefuses()
    {
        QFETCH(QByteArray, query);
        QFETCH(QString, pin);
        QFETCH(QString, passphrase);
        const QByteArray original = query;
        QVERIFY(!OtpAuth::appendToQuery(query, pin, passphrase));
        QCOMPARE(query, original);
    }
};

QTEST_APPLESS_MAIN(TestOtpAuth)
#include "tst_otpauth.moc"
