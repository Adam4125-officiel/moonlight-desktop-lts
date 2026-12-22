#include "monitorlist.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

// Far more than any host sends
constexpr int MAX_JSON_SIZE = 256 * 1024;
constexpr int MAX_MONITORS = 64;
constexpr int MAX_ID_LENGTH = 512;

QJsonObject parseObject(const QByteArray& json)
{
    return json.size() <= MAX_JSON_SIZE ? QJsonDocument::fromJson(json).object() : QJsonObject();
}

}

QVector<HostMonitor> parseMonitorList(const QByteArray& json)
{
    QVector<HostMonitor> monitors;

    const QJsonArray displays = parseObject(json).value(QLatin1String("displays")).toArray();
    for (const QJsonValue& value : displays) {
        const QJsonObject display = value.toObject();

        HostMonitor monitor;
        monitor.id = display.value(QLatin1String("id")).toString();
        monitor.label = display.value(QLatin1String("label")).toString();
        monitor.capturing = display.value(QLatin1String("capturing")).toBool();

        // Without an id there is no way to pick it
        if (!monitor.id.isEmpty() && monitor.id.size() <= MAX_ID_LENGTH && monitors.size() < MAX_MONITORS) {
            monitors.append(monitor);
        }
    }
    return monitors;
}

QUrl monitorListUrl(const QUrl& baseUrl)
{
    QUrl url(baseUrl);
    url.setPath(QStringLiteral("/actions/displays"));
    return url;
}

QUrl monitorSwitchUrl(const QUrl& baseUrl, const QString& id, bool centerCursor)
{
    QUrl url = monitorListUrl(baseUrl);
    QString query = QStringLiteral("id=") + QString::fromLatin1(QUrl::toPercentEncoding(id));
    if (centerCursor) {
        query += QStringLiteral("&centerCursor=1");
    }
    url.setQuery(query, QUrl::StrictMode);
    return url;
}

bool isMonitorSwitchReply(const QByteArray& json, const QString& id)
{
    return parseObject(json).value(QLatin1String("id")).toString() == id;
}
