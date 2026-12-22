#include "clipboardprivacy.h"
#include "clipboardsync.h"

#include <QSemaphore>
#include <QThread>
#include <QThreadPool>
#include <QtTest>

#include <atomic>
#include <list>
#include <map>
#include <stdexcept>
#include <vector>

using Kind = LocalClip::Kind;
using Reply = ClipboardTransport::Reply;
using Status = ClipboardTransport::Status;

namespace {

const char* const NOT_FOUND = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<root status_code=\"404\"/>";

// Outlives the ClipboardSync, unlike the fake below
struct LocalState
{
    Kind kind = Kind::Nothing;
    QString text;
    quint32 sequence = 1;
    int reads = 0;
    int calls = 0;
    QStringList writes;
    bool busy = false;

    void copy(const QString& newText)
    {
        kind = Kind::Text;
        text = newText;
        sequence++;
    }

    // An image, or text that a password manager excluded
    void copyOther()
    {
        kind = Kind::Nothing;
        text.clear();
        sequence++;
    }
};

class FakeClipboard : public LocalClipboard
{
public:
    explicit FakeClipboard(LocalState& state) : m_State(state) {}

    quint32 sequence() override
    {
        m_State.calls++;
        return m_State.sequence;
    }

    LocalClip read(int maxLength) override
    {
        m_State.calls++;
        m_State.reads++;
        if (m_State.busy) {
            return LocalClip();
        }
        const bool tooLong = m_State.text.size() > maxLength;
        return { tooLong ? Kind::Nothing : m_State.kind, tooLong ? QString() : m_State.text, m_State.sequence };
    }

    bool write(const QString& text, quint32 expectedSequence) override
    {
        m_State.calls++;
        if (m_State.busy || m_State.sequence != expectedSequence) {
            return false;
        }
        m_State.copy(text);
        m_State.writes += text;
        return true;
    }

private:
    LocalState& m_State;
};

// Behaves like Apollo on Windows
class FakeHost : public ClipboardTransport
{
public:
    Reply get() override
    {
        gets++;
        if (throws) {
            throw std::runtime_error("secret");
        }
        return getReply ? *getReply : Reply { Status::Ok, text };
    }

    Reply post(const QByteArray& body) override
    {
        posts += body;
        if (throws) {
            throw std::runtime_error("secret");
        }
        if (!postReply || postLands) {
            text = body;
            text.replace("\r\n", "\n").replace("\n", "\r\n");
        }
        return postReply ? *postReply : Reply { Status::Ok, QByteArray() };
    }

    void cancel() override { cancelled = true; }

    QByteArray text;
    int gets = 0;
    bool cancelled = false;
    QByteArrayList posts;
    std::optional<Reply> getReply;
    std::optional<Reply> postReply;
    bool postLands = false;
    bool throws = false;
};

struct Fixture
{
    // The text is what was copied before the stream
    explicit Fixture(ClipboardSync::Config config = { true, true, true }, const char* localText = nullptr)
    {
        if (localText) {
            local.copy(localText);
        }
        sync = std::make_unique<ClipboardSync>(config, std::make_unique<FakeClipboard>(local), host,
                                               [this]() { wakes++; },
                                               [this](std::function<void()> job) { jobs.push_back(std::move(job)); });
    }

    // Runs one request and delivers its reply
    void step()
    {
        QVERIFY(!jobs.empty());
        const auto job = std::move(jobs.front());
        jobs.pop_front();
        job();
        sync->processReplies();
    }

    void settle()
    {
        while (!jobs.empty()) {
            // Never two requests at a time
            QCOMPARE(jobs.size(), size_t(1));
            step();
        }
    }

    void gain()
    {
        sync->focusGained();
        settle();
    }

    void lose()
    {
        sync->focusLost();
        settle();
    }

    LocalState local;
    std::shared_ptr<FakeHost> host = std::make_shared<FakeHost>();
    std::list<std::function<void()>> jobs;
    int wakes = 0;
    std::unique_ptr<ClipboardSync> sync;
};

}

class ClipboardSyncTest : public QObject
{
    Q_OBJECT

private slots:
    void offByDefault()
    {
        const ClipboardSync::Config defaults;
        QVERIFY(!defaults.enabled && !defaults.canSend && !defaults.canFetch);

        for (const auto& config : { ClipboardSync::Config {}, ClipboardSync::Config { false, true, true },
                                    ClipboardSync::Config { true, false, false } }) {
            Fixture f(config);
            f.local.copy("secret");
            f.host->text = "host";
            f.gain();
            f.lose();
            f.gain();
            QCOMPARE(f.local.reads, 0);
            QVERIFY(f.local.writes.isEmpty());
            QCOMPARE(f.host->gets, 0);
            QVERIFY(f.host->posts.isEmpty());
        }
    }

    void sendOnly()
    {
        Fixture f({ true, true, false });
        f.host->text = "host";
        f.local.copyOther();
        f.gain();
        f.local.copy("local");
        f.gain();
        f.lose();
        QCOMPARE(f.host->posts, QByteArrayList { "local" });
        QCOMPARE(f.host->gets, 0);
    }

    void fetchOnly()
    {
        Fixture f({ true, false, true });
        f.local.copy("local");
        f.gain();
        f.host->text = "host";
        f.lose();
        QCOMPARE(f.local.writes, QStringList { "host" });
        QCOMPARE(f.local.reads, 0);
        QVERIFY(f.host->posts.isEmpty());
    }

    void noEcho()
    {
        Fixture f;
        f.local.copy("one");
        f.gain();
        QCOMPARE(f.host->posts, QByteArrayList { "one" });

        // Our own text comes back
        f.lose();
        f.gain();
        QVERIFY(f.local.writes.isEmpty());
        QCOMPARE(f.host->posts.size(), 1);

        // The host's text is not sent back
        f.host->text = "two";
        f.lose();
        QCOMPARE(f.local.writes, QStringList { "two" });

        // Not even if the host doesn't answer in between
        f.host->getReply = Reply { Status::Failed, {} };
        f.lose();
        f.gain();
        QCOMPARE(f.host->posts.size(), 1);
        f.host->getReply.reset();
        f.lose();

        for (int i = 0; i < 3; i++) {
            f.gain();
            f.lose();
        }
        QCOMPARE(f.host->posts.size(), 1);
        QCOMPARE(f.local.writes.size(), 1);

        // Nor if a clipboard tool rewrites it
        f.local.copy("two");
        f.gain();
        QCOMPARE(f.host->posts.size(), 1);
    }

    void sameTextAgainAfterHostChanged()
    {
        Fixture f;
        f.local.copy("one");
        f.gain();
        f.host->text = "two";
        f.lose();
        f.local.copy("one");
        f.gain();
        QCOMPARE(f.host->posts, (QByteArrayList { "one", "one" }));

        // The host's clipboard is unknown when the fetch fails or finds no text
        for (const auto& reply : { Reply { Status::Failed, {} }, Reply { Status::Ok, {} } }) {
            f.host->posts.clear();
            f.host->getReply = reply;
            f.lose();
            f.local.copy("one");
            f.gain();
            QCOMPARE(f.host->posts, QByteArrayList { "one" });
        }
    }

    void copiesWithoutFocusAreNotSent()
    {
        Fixture f;
        f.gain();
        f.lose();
        f.local.copy("secret");
        f.lose();
        QCOMPARE(f.local.reads, 0);
        QVERIFY(f.host->posts.isEmpty());

        // Nor by a send that was waiting for another request
        f.gain();
        f.host->posts.clear();
        f.local.copy("one");
        f.sync->focusGained();
        f.sync->focusLost();
        f.sync->focusGained();
        f.sync->focusLost();
        f.local.copy("secret");
        f.settle();
        QCOMPARE(f.host->posts, QByteArrayList { "one" });
        QCOMPARE(f.local.text, QString("secret"));
    }

    void firstFocus()
    {
        struct { const char* local; const char* host; bool sent; } const cases[] = {
            { "same", "same", false },
            { "a\nb", "a\r\nb", false },
            { "new", "old", true },
            { "new", "", false },
            { nullptr, "old", false },
        };

        for (const auto& c : cases) {
            Fixture f({ true, true, true }, c.local);
            f.host->text = c.host;
            f.gain();
            QCOMPARE(f.host->gets, 1);
            QCOMPARE(f.host->posts.size(), c.sent ? 1 : 0);

            // This costs a request only once
            f.gain();
            QCOMPARE(f.host->gets, 1);
            QCOMPARE(f.host->posts.size(), c.sent ? 1 : 0);
            QVERIFY(f.local.writes.isEmpty());
        }

        // Without permission to read the host's clipboard, there is nothing to compare with
        Fixture f({ true, true, false });
        f.local.copy("one");
        f.gain();
        QCOMPARE(f.host->posts.size(), 1);
        QCOMPARE(f.host->gets, 0);
    }

    void firstFetchFails()
    {
        // Not sent without knowing what the host has, and not tried again until the next focus change
        Fixture f;
        f.local.copy("one");
        f.host->getReply = Reply { Status::Failed, {} };
        f.gain();
        QCOMPARE(f.host->gets, 1);
        QVERIFY(f.host->posts.isEmpty());
        QCOMPARE(f.local.reads, 0);
        f.host->getReply.reset();
        f.gain();
        QCOMPARE(f.host->gets, 2);
        QCOMPARE(f.host->posts.size(), 1);

        // The permission may have been taken away. Sending has its own.
        Fixture g;
        g.local.copy("one");
        g.host->getReply = Reply { Status::Denied, {} };
        g.gain();
        g.lose();
        QCOMPARE(g.host->gets, 1);
        QCOMPARE(g.host->posts.size(), 1);

        // Too large, so the host has something that could be lost
        Fixture h({ true, true, true }, "one");
        h.host->getReply = Reply { Status::TooLarge, {} };
        h.gain();
        QVERIFY(h.host->posts.isEmpty());
        h.host->getReply.reset();
        h.host->text = "two";
        h.lose();
        QCOMPARE(h.local.writes, QStringList { "two" });
        h.host->getReply = Reply { Status::TooLarge, {} };
        h.lose();
        QCOMPARE(h.local.writes.size(), 1);

        // A host that answers with an error document doesn't get anything
        Fixture i;
        i.local.copy("one");
        i.host->text = NOT_FOUND;
        i.gain();
        i.gain();
        i.lose();
        QCOMPARE(i.host->gets, 1);
        QVERIFY(i.host->posts.isEmpty());
        QCOMPARE(i.local.reads, 0);
    }

    void firstFetchFindsNoText()
    {
        constexpr int MAX = ClipboardSync::MAX_TEXT_BYTES;
        const Reply replies[] = { { Status::Ok, {} }, { Status::Ok, "a\xFF" }, { Status::Ok, QByteArray(MAX + 1, 'x') },
                                  { Status::TooLarge, {} } };
        for (const Reply& reply : replies) {
            // Text from before the stream doesn't replace what may be an image or a long text
            Fixture f({ true, true, true }, "before");
            f.host->getReply = reply;
            f.gain();
            f.lose();
            f.gain();
            QVERIFY(f.host->posts.isEmpty());

            // A new copy does, even of the same text
            f.lose();
            f.local.copy("before");
            f.gain();
            QCOMPARE(f.host->posts, QByteArrayList { "before" });

            // Also if it was made before the first focus
            Fixture g({ true, true, true }, "before");
            g.local.copy("during");
            g.host->getReply = reply;
            g.gain();
            QCOMPARE(g.host->posts, QByteArrayList { "during" });
        }
    }

    void focusLostDuringFirstFetch()
    {
        Fixture f;
        f.local.copy("one");
        f.sync->focusGained();
        f.sync->focusLost();
        f.local.copy("secret");
        f.settle();
        QVERIFY(f.host->posts.isEmpty());
        QCOMPARE(f.local.reads, 0);
        QVERIFY(f.local.writes.isEmpty());
    }

    void oldHostTextIsNotApplied()
    {
        Fixture f;
        f.host->text = "old";
        f.local.copyOther();
        f.gain();
        f.lose();
        QVERIFY(f.local.writes.isEmpty());

        f.host->text = "new";
        f.lose();
        QCOMPARE(f.local.writes, QStringList { "new" });
    }

    void emptyHostClipboard()
    {
        // No text at the start still counts as a known state
        Fixture f;
        f.local.copyOther();
        f.gain();
        f.lose();
        QVERIFY(f.local.writes.isEmpty());
        f.host->text = "text";
        f.lose();
        QCOMPARE(f.local.writes, QStringList { "text" });

        // An image on the host, or a busy clipboard
        for (const QByteArray& nothing : { QByteArray(), QByteArray("\0", 1), QByteArray("\xEF\xBB\xBF") }) {
            f.local.copyOther();
            f.host->text = nothing;
            f.lose();
            f.host->text = "text";
            f.lose();
            QCOMPARE(f.local.writes.size(), 1);
        }
    }

    void nothingToSend()
    {
        Fixture f;
        f.local.copyOther();
        f.gain();
        f.local.copy("");
        f.gain();
        f.local.copy(QString(QChar(u'\0')) + "hidden");
        f.gain();
        QVERIFY(f.host->posts.isEmpty());

        // The clipboard isn't read again until it changes
        QCOMPARE(f.local.reads, 3);
        f.gain();
        QCOMPARE(f.local.reads, 3);
    }

    void busyLocalClipboard()
    {
        Fixture f;
        f.local.copy("one");
        f.local.busy = true;
        f.gain();
        QVERIFY(f.host->posts.isEmpty());
        f.local.busy = false;
        f.gain();
        QCOMPARE(f.host->posts, QByteArrayList { "one" });

        f.host->text = "two";
        f.local.busy = true;
        f.lose();
        QVERIFY(f.local.writes.isEmpty());
        f.local.busy = false;
        f.lose();
        QCOMPARE(f.local.writes, QStringList { "two" });
    }

    void lineEnds()
    {
        Fixture f;
        f.local.copy("a\r\nb\nc\rd\r\r\n");
        f.gain();
        QCOMPARE(f.host->posts, QByteArrayList { "a\nb\nc\rd\n" });
        QCOMPARE(f.host->text, QByteArray("a\r\nb\r\nc\rd\r\n"));
        f.lose();
        QVERIFY(f.local.writes.isEmpty());

        // The same text with other line ends is the same
        f.host->text = "a\nb\nc\rd\n";
        f.lose();
        QVERIFY(f.local.writes.isEmpty());

        f.host->text = "x\ny\r\nz";
        f.lose();
        QCOMPARE(f.local.writes, QStringList { "x\r\ny\r\nz" });
        f.gain();
        QCOMPARE(f.host->posts.size(), 1);
    }

    void trailingNuls()
    {
        Fixture f;
        f.local.copy(QString("one") + QChar(u'\0') + QChar(u'\0'));
        f.gain();
        QCOMPARE(f.host->posts, QByteArrayList { "one" });
        f.host->text = QByteArray("one\0", 4);
        f.lose();
        QVERIFY(f.local.writes.isEmpty());
        f.host->text = QByteArray("two\0\0", 5);
        f.lose();
        QCOMPARE(f.local.writes, QStringList { "two" });
    }

    void unicode()
    {
        const QString text = QString::fromUtf8("h\u00E9 \u65E5\u672C e\u0301 \U0001F600\U0001F468\u200D\U0001F469 \uFFFE");
        Fixture f;
        f.local.copy(text);
        f.gain();
        QCOMPARE(f.host->posts, QByteArrayList { text.toUtf8() });
        f.lose();
        QVERIFY(f.local.writes.isEmpty());
        f.host->text = "\xF0\x9F\x98\x80";
        f.lose();
        QCOMPARE(f.local.writes, QStringList { QString::fromUcs4(U"\U0001F600") });

        // Half a surrogate pair becomes a replacement character, once and for all
        f.local.copy(QString("a") + QChar(0xD83D) + "b");
        f.gain();
        QCOMPARE(f.host->posts.last(), QByteArray("a\xEF\xBF\xBD" "b"));
        f.lose();
        QCOMPARE(f.local.writes.size(), 1);

        // A byte order mark doesn't look like a change
        f.local.copy(QString(QChar(0xFEFF)) + "bom");
        f.gain();
        f.host->text = "\xEF\xBB\xBF" "bom";
        f.lose();
        QCOMPARE(f.local.writes.size(), 1);
    }

    void invalidUtf8()
    {
        for (const char* bytes : { "a\xFF", "a\xF0\x9F\x98", "\xED\xA0\x80", "\xC0\x80" }) {
            Fixture f;
            f.gain();
            f.host->text = bytes;
            f.lose();
            QVERIFY(f.local.writes.isEmpty());
        }
    }

    void sizeLimits()
    {
        constexpr int MAX = ClipboardSync::MAX_TEXT_BYTES;
        const QString euro = QString::fromUtf8("\u20AC"); // 3 bytes
        const QString full = euro.repeated(MAX / 3) + QString(MAX % 3, 'x');

        Fixture f;
        f.local.copy(full);
        f.gain();
        QCOMPARE(f.host->posts.size(), 1);
        QCOMPARE(f.host->posts.last().size(), MAX);
        f.local.copy(full + 'x');
        f.gain();
        QCOMPARE(f.host->posts.size(), 1);

        // Line ends count once, whatever they look like
        f.local.copy(QString("\r\n").repeated(MAX));
        f.gain();
        QCOMPARE(f.host->posts.size(), 2);
        f.local.copy(QString("\r\n").repeated(MAX) + 'x');
        f.gain();
        QCOMPARE(f.host->posts.size(), 2);

        f.host->text = QByteArray(MAX, 'y');
        f.lose();
        QCOMPARE(f.local.writes.size(), 1);
        f.host->text = QByteArray(MAX + 1, 'y');
        f.lose();
        f.host->text = QByteArray(3 * MAX, 'y');
        f.lose();
        QCOMPARE(f.local.writes.size(), 1);
        f.host->text = QByteArray("\r\n").repeated(MAX);
        f.lose();
        QCOMPARE(f.local.writes.size(), 2);
    }

    void failedSendIsRepeated()
    {
        for (int i = 0; i < 2; i++) {
            Fixture f;
            f.host->text = "old";
            f.gain();
            f.local.copy("one");
            f.host->throws = i == 0;
            if (i == 1) {
                f.host->postReply = Reply { Status::Failed, {} };
            }
            f.gain();
            QCOMPARE(f.host->posts.size(), 1);

            // The host's old text doesn't replace the new one
            f.host->throws = false;
            f.host->postReply.reset();
            f.lose();
            QVERIFY(f.local.writes.isEmpty());
            f.gain();
            QCOMPARE(f.host->posts, (QByteArrayList { "one", "one" }));
        }
    }

    void sendTimesOutButArrives()
    {
        Fixture f;
        f.local.copy("one");
        f.gain();
        f.local.copy("two");
        f.host->postReply = Reply { Status::Failed, {} };
        f.host->postLands = true;
        f.gain();
        f.lose();
        QVERIFY(f.local.writes.isEmpty());
        f.gain();
        QCOMPARE(f.host->posts, (QByteArrayList { "one", "two" }));
    }

    void severalSendsTimeOut()
    {
        // Any of them may have arrived, in any order
        Fixture f;
        f.host->text = "old";
        f.gain();
        f.host->postReply = Reply { Status::Failed, {} };
        for (const char* text : { "one", "two", "three" }) {
            f.local.copy(text);
            f.gain();
        }
        for (const char* text : { "old", "one", "three", "two" }) {
            f.host->text = text;
            f.lose();
        }
        QVERIFY(f.local.writes.isEmpty());
        QCOMPARE(f.local.text, QString("three"));

        // Later, the same text can be a new copy on the host
        f.host->postReply.reset();
        f.gain();
        QCOMPARE(f.host->text, QByteArray("three"));
        f.host->text = "one";
        f.lose();
        QCOMPARE(f.local.writes, QStringList { "one" });

        // The list doesn't grow forever
        f.host->postReply = Reply { Status::Failed, {} };
        for (int i = 0; i < 100; i++) {
            f.local.copy(QString::number(i));
            f.gain();
        }
        f.host->text = "99";
        f.lose();
        QCOMPARE(f.local.writes.size(), 1);
        f.host->text = "0";
        f.lose();
        QCOMPARE(f.local.writes.size(), 2);
    }

    void deniedDirectionStops()
    {
        Fixture f;
        f.local.copy("one");
        f.host->postReply = Reply { Status::Denied, {} };
        f.gain();
        f.local.copy("two");
        f.gain();
        QCOMPARE(f.host->posts.size(), 1);
        QCOMPARE(f.local.reads, 1);
        f.host->text = "host";
        f.lose();
        QCOMPARE(f.local.writes, QStringList { "host" });

        f.host->getReply = Reply { Status::Denied, {} };
        f.lose();
        const int gets = f.host->gets;
        f.lose();
        QCOMPARE(f.host->gets, gets);
    }

    void unknownRequestStopsEverything()
    {
        // On the first fetch, on a later one, and on a send
        for (int i = 0; i < 3; i++) {
            Fixture f;
            if (i > 0) {
                f.gain();
            }
            (i < 2 ? f.host->getReply : f.host->postReply) = Reply { Status::Unknown, {} };
            f.local.copy("one");
            if (i == 1) {
                f.lose();
            }
            f.gain();
            const int calls = f.local.calls;
            const int gets = f.host->gets;
            QCOMPARE(f.host->posts.size(), i == 2 ? 1 : 0);

            f.local.copy("two");
            f.gain();
            f.lose();
            QCOMPARE(f.host->posts.size(), i == 2 ? 1 : 0);
            QCOMPARE(f.host->gets, gets);
            QCOMPARE(f.local.calls, calls);
        }
    }

    void errorDocumentWithHttp200()
    {
        // From a host that doesn't know the request. Nothing more is sent to it.
        Fixture f({ true, true, false });
        f.local.copy("one");
        f.host->postReply = Reply { Status::Ok, NOT_FOUND };
        f.gain();
        const int calls = f.local.calls;
        f.local.copy("two");
        f.gain();
        f.lose();
        QCOMPARE(f.host->posts.size(), 1);
        QCOMPARE(f.host->gets, 0);
        QCOMPARE(f.local.calls, calls);

        // Not taken for the host's text
        Fixture g;
        g.gain();
        g.host->text = NOT_FOUND;
        g.lose();
        g.host->text = "<root status_code=\"401\" query=\"/\" status_message=\"The client is not authorized.\"/>\n";
        g.lose();
        QVERIFY(g.local.writes.isEmpty());

        // Other markup is text
        const QStringList markup { "<root><a/></root>", "<html>", "<", "<root status_code=\"200\"/>" };
        for (const QString& text : markup) {
            g.host->text = text.toUtf8();
            g.lose();
        }
        QCOMPARE(g.local.writes, markup);
    }

    void localCopyDuringFetchWins()
    {
        Fixture f;
        f.gain();
        f.host->text = "host";
        f.sync->focusLost();
        f.local.copy("local");
        f.settle();
        QVERIFY(f.local.writes.isEmpty());
        QCOMPARE(f.local.text, QString("local"));
        f.gain();
        QCOMPARE(f.host->posts, QByteArrayList { "local" });
        f.lose();
        QVERIFY(f.local.writes.isEmpty());
    }

    void localCopyBeforeWaitingFetchWins()
    {
        // The fetch has to wait for a slow send, and the user copies something in the meantime
        Fixture f;
        f.gain();
        f.local.copy("one");
        f.sync->focusGained();
        f.sync->focusLost();
        f.local.copy("newer");
        f.step();
        f.host->text = "host";
        f.settle();
        QVERIFY(f.local.writes.isEmpty());
        QCOMPARE(f.local.text, QString("newer"));

        // The same with a slow fetch, whose own reply is outdated too
        Fixture g;
        g.gain();
        g.host->text = "host";
        g.sync->focusLost();
        g.local.copy("newer");
        g.sync->focusGained();
        g.sync->focusLost();
        g.settle();
        QVERIFY(g.local.writes.isEmpty());

        // Text from the first fetch doesn't count as a local copy for the second one
        Fixture h;
        h.gain();
        h.host->text = "host";
        h.sync->focusLost();
        h.sync->focusGained();
        h.sync->focusLost();
        h.step();
        h.host->text = "host 2";
        h.settle();
        QCOMPARE(h.local.writes, (QStringList { "host", "host 2" }));
    }

    void quickFocusChanges()
    {
        // The fetch waits for the send, or it would bring back the old text
        Fixture f;
        f.gain();
        f.host->text = "old";
        f.local.copy("new");
        f.sync->focusGained();
        f.sync->focusLost();
        QCOMPARE(f.jobs.size(), size_t(1));
        f.settle();
        QCOMPARE(f.host->posts, QByteArrayList { "new" });
        QVERIFY(f.local.writes.isEmpty());

        // A waiting fetch is dropped when the user is back on the host
        int gets = f.host->gets;
        f.local.copy("newer");
        f.sync->focusGained();
        f.sync->focusLost();
        f.sync->focusGained();
        f.settle();
        QCOMPARE(f.host->gets, gets);

        // Many changes don't pile up
        for (int i = 0; i < 20; i++) {
            f.sync->focusGained();
            f.sync->focusLost();
        }
        f.settle();
        QVERIFY(f.host->gets - gets <= 2);
    }

    void lateReplies()
    {
        for (const bool fetch : { false, true }) {
            // After the request, before the reply is processed
            Fixture f({ true, true, fetch });
            f.local.copy("one");
            if (fetch) {
                f.gain();
                f.host->text = "host";
                f.sync->focusLost();
            }
            else {
                f.sync->focusGained();
            }
            const int wakes = f.wakes;
            QVERIFY(!f.host->cancelled);
            const auto job = f.jobs.front();
            job();
            QCOMPARE(f.wakes, wakes + 1);
            const int calls = f.local.calls;
            f.sync.reset();
            QVERIFY(f.host->cancelled);
            QCOMPARE(f.local.calls, calls);

            // Before the request starts
            const int requests = f.host->gets + f.host->posts.size();
            job();
            QCOMPARE(f.host->gets + f.host->posts.size(), requests);
            QCOMPARE(f.wakes, wakes + 1);
            QCOMPARE(f.local.calls, calls);
        }
    }

    void privateFormats()
    {
        const auto isPrivate = [](const std::map<std::wstring, quint32>& formats) {
            return ClipboardPrivacy::isPrivate([&](const wchar_t* name) { return formats.count(name) != 0; },
                                               [&](const wchar_t* name) { return formats.at(name); });
        };

        QVERIFY(!isPrivate({}));
        QVERIFY(!isPrivate({ { L"HTML Format", 0 } }));
        QVERIFY(isPrivate({ { L"ExcludeClipboardContentFromMonitorProcessing", 1 } }));
        QVERIFY(isPrivate({ { L"Clipboard Viewer Ignore", 1 } }));
        QVERIFY(isPrivate({ { L"Clipboard Viewer Ignore", 0 } }));
        QVERIFY(!isPrivate({ { L"CanIncludeInClipboardHistory", 1 }, { L"CanUploadToCloudClipboard", 1 } }));
        QVERIFY(isPrivate({ { L"CanIncludeInClipboardHistory", 0 }, { L"CanUploadToCloudClipboard", 1 } }));
        QVERIFY(isPrivate({ { L"CanIncludeInClipboardHistory", 1 }, { L"CanUploadToCloudClipboard", 0 } }));
    }

    void lostWake()
    {
        const auto runWithoutWake = [](Fixture& f) {
            const auto job = std::move(f.jobs.front());
            f.jobs.pop_front();
            job();
        };

        // The reply is processed at the next focus change, and nothing stalls
        Fixture f;
        f.sync->focusGained();
        runWithoutWake(f);
        f.host->text = "host";
        f.lose();
        QCOMPARE(f.local.writes, QStringList { "host" });

        f.local.copy("one");
        f.sync->focusGained();
        runWithoutWake(f);
        f.local.copy("two");
        f.gain();
        QCOMPARE(f.host->posts, (QByteArrayList { "one", "two" }));

        f.host->text = "host 2";
        f.sync->focusLost();
        runWithoutWake(f);
        f.gain();
        QCOMPARE(f.local.writes.size(), 2);
        QCOMPARE(f.host->posts.size(), 2);

        // A waiting send doesn't start when the focus is lost
        Fixture g;
        g.local.copy("one");
        g.sync->focusGained();
        runWithoutWake(g);
        g.lose();
        QVERIFY(g.host->posts.isEmpty());
        QCOMPARE(g.local.reads, 0);
    }

    void spuriousWake()
    {
        Fixture f;
        f.sync->processReplies();
        f.local.copy("one");
        f.sync->focusGained();
        f.sync->processReplies();
        QCOMPARE(f.jobs.size(), size_t(1));
        f.settle();
        f.sync->processReplies();
        QCOMPARE(f.host->posts.size(), 1);
    }

    // With the real thread pool, and a request that is still running when the stream ends
    void threads()
    {
        struct SlowHost : ClipboardTransport
        {
            Reply get() override { return {}; }
            Reply post(const QByteArray&) override
            {
                thread = QThread::currentThread();
                started.release();
                proceed.acquire();
                return { Status::Ok, {} };
            }
            // Like a request that is aborted
            void cancel() override { proceed.release(); }
            std::atomic<QThread*> thread { nullptr };
            QSemaphore started, proceed;
        };

        for (const bool endStream : { false, true }) {
            LocalState local;
            local.copy("one");
            auto host = std::make_shared<SlowHost>();
            QSemaphore wakes;
            auto sync = std::make_unique<ClipboardSync>(ClipboardSync::Config { true, true, false },
                                                        std::make_unique<FakeClipboard>(local), host,
                                                        [&wakes]() { wakes.release(); });
            sync->focusGained();
            QVERIFY(host->started.tryAcquire(1, 5000));
            QVERIFY(host->thread != QThread::currentThread());

            if (endStream) {
                // Ends the request too, so that it doesn't keep a thread from the session's cleanup
                sync.reset();
                QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
                QCOMPARE(wakes.available(), 0);
            }
            else {
                host->proceed.release();
                QVERIFY(wakes.tryAcquire(1, 5000));
                sync->processReplies();
                QCOMPARE(local.reads, 1);
            }
        }
    }

    // From the stream menu: these replace the text even where the automatic sync sees no reason to
    void manual()
    {
        using Result = ClipboardSync::ManualResult;

        Fixture f;
        f.local.copy("one");
        f.host->text = "host";
        f.gain();
        QVERIFY(!f.sync->takeManualResult());

        f.sync->sendNow();
        f.settle();
        QCOMPARE(f.host->posts, (QByteArrayList { "one", "one" }));
        QVERIFY(f.sync->takeManualResult() == Result::Sent);
        QVERIFY(!f.sync->takeManualResult());

        f.sync->fetchNow();
        f.settle();
        QCOMPARE(f.local.writes, QStringList { "one" });
        QVERIFY(f.sync->takeManualResult() == Result::Fetched);

        f.host->text.clear();
        f.sync->fetchNow();
        f.settle();
        QVERIFY(f.sync->takeManualResult() == Result::NoText);

        f.host->getReply = Reply { Status::Failed, {} };
        f.sync->fetchNow();
        f.settle();
        QVERIFY(f.sync->takeManualResult() == Result::Failed);

        // Without a request
        f.local.copyOther();
        f.sync->sendNow();
        QVERIFY(f.jobs.empty());
        QVERIFY(f.sync->takeManualResult() == Result::NoText);
        f.local.busy = true;
        f.sync->sendNow();
        QVERIFY(f.sync->takeManualResult() == Result::Failed);
        QCOMPARE(f.host->posts.size(), 2);

        // The automatic sync goes on as before
        f.local.busy = false;
        f.host->getReply.reset();
        f.local.copy("two");
        f.gain();
        QCOMPARE(f.host->posts.last(), QByteArray("two"));
        QVERIFY(!f.sync->takeManualResult());
    }

    void manualFetchBeforeTheFirstFocus()
    {
        Fixture f;
        f.host->text = "host";
        f.sync->fetchNow();
        f.settle();
        QCOMPARE(f.local.writes, QStringList { "host" });
    }

    void manualWaitsForRunningRequest()
    {
        using Result = ClipboardSync::ManualResult;

        Fixture f;
        f.host->text = "host";
        f.sync->focusLost();
        f.sync->fetchNow();
        QCOMPARE(f.jobs.size(), size_t(1));
        f.step();
        QVERIFY(!f.sync->takeManualResult());
        f.step();
        QVERIFY(f.sync->takeManualResult() == Result::Fetched);
    }

    void manualSendAfterFailedFetch()
    {
        Fixture f;
        f.host->getReply = Reply { Status::Failed, {} };
        f.local.copy("one");
        f.sync->focusGained();
        f.sync->sendNow();
        f.settle();
        QCOMPARE(f.host->posts, QByteArrayList { "one" });
        QVERIFY(f.sync->takeManualResult() == ClipboardSync::ManualResult::Sent);
    }

    void manualNeedsPermission()
    {
        Fixture f({ true, false, false });
        QVERIFY(!f.sync->canSend() && !f.sync->canFetch());
        f.local.copy("one");
        f.sync->sendNow();
        f.sync->fetchNow();
        QVERIFY(f.jobs.empty());

        // The host refuses it after all
        Fixture g;
        g.host->postReply = Reply { Status::Denied, {} };
        g.local.copy("one");
        g.sync->sendNow();
        g.settle();
        QVERIFY(g.sync->takeManualResult() == ClipboardSync::ManualResult::Failed);
        QVERIFY(!g.sync->canSend() && g.sync->canFetch());
    }
};

QTEST_GUILESS_MAIN(ClipboardSyncTest)
#include "tst_clipboardsync.moc"
