#include "hosttext.h"

#include <QRandomGenerator>
#include <QTest>
#include <QTextDocument>

class TestHostText : public QObject
{
    Q_OBJECT

private slots:
    void markupIsNotRichText_data()
    {
        QTest::addColumn<QString>("input");

        QTest::newRow("tag") << "<b>x</b>";
        QTest::newRow("leading space") << "  \n <b>x</b>";
        QTest::newRow("after text") << "a <i>b</i>";
        QTest::newRow("single tag") << "a<br>b";
        QTest::newRow("unclosed") << "<b>x";
        QTest::newRow("entity") << "&lt;b&gt;";
        QTest::newRow("entity after text") << "a &lt; b";
        QTest::newRow("xml declaration") << "<?xml?><b>x</b>";
    }

    void markupIsNotRichText()
    {
        QFETCH(QString, input);

        // Control: without cleaning, Qt takes the input for rich text
        QVERIFY(Qt::mightBeRichText(input));

        const QString output = HostText::plain(input);
        QVERIFY(!Qt::mightBeRichText(output));
        QVERIFY(!output.contains(u'<'));
        QCOMPARE(output.size(), input.size());
    }

    void ordinaryTextIsUnchanged_data()
    {
        QTest::addColumn<QString>("input");

        QTest::newRow("ascii") << "DESKTOP-1234";
        QTest::newRow("ampersand") << "Tom & Jerry";
        QTest::newRow("other entity") << "R&amp;D";
        QTest::newRow("ampersand at end") << "a &lt";
        QTest::newRow("quotes") << "Assassin's \"Creed\"";
        QTest::newRow("greater than") << "a -> b";
        QTest::newRow("accents") << QString::fromUtf8("Pok\xc3\xa9mon \xc3\x89t\xc3\xa9");
        QTest::newRow("cjk") << QString::fromUtf8("\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e");
        QTest::newRow("cyrillic") << QString::fromUtf8("\xd0\x98\xd0\xb3\xd1\x80\xd0\xb0");
        QTest::newRow("arabic with marks") << QString::fromUtf8("\xd9\x84\xd8\xb9\xd8\xa8\xd8\xa9\xe2\x80\x8f 2");
        QTest::newRow("joined emoji") << QString::fromUtf8("\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x92\xbb");
        QTest::newRow("no-break space") << QString::fromUtf8("a\xc2\xa0""b");
    }

    void ordinaryTextIsUnchanged()
    {
        QFETCH(QString, input);
        QCOMPARE(HostText::plain(input), input);
    }

    void controlCharactersBecomeSpaces()
    {
        const char16_t characters[] = {
            0x0000, 0x0009, 0x000A, 0x000D, 0x001B, 0x007F, 0x0085, 0x009F,
            0x2028, 0x2029, 0x202A, 0x202B, 0x202C, 0x202D, 0x202E,
            0x2066, 0x2067, 0x2068, 0x2069,
        };

        for (char16_t character : characters) {
            QCOMPARE(HostText::plain(QString("a") + QChar(character) + "b"), QString("a b"));
        }
    }

    void lengthIsLimited()
    {
        QCOMPARE(HostText::plain(QString(1000, u'a')).size(), qsizetype(HostText::MaxNameLength));
        QCOMPARE(HostText::plain(QString(5000, u'a'), HostText::MaxMessageLength).size(),
                 qsizetype(HostText::MaxMessageLength));
        QCOMPARE(HostText::plain("abcdef", 3), QString("abc"));

        // A surrogate pair across the limit is dropped whole
        const QString pair = QString::fromUtf8("ab\xf0\x9f\x98\x80");
        QCOMPARE(HostText::plain(pair, 3), QString("ab"));
        QCOMPARE(HostText::plain(pair, 4), pair);
    }

    void nullAndEmptyStayApart()
    {
        QVERIFY(HostText::plain(QString()).isNull());

        const QString empty = HostText::plain(QString(""));
        QVERIFY(empty.isEmpty());
        QVERIFY(!empty.isNull());
    }

    // Random strings from the characters Qt's detection looks at, alone and
    // placed inside a longer message as the app does
    void randomTextIsNotRichText()
    {
        const QString alphabet = QString::fromUtf8("<<<>>&&ltg;;/b! ?xml\"'=\n\r\t\xe2\x80\xa8");
        QRandomGenerator random(1);

        for (int i = 0; i < 200000; i++) {
            QString input;
            const int length = random.bounded(1, 24);
            for (int j = 0; j < length; j++) {
                input += alphabet.at(random.bounded(int(alphabet.size())));
            }

            const QString output = HostText::plain(input);
            QVERIFY2(!Qt::mightBeRichText(output), qPrintable(input));
            QVERIFY2(!Qt::mightBeRichText("Name: " + output + "\nStatus: Online"), qPrintable(input));
            QCOMPARE(HostText::plain(output), output);
        }
    }
};

QTEST_GUILESS_MAIN(TestHostText)

#include "tst_hosttext.moc"
