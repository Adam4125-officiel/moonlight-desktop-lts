#pragma once

#include <QByteArray>
#include <QByteArrayList>
#include <QString>

#include <functional>
#include <memory>
#include <optional>
#include <utility>

// Text clipboard sync with an Apollo host, over GET and POST /actions/clipboard?type=text on HTTPS.
//
// - Stream window gains focus: send the local text, if the local clipboard changed and the host doesn't have
//   the same text. The first time, this needs a fetch to know what the host has. If that isn't text, or too
//   much of it, only text that was copied after the stream started is sent.
// - Stream window loses focus: fetch the host's text, and apply it if the host clipboard changed.
//
// There is no polling. Clipboards hold passwords: never log their contents or put them in error text.

struct LocalClip
{
    enum class Kind
    {
        Unavailable, // Another program has the clipboard open. Try again at the next focus change.
        Nothing,     // No text, too much of it, or text that must not leave this PC
        Text
    };

    Kind kind = Kind::Unavailable;
    QString text;
    quint32 sequence = 0;
};

// The clipboard of this PC. Only used on the GUI thread. Nothing in here may wait or retry.
class LocalClipboard
{
public:
    virtual ~LocalClipboard() = default;

    // Changes whenever the clipboard does
    virtual quint32 sequence() = 0;

    // maxLength is in UTF-16 code units
    virtual LocalClip read(int maxLength) = 0;

    // Returns false and leaves the clipboard alone if it changed since expectedSequence
    virtual bool write(const QString& text, quint32 expectedSequence) = 0;
};

// The requests to the host. Called on a worker thread, one at a time, and may block until a timeout.
// A call can outlive the stream, so implementations must own copies of the host's address, HTTPS port
// and pinned certificate instead of pointing to the session or NvComputer.
class ClipboardTransport
{
public:
    enum class Status
    {
        Failed,   // No reply or any other error, including HTTP 500 (clipboard busy). May work next time.
        Denied,   // HTTP 4xx: no permission. This direction isn't tried again during this stream.
        Unknown,  // HTTP 404: the host doesn't know the request. Nothing is tried again during this stream.
        TooLarge, // The host's text is longer than ClipboardSync::MAX_TRANSFER_BYTES
        Ok        // HTTP 200, which is not yet a success: stock hosts may send it with an error document
    };

    struct Reply
    {
        Status status = Status::Failed;
        QByteArray body;
    };

    virtual ~ClipboardTransport() = default;

    // The body must be the exact bytes
    virtual Reply get() = 0;

    // The body is UTF-8, to be sent as text/plain
    virtual Reply post(const QByteArray& body) = 0;

    // Called on the GUI thread, maybe during a request. Ends it soon, and later ones at once, without waiting.
    virtual void cancel() = 0;
};

// Create one when the stream has started and destroy it when the stream ends, both on the GUI thread like
// all other calls. Destroying it doesn't wait for a running request, and nothing touches the clipboard or
// calls wake afterwards.
//
// Qt's event loop doesn't run during a stream, so replies don't come as signals. Instead, wake is called on
// a worker thread and must make the GUI thread call processReplies(), without calling it directly.
class ClipboardSync
{
public:
    // Our own limit in each direction, as UTF-8 with LF line ends. Longer text is skipped, never cut.
    static constexpr int MAX_TEXT_BYTES = 1024 * 1024;

    // The same text before its line ends are converted: CRLF takes twice the space of LF
    static constexpr int MAX_TRANSFER_BYTES = 2 * MAX_TEXT_BYTES;

    // The defaults do nothing at all
    struct Config
    {
        bool enabled = false; // The user's setting
        bool canSend = false; // Confirmed Apollo host, with the clipboard set and the view or launch permissions
        bool canFetch = false; // The same with the clipboard read permission
    };

    using Runner = std::function<void(std::function<void()>)>;

    // The runner executes a function on a worker thread. The default is Qt's global thread pool.
    ClipboardSync(const Config& config, std::unique_ptr<LocalClipboard> local,
                  std::shared_ptr<ClipboardTransport> transport, std::function<void()> wake,
                  Runner runner = Runner());
    ~ClipboardSync();

    ClipboardSync(const ClipboardSync&) = delete;
    ClipboardSync& operator=(const ClipboardSync&) = delete;

    void focusGained();
    void focusLost();
    void processReplies();

    // For the stream menu. Unlike the automatic sync, these always replace the text on the other side.
    enum class ManualResult
    {
        Sent,
        Fetched,
        NoText, // No text there, too much of it, or text that must not leave this PC
        Failed
    };

    bool canSend() const { return m_Config.enabled && m_Config.canSend; }
    bool canFetch() const { return m_Config.enabled && m_Config.canFetch; }
    void sendNow();
    void fetchNow();

    // How the last of these ended, once. Ask after each call of sendNow() and processReplies().
    std::optional<ManualResult> takeManualResult() { return std::exchange(m_ManualResult, std::nullopt); }

    // Both give the form that is compared: no CR before LF, nothing after a NUL, no byte order mark
    static QByteArray toUtf8(const QString& text);
    static QString fromUtf8(const QByteArray& utf8); // Empty if it isn't valid

private:
    struct Shared;
    enum class Action { None, Send, Fetch };

    void stop();
    void runNext();
    void send();
    void fetch();
    void request(Action action, const QByteArray& body = QByteArray());
    void handleSendReply(const ClipboardTransport::Reply& reply);
    void handleFetchReply(const ClipboardTransport::Reply& reply);

    Config m_Config;
    std::unique_ptr<LocalClipboard> m_Local;
    std::shared_ptr<ClipboardTransport> m_Transport;
    Runner m_Runner;
    std::shared_ptr<Shared> m_Shared;

    Action m_Running = Action::None;
    Action m_Next = Action::None;

    // Whether the user asked for them. A focus change can replace the next one, which then has no result.
    bool m_RunningIsManual = false;
    bool m_NextIsManual = false;
    std::optional<ManualResult> m_ManualResult;

    // The local clipboard that the running request sends or may replace, the one when the focus was last lost,
    // and the last one that needs no more sending
    quint32 m_RequestSequence = 0;
    quint32 m_FocusLostSequence = 0;
    quint32 m_StartSequence = 0;
    std::optional<quint32> m_HandledSequence;

    // Hashes of the host's last known text, and of what was sent since the last success, newest last. Failed
    // sends may have arrived, even late, and such text must not come back as if it were new.
    static constexpr int MAX_SENT_HASHES = 16;
    std::optional<QByteArray> m_HostHash;
    QByteArrayList m_SentHashes;

    // m_HostHash was seen on the host since the stream window last had the focus, or during this focus
    bool m_HostHashIsCurrent = false;
};
