#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

// What the panel of the stream menu shows, without any sizes or colors. StreamMenuModel::view() makes it and
// menupanel.cpp draws it.
struct MenuView
{
    struct Row
    {
        QString digit;  // Empty if no digit picks this row
        QString label;
        QString detail; // On the right: a shortcut, or a state
        bool submenu = false;
        bool selected = false;
        bool warning = false;    // Ends the stream or the game
        bool firstOfGroup = false;
        bool hostText = false;   // The label may have any length, so it may be shortened
    };

    struct Hint
    {
        QStringList keys; // "Left" and "Right" are drawn as arrows
        QString label;
    };

    QString title; // Empty for a message without the menu
    int page = 0;
    int pages = 0;
    QVector<Row> rows;
    QString status;  // Instead of rows: loading, an error, or an empty list
    QString message; // May have several lines. All but the first may be shortened.
    QVector<Hint> hints;
};
