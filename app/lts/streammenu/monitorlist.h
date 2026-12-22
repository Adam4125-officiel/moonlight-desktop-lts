#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>
#include <QVector>

// The messages of /actions/displays, an API of apollo-lts hosts with DisplaySwitchCapable
// (docs/lts/FEATURE-display-list.md there)

struct HostMonitor
{
    QString id; // Only to send back
    QString label; // Any text. Clean it before showing it.
    bool capturing = false; // The one being streamed. None or two are possible.
};

// In the host's order. Empty if this isn't a valid list.
QVector<HostMonitor> parseMonitorList(const QByteArray& json);

QUrl monitorListUrl(const QUrl& baseUrl);

// To be sent as a POST without a body
QUrl monitorSwitchUrl(const QUrl& baseUrl, const QString& id, bool centerCursor);

// Whether this is the reply of a host that switches to this monitor
bool isMonitorSwitchReply(const QByteArray& json, const QString& id);
