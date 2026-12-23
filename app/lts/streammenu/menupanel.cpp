#include "menupanel.h"

#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>

#include <cmath>

using Layout = MenuPanelLayout;

namespace {

// Dark and neutral like the app's own pages, with the indigo of its toolbar for the selection
constexpr QRgb PANEL_COLOR = qRgba(0x1D, 0x1E, 0x24, 0xF4);
constexpr QRgb EDGE_COLOR = qRgba(0xFF, 0xFF, 0xFF, 0x24);
constexpr QRgb LINE_COLOR = qRgba(0xFF, 0xFF, 0xFF, 0x1C);
constexpr QRgb SELECTION_COLOR = qRgb(0x3F, 0x51, 0xB5);
constexpr QRgb WARNING_SELECTION_COLOR = qRgb(0xA8, 0x36, 0x3C);
constexpr QRgb BADGE_COLOR = qRgba(0xFF, 0xFF, 0xFF, 0x18);
constexpr QRgb BADGE_ON_SELECTION_COLOR = qRgba(0xFF, 0xFF, 0xFF, 0x30);
constexpr QRgb STRIPE_COLOR = qRgb(0x7C, 0x8B, 0xE0);

// In units, the size of the label font
constexpr double MARGIN = 1.1;
constexpr double PADDING = 0.6;       // Between the edge of the panel and the rows
constexpr double ROW_PADDING = 0.7;   // Inside a row
constexpr double ROW_HEIGHT = 2.0;
constexpr double TITLE_HEIGHT = 2.7;
constexpr double FOOTER_PADDING = 0.75; // Below the keys
constexpr double GROUP_GAP = 0.9;     // With the line in the middle
constexpr double TEXT_LINE_HEIGHT = 1.6;
constexpr double BADGE_SIZE = 1.45;
constexpr double KEY_HEIGHT = 1.35;
constexpr double GAP = 0.75;          // Between a badge and its label
constexpr double COLUMN_GAP = 1.6;    // Between a label and what is on the right
constexpr double ARROW_WIDTH = 1.15;  // The column of the arrows
constexpr double MIN_WIDTH = 25.0;    // So that most pages have the same width
constexpr double MAX_HOST_TEXT_WIDTH = 19.0;
constexpr double MIN_HOST_TEXT_WIDTH = 6.0;

constexpr int MIN_UNIT = 6;

struct Fonts
{
    Fonts(const QStringList& families, int unit)
        : title(make(families, unit * 1.2, QFont::DemiBold)),
          label(make(families, unit, QFont::Normal)),
          detail(make(families, unit * 0.82, QFont::Normal)),
          key(make(families, unit * 0.78, QFont::DemiBold))
    {
    }

    static QFont make(const QStringList& families, double size, QFont::Weight weight)
    {
        QFont font(families);
        font.setPixelSize(qMax(1, qRound(size)));
        font.setWeight(weight);
        // The colored edges of ClearType need an opaque background
        font.setStyleStrategy(QFont::StyleStrategy(QFont::PreferAntialias | QFont::NoSubpixelAntialias));
        font.setHintingPreference(QFont::PreferVerticalHinting);
        return font;
    }

    const QFont& get(Layout::Font font) const
    {
        switch (font) {
        case Layout::Font::Title:
            return title;
        case Layout::Font::Detail:
            return detail;
        case Layout::Font::Key:
            return key;
        default:
            return label;
        }
    }

    QFont title, label, detail, key;
};

QRgb rgb(Layout::Color color)
{
    switch (color) {
    case Layout::Color::Quiet:
        return qRgb(0xA6, 0xA9, 0xB6);
    case Layout::Color::Warning:
        return qRgb(0xF0, 0x9A, 0x96);
    case Layout::Color::OnSelection:
        return qRgb(0xFF, 0xFF, 0xFF);
    case Layout::Color::QuietOnSelection:
        return qRgb(0xD9, 0xDC, 0xF2);
    default:
        return qRgb(0xEE, 0xEF, 0xF4);
    }
}

// Places everything for one size of the font
class Builder
{
public:
    Builder(const MenuView& view, const QStringList& families, int unit, int maxWidth)
        : m_View(view), m_Fonts(families, unit), m_MaxWidth(maxWidth)
    {
        m_Layout.unit = unit;
    }

    bool fontWorks() const { return width(QStringLiteral("Mm"), Layout::Font::Label) > 1; }

    Layout build()
    {
        const int margin = px(MARGIN);
        m_Left = margin + px(PADDING);
        m_Width = contentWidth();
        m_Y = margin;

        if (m_View.title.isEmpty()) {
            addMessagePanel();
        }
        else {
            addTitle();
            for (const MenuView::Row& row : m_View.rows) {
                addRow(row);
            }
            if (!m_View.status.isEmpty()) {
                addLines(m_View.status, Layout::Color::Quiet);
            }
            if (!m_View.message.isEmpty()) {
                if (!m_View.rows.isEmpty()) {
                    addSeparator();
                }
                addLines(m_View.message, Layout::Color::Normal);
            }
            addFooter();
        }

        m_Layout.panel = QRect(margin, margin, m_Width + 2 * px(PADDING), m_Y - margin);
        m_Layout.size = QSize(m_Layout.panel.width() + 2 * margin, m_Layout.panel.height() + 2 * margin);
        return m_Layout;
    }

private:
    int px(double units) const { return qRound(units * m_Layout.unit); }

    int width(const QString& text, Layout::Font font) const
    {
        return int(std::ceil(QFontMetricsF(m_Fonts.get(font)).horizontalAdvance(text)));
    }

    bool hasBadges() const
    {
        for (const MenuView::Row& row : m_View.rows) {
            if (!row.digit.isEmpty()) {
                return true;
            }
        }
        return false;
    }

    bool hasArrows() const
    {
        for (const MenuView::Row& row : m_View.rows) {
            if (row.submenu) {
                return true;
            }
        }
        return false;
    }

    // Inside the padding of the panel. As wide as our own texts need. Only text from the host may be shortened.
    int contentWidth() const
    {
        const int inside = 2 * px(ROW_PADDING);
        int result = m_View.title.isEmpty() ? 0 : px(MIN_WIDTH);

        for (const MenuView::Row& row : m_View.rows) {
            int needed = width(row.label, Layout::Font::Label);
            if (row.hostText) {
                needed = qMin(needed, px(MAX_HOST_TEXT_WIDTH));
            }
            if (!row.detail.isEmpty()) {
                needed += px(COLUMN_GAP) + width(row.detail, Layout::Font::Detail);
            }
            needed += (hasBadges() ? px(BADGE_SIZE) + px(GAP) : 0) + (hasArrows() ? px(ARROW_WIDTH) : 0);
            result = qMax(result, needed + inside);
        }

        result = qMax(result, width(m_View.title, Layout::Font::Title) + px(COLUMN_GAP) +
                              width(pageNumber(), Layout::Font::Detail) + inside);
        result = qMax(result, width(m_View.status, Layout::Font::Label) + inside);

        const QStringList lines = m_View.message.split(QLatin1Char('\n'));
        for (int i = 0; i < lines.size(); i++) {
            int needed = width(lines.at(i), Layout::Font::Label);
            if (i > 0) {
                needed = qMin(needed, px(MAX_HOST_TEXT_WIDTH));
            }
            result = qMax(result, needed + inside);
        }

        // A name from the host can do with less in a narrow window
        const int available = m_MaxWidth - 2 * px(MARGIN) - 2 * px(PADDING);
        return result > available ? qMax(available, fixedWidth()) : result;
    }

    // Below this, a smaller font is needed
    int fixedWidth() const
    {
        const int inside = 2 * px(ROW_PADDING);
        int result = width(m_View.title, Layout::Font::Title) + px(COLUMN_GAP) + width(pageNumber(), Layout::Font::Detail) + inside;
        for (const MenuView::Row& row : m_View.rows) {
            int needed = width(row.label, Layout::Font::Label);
            if (row.hostText) {
                needed = qMin(needed, px(MIN_HOST_TEXT_WIDTH));
            }
            if (!row.detail.isEmpty()) {
                needed += px(COLUMN_GAP) + width(row.detail, Layout::Font::Detail);
            }
            needed += (hasBadges() ? px(BADGE_SIZE) + px(GAP) : 0) + (hasArrows() ? px(ARROW_WIDTH) : 0);
            result = qMax(result, needed + inside);
        }
        result = qMax(result, width(m_View.status, Layout::Font::Label) + inside);
        result = qMax(result, width(m_View.message.section(QLatin1Char('\n'), 0, 0), Layout::Font::Label) + inside);
        result = qMax(result, footerWidth() + inside);
        return result;
    }

    QString pageNumber() const
    {
        return m_View.pages > 1 ? QString::number(m_View.page) + QStringLiteral(" / ") + QString::number(m_View.pages) : QString();
    }

    void addText(const QString& text, const QRect& rect, Layout::Font font, Layout::Color color, bool centered = false)
    {
        Layout::Text item;
        item.text = text;
        item.rect = rect;
        item.font = font;
        item.color = color;
        item.centered = centered;
        if (width(text, font) > rect.width()) {
            item.text = QFontMetricsF(m_Fonts.get(font)).elidedText(text, Qt::ElideRight, rect.width());
            item.shortened = true;
        }
        m_Layout.texts.append(item);
    }

    // Ends at the given position. Returns where it starts.
    int addTextOnRight(const QString& text, int right, int y, int height, Layout::Font font, Layout::Color color)
    {
        const int textWidth = width(text, font);
        addText(text, QRect(right - textWidth, y, textWidth, height), font, color);
        return right - textWidth;
    }

    void addTitle()
    {
        const int height = px(TITLE_HEIGHT);
        const int left = m_Left + px(ROW_PADDING);
        int right = m_Left + m_Width - px(ROW_PADDING);
        m_Y += px(0.25);
        if (!pageNumber().isEmpty()) {
            right = addTextOnRight(pageNumber(), right, m_Y, height, Layout::Font::Detail, Layout::Color::Quiet) - px(GAP);
        }
        addText(m_View.title, QRect(left, m_Y, right - left, height), Layout::Font::Title, Layout::Color::Normal);
        m_Y += height;
    }

    void addSeparator()
    {
        const int height = px(GROUP_GAP);
        const int thickness = qMax(1, px(0.05));
        m_Layout.lines.append(QRect(m_Left + px(ROW_PADDING), m_Y + (height - thickness) / 2,
                                    m_Width - 2 * px(ROW_PADDING), thickness));
        m_Y += height;
    }

    void addRow(const MenuView::Row& row)
    {
        if (row.firstOfGroup) {
            addSeparator();
        }

        const QRect rect(m_Left, m_Y, m_Width, px(ROW_HEIGHT));
        m_Layout.rows.append({ rect, row.selected, row.warning });

        const Layout::Color quiet = row.selected ? Layout::Color::QuietOnSelection : Layout::Color::Quiet;
        int left = rect.left() + px(ROW_PADDING);
        int right = rect.left() + rect.width() - px(ROW_PADDING);

        if (hasBadges()) {
            if (!row.digit.isEmpty()) {
                const int size = px(BADGE_SIZE);
                const QRect badge(left, rect.top() + (rect.height() - size) / 2, size, size);
                m_Layout.badges.append({ badge, row.selected, false });
                addText(row.digit, badge, Layout::Font::Key, row.selected ? Layout::Color::OnSelection : Layout::Color::Quiet, true);
            }
            left += px(BADGE_SIZE) + px(GAP);
        }
        if (hasArrows()) {
            if (row.submenu) {
                const int size = px(0.8);
                m_Layout.arrows.append({ QRect(right - size, rect.top() + (rect.height() - size) / 2, size, size), false, quiet });
            }
            right -= px(ARROW_WIDTH);
        }
        if (!row.detail.isEmpty()) {
            right = addTextOnRight(row.detail, right, rect.top(), rect.height(), Layout::Font::Detail, quiet) - px(COLUMN_GAP);
        }

        const Layout::Color color = row.selected ? Layout::Color::OnSelection :
                                    row.warning ? Layout::Color::Warning : Layout::Color::Normal;
        addText(row.label, QRect(left, rect.top(), qMax(0, right - left), rect.height()), Layout::Font::Label, color);
        m_Y += rect.height();
    }

    // The first line is ours, the others are names
    void addLines(const QString& text, Layout::Color color)
    {
        const QStringList lines = text.split(QLatin1Char('\n'));
        m_Y += px(0.2);
        for (int i = 0; i < lines.size(); i++) {
            addText(lines.at(i), QRect(m_Left + px(ROW_PADDING), m_Y, m_Width - 2 * px(ROW_PADDING), px(TEXT_LINE_HEIGHT)),
                    Layout::Font::Label, i == 0 ? color : Layout::Color::Quiet);
            m_Y += px(TEXT_LINE_HEIGHT);
        }
        m_Y += px(0.2);
    }

    void addMessagePanel()
    {
        const int top = m_Y;
        m_Y += px(0.45);
        addLines(m_View.message, Layout::Color::Normal);
        m_Y += px(0.45);

        const int inset = px(0.75);
        m_Layout.stripe = QRect(m_Left, top + inset, qMax(2, px(0.2)), m_Y - top - 2 * inset);
    }

    static bool isArrow(const QString& key) { return key == QLatin1String("Left") || key == QLatin1String("Right"); }

    static bool isButton(const QString& key) { return key == QLatin1String("A") || key == QLatin1String("B"); }

    int keyWidth(const QString& key) const
    {
        return isArrow(key) || isButton(key) ? px(KEY_HEIGHT) : qMax(px(KEY_HEIGHT), width(key, Layout::Font::Key) + 2 * px(0.45));
    }

    int hintWidth(const MenuView::Hint& hint) const
    {
        int result = px(0.45) + width(hint.label, Layout::Font::Detail);
        for (int i = 0; i < hint.keys.size(); i++) {
            result += keyWidth(hint.keys.at(i)) + (i > 0 ? px(0.25) : 0);
        }
        return result;
    }

    int footerWidth() const
    {
        int result = 0;
        for (int i = 0; i < m_View.hints.size(); i++) {
            result += hintWidth(m_View.hints.at(i)) + (i > 0 ? px(1.2) : 0);
        }
        return result;
    }

    void addFooter()
    {
        addSeparator();
        const int keyTop = m_Y + px(0.15);
        int x = m_Left + px(ROW_PADDING);

        for (const MenuView::Hint& hint : m_View.hints) {
            for (int i = 0; i < hint.keys.size(); i++) {
                const QString& key = hint.keys.at(i);
                x += i > 0 ? px(0.25) : 0;
                const QRect rect(x, keyTop, keyWidth(key), px(KEY_HEIGHT));
                m_Layout.badges.append({ rect, false, isButton(key) });
                if (isArrow(key)) {
                    const int size = px(0.7);
                    m_Layout.arrows.append({ QRect(rect.left() + (rect.width() - size) / 2, rect.top() + (rect.height() - size) / 2,
                                                   size, size), key == QLatin1String("Left"), Layout::Color::Quiet });
                }
                else {
                    addText(key, rect, Layout::Font::Key, Layout::Color::Quiet, true);
                }
                x += rect.width();
            }
            x += px(0.45);
            const int labelWidth = width(hint.label, Layout::Font::Detail);
            addText(hint.label, QRect(x, keyTop, labelWidth, px(KEY_HEIGHT)), Layout::Font::Detail, Layout::Color::Quiet);
            x += labelWidth + px(1.2);
        }
        m_Y = keyTop + px(KEY_HEIGHT) + px(FOOTER_PADDING);
    }

    const MenuView& m_View;
    const Fonts m_Fonts;
    const int m_MaxWidth;
    Layout m_Layout;
    int m_Left = 0;
    int m_Width = 0;
    int m_Y = 0;
};

void drawText(QPainter& painter, const Fonts& fonts, const Layout::Text& text, int unit)
{
    const QFont& font = fonts.get(text.font);
    const QFontMetricsF metrics(font);
    // Capital letters in the middle, which is also right for digits
    const double capHeight = metrics.capHeight() > 0 ? metrics.capHeight() : metrics.ascent() * 0.7;
    const double y = std::round(text.rect.top() + (text.rect.height() + capHeight) / 2);
    const double x = text.centered ? text.rect.left() + (text.rect.width() - metrics.horizontalAdvance(text.text)) / 2 :
                                     text.rect.left();

    // Letters of another font can be much taller. A little more on the sides, for slanted ones.
    painter.setClipRect(text.rect.adjusted(-unit / 4, 0, unit / 4, 0));
    painter.setFont(font);
    painter.setPen(QColor::fromRgba(rgb(text.color)));
    painter.drawText(QPointF(x, y), text.text);
    painter.setClipping(false);
}

// A soft shadow separates the panel from the scene. Much faster than painting many transparent shapes.
void drawShadow(QImage& image, const QRect& panel, double radius, double size)
{
    constexpr double MAX_ALPHA = 90;

    // Nothing to do under the panel, except at its round corners
    const int inset = int(std::ceil(radius));
    const QRect covered = panel.adjusted(inset, 0, -inset, 0);
    const QRect coveredSides = panel.adjusted(0, inset, 0, -inset);

    const QPointF center = QRectF(panel).center();
    const double halfWidth = panel.width() / 2.0 - radius;
    const double halfHeight = panel.height() / 2.0 - radius;

    for (int y = 0; y < image.height(); y++) {
        QRgb* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        const double dy = qMax(0.0, std::abs(y + 0.5 - center.y()) - halfHeight);
        for (int x = 0; x < image.width(); x++) {
            if (coveredSides.contains(x, y)) {
                x = coveredSides.right();
                continue;
            }
            if (covered.contains(x, y)) {
                x = covered.right();
                continue;
            }
            const double dx = qMax(0.0, std::abs(x + 0.5 - center.x()) - halfWidth);
            const double distance = qMax(0.0, std::sqrt(dx * dx + dy * dy) - radius);
            if (distance < size) {
                const double strength = 1 - distance / size;
                // Black is the same premultiplied or not
                line[x] = qRgba(0, 0, 0, qRound(MAX_ALPHA * strength * strength));
            }
        }
    }
}

void drawArrow(QPainter& painter, const Layout::Arrow& arrow, int unit)
{
    const QRectF rect(arrow.rect);
    const double halfWidth = rect.width() * 0.2 * (arrow.left ? -1 : 1);
    const double halfHeight = rect.height() * 0.38;
    const QPointF center = rect.center();

    QPainterPath path;
    path.moveTo(center + QPointF(-halfWidth, -halfHeight));
    path.lineTo(center + QPointF(halfWidth, 0));
    path.lineTo(center + QPointF(-halfWidth, halfHeight));
    painter.setPen(QPen(QColor::fromRgba(rgb(arrow.color)), qMax(1.0, unit * 0.09), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(path);
}

void fillRounded(QPainter& painter, const QRectF& rect, double radius, QRgb color)
{
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor::fromRgba(color));
    painter.drawRoundedRect(rect, radius, radius);
}

}

QStringList menuFontFamilies()
{
    // The fonts can't change while the app runs
    static const QStringList families = [] {
        const QString segoe = QStringLiteral("Segoe UI");
        QStringList list = QGuiApplication::font().families();
        if (QFontDatabase::hasFamily(segoe)) {
            list.removeAll(segoe);
            list.prepend(segoe);
        }
#ifdef Q_OS_WIN32
        // For names in Chinese, Japanese and Korean. Qt's own choice can be an old font with bitmaps.
        QStringList eastAsian = { QStringLiteral("Microsoft YaHei UI"), QStringLiteral("Yu Gothic UI"), QStringLiteral("Malgun Gothic") };
        if (QLocale::system().language() == QLocale::Japanese) {
            eastAsian.swapItemsAt(0, 1);
        }
        for (const QString& family : eastAsian) {
            if (!list.contains(family) && QFontDatabase::hasFamily(family)) {
                list.append(family);
            }
        }
#endif
        return list;
    }();
    return families;
}

MenuPanelLayout layoutMenuPanel(const MenuView& view, const QSize& window, const QStringList& families)
{
    if (window.isEmpty() || families.isEmpty() || (view.title.isEmpty() && view.message.isEmpty())) {
        return MenuPanelLayout();
    }

    // 16 at 720p, 20 at 1080p and 40 at 4K. In a narrow window the width counts.
    int unit = qBound(MIN_UNIT, qMin(qMax(16, window.height() / 54), window.width() / 32), 80);
    for (;;) {
        Builder builder(view, families, unit, window.width());
        if (!builder.fontWorks()) {
            return MenuPanelLayout();
        }

        const MenuPanelLayout layout = builder.build();
        if ((layout.size.width() <= window.width() && layout.size.height() <= window.height()) || unit == MIN_UNIT) {
            return layout;
        }

        const double ratio = qMin(double(window.width()) / layout.size.width(), double(window.height()) / layout.size.height());
        unit = qBound(MIN_UNIT, int(unit * ratio), unit - 1);
    }
}

QImage drawMenuPanel(const MenuView& view, const QSize& window, const QStringList& families)
{
    const MenuPanelLayout layout = layoutMenuPanel(view, window, families);
    if (layout.unit == 0) {
        return QImage();
    }

    QImage image(layout.size.boundedTo(window), QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) {
        return QImage();
    }
    image.fill(Qt::transparent);

    const int unit = layout.unit;
    const Fonts fonts(families, unit);
    const QRectF panel(layout.panel);
    const double radius = unit * 0.7;
    drawShadow(image, layout.panel, radius, qMin(double(layout.panel.left()), unit * 0.8));

    QPainter painter;
    if (!painter.begin(&image)) {
        return QImage();
    }
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    painter.setLayoutDirection(Qt::LeftToRight);

    // Replaces the shadow, so that the panel has the same opacity everywhere
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    fillRounded(painter, panel, radius, PANEL_COLOR);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);

    const double edge = qMax(1.0, std::round(unit * 0.05));
    painter.setPen(QPen(QColor::fromRgba(EDGE_COLOR), edge));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(panel.adjusted(edge / 2, edge / 2, -edge / 2, -edge / 2), radius - edge / 2, radius - edge / 2);

    for (const QRect& line : layout.lines) {
        painter.fillRect(line, QColor::fromRgba(LINE_COLOR));
    }
    if (!layout.stripe.isEmpty()) {
        fillRounded(painter, layout.stripe, layout.stripe.width() / 2.0, STRIPE_COLOR);
    }
    for (const MenuPanelLayout::Row& row : layout.rows) {
        if (row.selected) {
            fillRounded(painter, row.rect, unit * 0.4, row.warning ? WARNING_SELECTION_COLOR : SELECTION_COLOR);
        }
    }
    for (const MenuPanelLayout::Badge& badge : layout.badges) {
        fillRounded(painter, badge.rect, badge.round ? badge.rect.height() / 2.0 : unit * 0.3,
                    badge.onSelection ? BADGE_ON_SELECTION_COLOR : BADGE_COLOR);
    }
    for (const MenuPanelLayout::Arrow& arrow : layout.arrows) {
        drawArrow(painter, arrow, unit);
    }
    for (const MenuPanelLayout::Text& text : layout.texts) {
        drawText(painter, fonts, text, unit);
    }
    painter.end();

    return image.convertToFormat(QImage::Format_ARGB32);
}
