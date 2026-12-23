#pragma once

#include <QString>

// Keeps each line of the stream menu within the width at which the overlay would wrap it, and a full page within the
// overlay's 1024 byte buffer
constexpr int MAX_MENU_LABEL_LENGTH = 40;

// Text from the host as one short line of printable ASCII, because the font of the menu's plain text form has nothing
// else. Text without anything readable gives the placeholder.
QString menuLabel(const QString& text, const QString& placeholder, int maxLength = MAX_MENU_LABEL_LENGTH);

// The lines of one of our own messages, which may contain a menuName(), as printable ASCII
QString menuPlainText(const QString& message);

// Longer than any row, which shortens it to the width there is
constexpr int MAX_MENU_NAME_LENGTH = 80;

// Text from the host as one line that keeps letters of every script, for the panel of the menu. Without control and
// bidirectional formatting characters and with a limited length.
QString menuName(const QString& text, const QString& placeholder);
