#include "boxartfolder.h"
#include "boxartimage.h"

#include <QBuffer>
#include <QDirIterator>
#include <QImageWriter>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

namespace
{
const QString HOST = QStringLiteral("0123456789ABCDEF");
const QString OTHER_HOST = QStringLiteral("00000000-1111-2222-3333-444444444444");

void makeFile(const QString& path)
{
    QVERIFY(QDir().mkpath(QFileInfo(path).path()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("x");
}

// A link to a folder. On Windows it is a junction, which needs no special rights.
bool linkFolder(const QString& target, const QString& link)
{
#ifdef Q_OS_WIN
    return QProcess::execute("cmd.exe", { "/d", "/c", "mklink", "/J", QDir::toNativeSeparators(link),
                                          QDir::toNativeSeparators(target) }) == 0;
#else
    return QFile::link(target, link);
#endif
}

// Removes only the link, never what it points to
bool unlinkFolder(const QString& link)
{
#ifdef Q_OS_WIN
    return QDir().rmdir(link);
#else
    return QFile::remove(link);
#endif
}

QStringList listing(const QString& path)
{
    QStringList entries;
    QDirIterator it(path, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        entries.append(it.next());
    }
    entries.sort();
    return entries;
}
}

class TestBoxArt : public QObject
{
    Q_OBJECT

    // Every path the tests touch is inside this folder. The cache folder is nested so
    // that relative IDs still resolve inside it.
    QScopedPointer<QTemporaryDir> m_Temp;
    QString m_Root;

    QString at(const QString& relative) const
    {
        return m_Temp->path() + "/" + relative;
    }

private slots:
    void init()
    {
        m_Temp.reset(new QTemporaryDir());
        QVERIFY(m_Temp->isValid());

        m_Root = at("a/b/boxart");
        makeFile(m_Root + "/" + HOST + "/1.png");
        makeFile(m_Root + "/" + OTHER_HOST + "/1.png");
        makeFile(at("a/b/victim/keep"));
        makeFile(at("a/victim/keep"));
    }

    void usualIdIsUnchanged_data()
    {
        QTest::addColumn<QString>("id");

        QTest::newRow("upper case") << HOST;
        QTest::newRow("with dashes") << OTHER_HOST;
        QTest::newRow("lower case") << "abcdef";
        QTest::newRow("one digit") << "0";
        QTest::newRow("longest") << QString(64, u'a');
    }

    void usualIdIsUnchanged()
    {
        QFETCH(QString, id);
        QCOMPARE(BoxArtFolder::name(id), id);
    }

    void otherIdIsHashed_data()
    {
        QTest::addColumn<QString>("id");

        QTest::newRow("empty") << "";
        QTest::newRow("too long") << QString(65, u'a');
        QTest::newRow("dashes only") << "----";
        QTest::newRow("dot") << ".";
        QTest::newRow("dot dot") << "..";
        QTest::newRow("slash") << "ab/cd";
        QTest::newRow("backslash") << "ab\\cd";
        QTest::newRow("absolute path") << "/abc";
        QTest::newRow("drive letter") << "C:";
        QTest::newRow("network path") << "\\\\ab\\cd";
        QTest::newRow("device name") << "NUL";
        QTest::newRow("trailing dot") << "abc.";
        QTest::newRow("trailing space") << "abc ";
        QTest::newRow("trailing newline") << "abc\n";
        QTest::newRow("null character") << QString("ab") + QChar(0) + "cd";
        QTest::newRow("non-ASCII digit") << QString(QChar(0xFF11));
        QTest::newRow("hashed form") << "id-" + QString(64, u'a');
    }

    void otherIdIsHashed()
    {
        QFETCH(QString, id);

        const QString name = BoxArtFolder::name(id);
        QCOMPARE(name.size(), 67);
        QVERIFY(name.startsWith("id-"));
        for (const QChar c : name.mid(3)) {
            QVERIFY(QStringLiteral("0123456789abcdef").contains(c));
        }
        QVERIFY(name != id);
    }

    void hashIsSha256()
    {
        QCOMPARE(BoxArtFolder::name(".."),
                 QString("id-5ec1f7e700f37c3d0b2981d04855fc34b94aaa15457b05ca571817442d228f81"));
    }

    void removeDeletesOnlyThatHost()
    {
        QStringList expected = listing(m_Temp->path());
        expected.removeAll(m_Root + "/" + HOST);
        expected.removeAll(m_Root + "/" + HOST + "/1.png");

        BoxArtFolder::remove(m_Root, HOST);
        QCOMPARE(listing(m_Temp->path()), expected);
    }

    void removeDeletesHashedFolder()
    {
        const QStringList before = listing(m_Temp->path());
        makeFile(m_Root + "/" + BoxArtFolder::name("not hex") + "/1.png");

        BoxArtFolder::remove(m_Root, "not hex");
        QCOMPARE(listing(m_Temp->path()), before);
    }

    void removeTouchesNothingElse_data()
    {
        QTest::addColumn<QString>("id");

        // Relative to the temporary folder where it starts with %1
        QTest::newRow("empty") << "";
        QTest::newRow("dot") << ".";
        QTest::newRow("dot dot") << "..";
        QTest::newRow("two levels up") << "../..";
        QTest::newRow("relative path") << "../victim";
        QTest::newRow("path through another host") << OTHER_HOST + "/../../victim";
        QTest::newRow("absolute path") << "%1/a/victim";
        QTest::newRow("unknown host") << "fedcba";
    }

    void removeTouchesNothingElse()
    {
        QFETCH(QString, id);
        if (id.startsWith("%1")) {
            id = id.arg(m_Temp->path());
        }

        const QStringList before = listing(m_Temp->path());
        BoxArtFolder::remove(m_Root, id);
        QCOMPARE(listing(m_Temp->path()), before);
    }

    void removeDoesNotFollowLink_data()
    {
        QTest::addColumn<QString>("target");

        QTest::newRow("outside the cache folder") << "a/victim";
        // Only the check for a link stops this one: the target is directly inside the cache folder
        QTest::newRow("another host") << "a/b/boxart/" + OTHER_HOST;
    }

    void removeDoesNotFollowLink()
    {
        QFETCH(QString, target);
        const QString link = m_Root + "/abcd";
        QVERIFY(linkFolder(at(target), link));
        // Control: the link leads to the target
        QCOMPARE(listing(link).size(), listing(at(target)).size());
        QVERIFY(!listing(link).isEmpty());
        const QStringList before = listing(m_Temp->path());

        BoxArtFolder::remove(m_Root, "abcd");
        QCOMPARE(listing(m_Temp->path()), before);
        QVERIFY(unlinkFolder(link));
    }

    void removeWorksWhenCacheFolderIsReachedThroughLink()
    {
        const QString link = at("linked");
        QVERIFY(linkFolder(m_Root, link));

        BoxArtFolder::remove(link, HOST);
        QVERIFY(!QFile::exists(m_Root + "/" + HOST));
        QVERIFY(QFile::exists(m_Root + "/" + OTHER_HOST + "/1.png"));
        QVERIFY(unlinkFolder(link));
    }

    void bitmapIsDecoded()
    {
        QImage source(4, 4, QImage::Format_RGB32);
        source.fill(Qt::red);
        QBuffer buffer;
        QVERIFY(buffer.open(QIODevice::ReadWrite));
        QVERIFY(source.save(&buffer, "PNG"));
        buffer.seek(0);

        QCOMPARE(BoxArtImage::read(&buffer).size(), source.size());
    }

    void svgIsRefused()
    {
        if (!QImageReader::supportedImageFormats().contains("svg")) {
            QSKIP("The SVG image plugin is not available");
        }

        QByteArray svg("<svg xmlns='http://www.w3.org/2000/svg' width='4' height='4'>"
                       "<rect width='4' height='4'/></svg>");
        QBuffer buffer(&svg);
        QVERIFY(buffer.open(QIODevice::ReadOnly));

        // Control: this is an image that Qt would decode
        QVERIFY(!QImageReader(&buffer).read().isNull());
        buffer.seek(0);

        QVERIFY(BoxArtImage::read(&buffer).isNull());
    }
};

QTEST_GUILESS_MAIN(TestBoxArt)

#include "tst_boxart.moc"
