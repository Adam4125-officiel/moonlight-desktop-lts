#pragma once

#include "menuview.h"

#include <QImage>
#include <QRect>
#include <QSize>
#include <QStringList>
#include <QVector>

// Draws the stream menu and its messages as a panel. Layout and drawing are separate, so that the tests can check that
// nothing overlaps or is cut off.
//
// It uses QPainter on a QImage, which needs no window and works on any thread. One pixel of the image is one pixel of
// the window, whatever the scaling of the display.

struct MenuPanelLayout
{
    enum class Font { Title, Label, Detail, Key };
    enum class Color { Normal, Quiet, Warning, OnSelection, QuietOnSelection };

    struct Text
    {
        QString text;
        QRect rect;
        Font font = Font::Label;
        Color color = Color::Normal;
        bool centered = false;  // Otherwise on the left
        bool shortened = false; // Ends with an ellipsis, because there was no room
    };

    struct Row
    {
        QRect rect;
        bool selected = false;
        bool warning = false;
    };

    // The box around a digit or a key
    struct Badge
    {
        QRect rect;
        bool onSelection = false;
        bool round = false; // A button of a controller
    };

    struct Arrow
    {
        QRect rect;
        bool left = false;
        Color color = Color::Quiet;
    };

    int unit = 0; // The size of the label font in pixels. Everything else follows from it.
    QSize size;   // With the transparent margin that keeps the panel away from the edge of the window
    QRect panel;
    QRect stripe; // At the left of a message without the menu
    QVector<Row> rows;
    QVector<Badge> badges;
    QVector<Arrow> arrows;
    QVector<QRect> lines;
    QVector<Text> texts;
};

// Segoe UI, which every Windows has, or else the font of the app's interface. Qt takes letters that it doesn't have
// from other fonts of the system.
QStringList menuFontFamilies();

// The layout is never larger than the window, unless the window is too small to read anything in it. Then the image
// is cut. The unit is 0 if there is no usable font or nothing to show.
MenuPanelLayout layoutMenuPanel(const MenuView& view, const QSize& window, const QStringList& families = menuFontFamilies());

// Format_ARGB32, so not premultiplied, because every renderer blends the overlay like that. Transparent pixels are
// black like the shadow. A null image if there is nothing to draw or no usable font.
QImage drawMenuPanel(const MenuView& view, const QSize& window, const QStringList& families = menuFontFamilies());
