#include "apollohost.h"

#include <QXmlStreamReader>

namespace {

bool parsePermissions(const QString& text, quint32& permissions)
{
    // Digits only: toUInt() would also accept signs
    if (text.isEmpty()) {
        return false;
    }
    for (const QChar c : text) {
        if (c < QLatin1Char('0') || c > QLatin1Char('9')) {
            return false;
        }
    }

    bool ok;
    permissions = text.toUInt(&ok);
    return ok;
}

bool parseBool(const QString& text)
{
    return text == QLatin1String("true") || text == QLatin1String("1");
}

QString cleanServerCommandName(QString name)
{
    if (name.size() > ApolloHost::MAX_SERVER_COMMAND_LENGTH) {
        name.truncate(ApolloHost::MAX_SERVER_COMMAND_LENGTH);
        if (name.at(name.size() - 1).isHighSurrogate()) {
            name.chop(1);
        }
    }

    for (QChar& c : name) {
        const ushort u = c.unicode();
        const bool isBidiControl = u == 0x061C || u == 0x200E || u == 0x200F ||
                (u >= 0x202A && u <= 0x202E) || (u >= 0x2066 && u <= 0x2069);
        if (isBidiControl || c.category() == QChar::Other_Control ||
                c.category() == QChar::Separator_Line || c.category() == QChar::Separator_Paragraph) {
            c = QLatin1Char(' ');
        }
    }

    return name.trimmed();
}

}

ApolloHost ApolloHost::fromServerInfo(const QString& serverInfo, bool overHttps)
{
    ApolloHost host;

    QXmlStreamReader reader(serverInfo);
    if (!reader.readNextStartElement() || reader.name() != QLatin1String("root")) {
        return ApolloHost();
    }

    while (reader.readNextStartElement()) {
        if (reader.name() == QLatin1String("Permission")) {
            if (!parsePermissions(reader.readElementText(QXmlStreamReader::SkipChildElements), host.permissions)) {
                return ApolloHost();
            }
            host.isApollo = true;
        }
        else if (reader.name() == QLatin1String("VirtualDisplayCapable")) {
            host.virtualDisplayCapable = parseBool(reader.readElementText(QXmlStreamReader::SkipChildElements));
        }
        else if (reader.name() == QLatin1String("VirtualDisplayDriverReady")) {
            host.virtualDisplayDriverReady = parseBool(reader.readElementText(QXmlStreamReader::SkipChildElements));
        }
        else if (reader.name() == QLatin1String("DisplaySwitchCapable")) {
            host.displaySwitchCapable = parseBool(reader.readElementText(QXmlStreamReader::SkipChildElements));
        }
        else if (reader.name() == QLatin1String("ServerCommand") && host.serverCommands.size() < MAX_SERVER_COMMANDS) {
            // Never leave one out, not even an empty one: that would shift the index of the commands after it
            host.serverCommands.append(cleanServerCommandName(reader.readElementText(QXmlStreamReader::SkipChildElements)));
        }
        else {
            reader.skipCurrentElement();
        }
    }

    if (reader.hasError() || !host.isApollo) {
        return ApolloHost();
    }

    if (!overHttps) {
        // Apollo always reports Permission 0 over HTTP. It means "unknown", so don't keep it.
        ApolloHost httpHost;
        httpHost.isApollo = true;
        return httpHost;
    }

    host.isConfirmed = true;
    return host;
}

QString ApolloHost::validateAppUuid(const QString& uuid)
{
    if (uuid.size() != 36) {
        return QString();
    }

    for (int i = 0; i < uuid.size(); i++) {
        const ushort u = uuid.at(i).unicode();
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (u != '-') {
                return QString();
            }
        }
        else if (!((u >= '0' && u <= '9') || (u >= 'a' && u <= 'f') || (u >= 'A' && u <= 'F'))) {
            return QString();
        }
    }

    return uuid;
}

bool ApolloHost::update(const ApolloHost& newer)
{
    // An Apollo host's HTTP reply says nothing new about what we learned over HTTPS. An HTTP reply without
    // the Apollo fields does: we only end up with one if this host no longer accepts our certificate,
    // so it was replaced by other host software.
    if (isConfirmed && newer.isApollo && !newer.isConfirmed) {
        return false;
    }

    if (*this == newer) {
        return false;
    }

    *this = newer;
    return true;
}
