#include "clipboardsync.h"

#include <QCryptographicHash>
#include <QMutex>
#include <QMutexLocker>
#include <QStringConverter>
#include <QThreadPool>
#include <QXmlStreamReader>

#include <utility>

// What a worker thread needs. It can outlive the ClipboardSync.
struct ClipboardSync::Shared
{
    QMutex lock;
    bool stopped = false;
    std::function<void()> wake;
    std::optional<ClipboardTransport::Reply> reply;
};

namespace {

QString canonical(const QString& text)
{
    qsizetype end = text.indexOf(QChar(u'\0'));
    if (end < 0) {
        end = text.size();
    }

    qsizetype start = 0;
    while (start < end && text.at(start) == QChar::ByteOrderMark) {
        start++;
    }

    // The host turns LF into CRLF
    QString result;
    result.reserve(end - start);
    for (qsizetype i = start; i < end; i++) {
        if (text.at(i) == u'\n') {
            while (result.endsWith(u'\r')) {
                result.chop(1);
            }
        }
        result += text.at(i);
    }
    return result;
}

QByteArray hash(const QByteArray& utf8)
{
    return QCryptographicHash::hash(utf8, QCryptographicHash::Sha256);
}

// Hosts can send <root status_code="4xx"/> with HTTP 200: stock ones for unknown paths,
// and Apollo if it doesn't accept the client certificate
bool isErrorDocument(const QByteArray& body)
{
    if (!body.startsWith('<')) {
        return false;
    }

    QXmlStreamReader xml(body);
    if (!xml.readNextStartElement() || xml.name() != QLatin1String("root")) {
        return false;
    }

    const auto attributes = xml.attributes();
    return attributes.hasAttribute(QLatin1String("status_code")) &&
            attributes.value(QLatin1String("status_code")) != QLatin1String("200");
}

}

QByteArray ClipboardSync::toUtf8(const QString& text)
{
    // Turns lone surrogates into U+FFFD. QString::toUtf8() can drop them, depending on the Qt version.
    QStringEncoder encoder(QStringEncoder::Utf8, QStringEncoder::Flag::Stateless);
    return encoder(canonical(text));
}

QString ClipboardSync::fromUtf8(const QByteArray& utf8)
{
    QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    const QString text = decoder(utf8);
    return decoder.hasError() ? QString() : canonical(text);
}

ClipboardSync::ClipboardSync(const Config& config, std::unique_ptr<LocalClipboard> local,
                             std::shared_ptr<ClipboardTransport> transport, std::function<void()> wake,
                             Runner runner)
    : m_Config(config),
      m_Local(std::move(local)),
      m_Transport(std::move(transport)),
      m_Runner(std::move(runner)),
      m_Shared(std::make_shared<Shared>())
{
    m_Shared->wake = std::move(wake);

    if (!m_Runner) {
        m_Runner = [](std::function<void()> job) {
            QThreadPool::globalInstance()->start(std::move(job));
        };
    }

    if (!m_Config.enabled || !m_Local || !m_Transport) {
        stop();
        return;
    }

    m_StartSequence = m_Local->sequence();
}

ClipboardSync::~ClipboardSync()
{
    stop();
}

void ClipboardSync::stop()
{
    m_Config = Config();
    m_Next = Action::None;
    m_HostHash.reset();
    m_SentHashes.clear();

    {
        QMutexLocker locker(&m_Shared->lock);
        m_Shared->stopped = true;
        m_Shared->wake = nullptr;
        m_Shared->reply.reset();
    }

    if (m_Transport) {
        m_Transport->cancel();
    }
}

void ClipboardSync::focusGained()
{
    // In case wake didn't get through, for example because the event queue was full
    processReplies();

    if (m_Config.enabled) {
        // This replaces a waiting fetch: the user is back on the host
        m_Next = Action::Send;
        m_NextIsManual = false;
        runNext();
    }
}

void ClipboardSync::focusLost()
{
    if (m_Config.enabled) {
        // This replaces a waiting send: what gets copied now is not meant for the host yet
        m_Next = Action::Fetch;
        m_NextIsManual = false;
        m_HostHashIsCurrent = false;
        // Not when the fetch starts, which can be much later: whatever is copied here from now on is newer
        m_FocusLostSequence = m_Local->sequence();
        // See focusGained(). Only now, so that a waiting send doesn't start.
        processReplies();
        runNext();
    }
}

void ClipboardSync::sendNow()
{
    if (canSend()) {
        m_Next = Action::Send;
        m_NextIsManual = true;
        runNext();
    }
}

void ClipboardSync::fetchNow()
{
    if (canFetch()) {
        m_Next = Action::Fetch;
        m_NextIsManual = true;
        // Whatever is copied here from now on is newer
        m_FocusLostSequence = m_Local->sequence();
        runNext();
    }
}

void ClipboardSync::runNext()
{
    // One request at a time. Otherwise a fetch could overtake a send and bring back the old text.
    if (m_Running != Action::None) {
        return;
    }

    m_RunningIsManual = std::exchange(m_NextIsManual, false);

    switch (std::exchange(m_Next, Action::None)) {
    case Action::Send:
        if (!m_RunningIsManual && m_Config.canFetch && !m_HostHash) {
            // First ask what the host has. Then its clipboard isn't replaced by the same text, and we can tell
            // if it changes. Otherwise old text from the host would replace, for example, a local image when
            // the window loses focus.
            m_Next = Action::Send;
            fetch();
        }
        else {
            send();
        }
        break;
    case Action::Fetch:
        fetch();
        break;
    case Action::None:
        break;
    }
}

void ClipboardSync::send()
{
    if (!m_Config.canSend || (!m_RunningIsManual && m_HandledSequence == m_Local->sequence())) {
        return;
    }

    const LocalClip clip = m_Local->read(MAX_TRANSFER_BYTES);

    if (clip.kind == LocalClip::Kind::Text) {
        const QByteArray body = toUtf8(clip.text);

        if (!body.isEmpty() && body.size() <= MAX_TEXT_BYTES) {
            const QByteArray bodyHash = hash(body);

            // Sending the same text again would remove its formatting on the host
            if (m_RunningIsManual || !m_HostHashIsCurrent || m_HostHash != bodyHash) {
                m_RequestSequence = clip.sequence;
                m_SentHashes.removeOne(bodyHash);
                m_SentHashes.append(bodyHash);
                if (m_SentHashes.size() > MAX_SENT_HASHES) {
                    m_SentHashes.removeFirst();
                }
                request(Action::Send, body);
                return;
            }
        }
    }

    if (clip.kind != LocalClip::Kind::Unavailable) {
        m_HandledSequence = clip.sequence;
    }
    if (m_RunningIsManual) {
        m_ManualResult = clip.kind == LocalClip::Kind::Unavailable ? ManualResult::Failed : ManualResult::NoText;
    }
}

void ClipboardSync::fetch()
{
    if (m_Config.canFetch) {
        m_RequestSequence = m_FocusLostSequence;
        request(Action::Fetch);
    }
}

void ClipboardSync::request(Action action, const QByteArray& body)
{
    m_Running = action;

    m_Runner([shared = m_Shared, transport = m_Transport, action, body]() {
        {
            QMutexLocker locker(&shared->lock);
            if (shared->stopped) {
                return;
            }
        }

        ClipboardTransport::Reply reply;
        try {
            reply = action == Action::Send ? transport->post(body) : transport->get();
        } catch (...) {
            // Nothing about the error is kept or logged
            reply = ClipboardTransport::Reply();
        }

        // Calling wake with the lock held means that it can't run after the ClipboardSync is gone
        QMutexLocker locker(&shared->lock);
        if (!shared->stopped) {
            shared->reply = std::move(reply);
            shared->wake();
        }
    });
}

void ClipboardSync::processReplies()
{
    std::optional<ClipboardTransport::Reply> reply;
    {
        QMutexLocker locker(&m_Shared->lock);
        reply = std::exchange(m_Shared->reply, std::nullopt);
    }

    if (!reply) {
        return;
    }

    if (m_RunningIsManual) {
        // Unless it turns out better below
        m_ManualResult = ManualResult::Failed;
    }

    const Action finished = std::exchange(m_Running, Action::None);
    if (reply->status == ClipboardTransport::Status::Unknown) {
        stop();
    }
    else if (finished == Action::Send) {
        handleSendReply(*reply);
    }
    else {
        handleFetchReply(*reply);
    }

    runNext();
}

void ClipboardSync::handleSendReply(const ClipboardTransport::Reply& reply)
{
    if (reply.status == ClipboardTransport::Status::Ok) {
        if (!reply.body.isEmpty()) {
            // Apollo's reply is empty. This host doesn't know the request, so leave it alone.
            stop();
            return;
        }

        if (m_RunningIsManual) {
            m_ManualResult = ManualResult::Sent;
        }
        m_HandledSequence = m_RequestSequence;
        m_HostHash = m_SentHashes.last();
        m_SentHashes.clear();
        // If the focus was lost in the meantime, a fetch is waiting
        m_HostHashIsCurrent = m_Next != Action::Fetch;
        return;
    }

    if (reply.status == ClipboardTransport::Status::Denied) {
        m_Config.canSend = false;
        m_SentHashes.removeLast();
    }
    // Otherwise the text is sent again when the focus comes back
}

void ClipboardSync::handleFetchReply(const ClipboardTransport::Reply& reply)
{
    if (reply.status == ClipboardTransport::Status::Denied) {
        m_Config.canFetch = false;
        return;
    }
    if (reply.status == ClipboardTransport::Status::Failed) {
        if (!m_HostHash && m_Next == Action::Send && !m_NextIsManual) {
            // Without knowing what the host has, wait for the next focus change
            m_Next = Action::None;
        }
        return;
    }
    if (isErrorDocument(reply.body)) {
        if (!m_HostHash) {
            // This host never gave us its clipboard, so it doesn't get ours either
            stop();
        }
        return;
    }

    QByteArray utf8;
    QString text;
    if (reply.status == ClipboardTransport::Status::Ok && reply.body.size() <= MAX_TRANSFER_BYTES) {
        text = fromUtf8(reply.body);
        utf8 = toUtf8(text);
    }

    if (utf8.isEmpty() || utf8.size() > MAX_TEXT_BYTES) {
        // No text, or text that we don't take
        if (m_RunningIsManual) {
            m_ManualResult = ManualResult::NoText;
        }
        if (!m_HostHash) {
            m_HostHash = hash(QByteArray());

            // For an image, files, a busy clipboard and nothing at all, Apollo sends the same empty reply. So don't
            // replace it with something that may have been copied long before the stream. A new copy is sent.
            m_HandledSequence = m_StartSequence;
        }
        return;
    }

    const QByteArray textHash = hash(utf8);
    const bool isNew = m_HostHash && m_HostHash != textHash && !m_SentHashes.contains(textHash);

    if (isNew || m_RunningIsManual) {
        text.replace(u'\n', QLatin1String("\r\n"));
        if (m_Local->write(text, m_RequestSequence)) {
            m_HandledSequence = m_Local->sequence();
            if (m_RunningIsManual) {
                m_ManualResult = ManualResult::Fetched;
            }
            // A waiting fetch may still replace this, as it isn't the user's copy
            m_FocusLostSequence = *m_HandledSequence;
        }
        else if (m_Local->sequence() == m_RequestSequence) {
            // The clipboard was busy, so the text is still new next time
            return;
        }
        // else something was copied here in the meantime, and the newest copy wins

        m_SentHashes.clear();
    }

    m_HostHash = textHash;
    m_HostHashIsCurrent = m_Next != Action::Fetch;
}
