#pragma once

#include <QString>

// Keeps each line of the stream menu within the width at which the overlay would wrap it, and a full page within the
// overlay's 1024 byte buffer
constexpr int MAX_MENU_LABEL_LENGTH = 40;

// Text from the host as one short line of printable ASCII, because the overlay's font has nothing else.
// Text without anything readable gives the placeholder.
QString menuLabel(const QString& text, const QString& placeholder);
