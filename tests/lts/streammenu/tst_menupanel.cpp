#include "lts/streammenu/menulabel.h"
#include "lts/streammenu/menupanel.h"
#include "lts/streammenu/menusurface.h"
#include "lts/streammenu/streammenumodel.h"
#include "streaming/video/overlaymanager.h"

#include <QFontDatabase>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QtTest>

using Model = StreamMenuModel;
using Input = Model::Input;
using Page = Model::Page;
using Layout = MenuPanelLayout;

namespace {

// Takes the surface like the renderers do
class FakeRenderer : public Overlay::IOverlayRenderer
{
public:
    explicit FakeRenderer(Overlay::OverlayManager& manager) : m_Manager(manager) { m_Manager.setOverlayRenderer(this); }
    ~FakeRenderer() override
    {
        m_Manager.setOverlayRenderer(nullptr);
        SDL_FreeSurface(surface);
    }

    void notifyOverlayUpdated(Overlay::OverlayType type) override
    {
        SDL_FreeSurface(surface);
        surface = m_Manager.getUpdatedOverlaySurface(type);
        updates++;
    }

    SDL_Surface* surface = nullptr;
    int updates = 0;

private:
    Overlay::OverlayManager& m_Manager;
};

}

class TestMenuPanel : public QObject
{
    Q_OBJECT

private:
    struct NamedView
    {
        QString name;
        MenuView view;
    };

    static StreamMenuConfig fullConfig()
    {
        StreamMenuConfig config;
        config.hostKeys = config.monitors = config.monitorNames = config.serverCommands = true;
        config.sendClipboard = config.fetchClipboard = config.quitGame = config.windowControls = true;
        config.desktopMouse = config.mouseCaptured = config.fullScreen = true;
        return config;
    }

    static StreamMenuConfig controllerConfig()
    {
        StreamMenuConfig config = fullConfig();
        config.usesController = true;
        return config;
    }

    static QStringList difficultNames()
    {
        return {
            QString::fromUtf8("LG ULTRAGEAR 27GP950 on the left arm (primary, 3840x2160, 160 Hz, HDR)"),
            QString(200, QLatin1Char('W')),
            QString::fromUtf8("\xC3\x89\x63ran du salon \xC3\xA0 c\xC3\xB4t\xC3\xA9"),
            QString::fromUtf8("\xE3\x83\xA1\xE3\x82\xA4\xE3\x83\xB3\xE3\x83\xA2\xE3\x83\x8B\xE3\x82\xBF\xE3\x83\xBC"),
            QString::fromUtf8("\xD0\x9C\xD0\xBE\xD0\xBD\xD0\xB8\xD1\x82\xD0\xBE\xD1\x80 \xD1\x81\xD0\xBF\xD1\x80\xD0\xB0\xD0\xB2\xD0\xB0"),
            QString::fromUtf8("\xD8\xB4\xD8\xA7\xD8\xB4\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xB6 1"),
            QString::fromUtf8("TV \xF0\x9F\x93\xBA & <b>Beamer</b> %1"),
            QString(200, QChar(0x91CD)),
            QStringLiteral("a") + QString(100, QChar(0x0301)),
        };
    }

    static Model monitorsWith(const StreamMenuConfig& config, const QStringList& names)
    {
        Model model;
        model.open(config);
        for (int i = 0; i < 20 && !model.isOn(Page::Monitors); i++) {
            for (const MenuView::Row& row : model.view().rows) {
                if (row.selected && row.label == QLatin1String("Monitor")) {
                    model.handleInput(Input::Select);
                    break;
                }
            }
            if (!model.isOn(Page::Monitors)) {
                model.handleInput(Input::Down);
            }
        }
        QVector<StreamMenuMonitor> monitors;
        for (int i = 0; i < names.size(); i++) {
            monitors.append({ names.at(i), i, i == 1 });
        }
        if (!names.isEmpty()) {
            model.setMonitors(monitors);
        }
        return model;
    }

    // Every page in every state
    static QVector<NamedView> allViews()
    {
        QVector<NamedView> views;
        const QStringList notices = {
            QString(),
            QStringLiteral("Command not sent, not supported by this PC:\n") + menuName(difficultNames().at(0), QString()),
        };

        for (const QString& notice : notices) {
            const QString suffix = notice.isEmpty() ? QString() : QStringLiteral("-notice");
            for (const StreamMenuConfig& config : { fullConfig(), controllerConfig(), StreamMenuConfig() }) {
                const QString prefix = config.usesController ? QStringLiteral("controller-") :
                                       config.windowControls ? QString() : QStringLiteral("minimal-");
                const struct { const char* name; Page page; } pages[] = {
                    { "main", Page::Main }, { "keys", Page::Keys }, { "more", Page::More }, { "quit", Page::ConfirmQuit },
                    { "loading", Page::ServerCommands },
                };
                for (const auto& page : pages) {
                    Model model;
                    model.open(config, page.page);
                    model.setNotice(notice);
                    const int count = int(model.view().rows.size());
                    for (int i = 0; i < qMax(1, count); i++) {
                        views.append({ prefix + QLatin1String(page.name) + QString::number(i) + suffix, model.view() });
                        model.handleInput(Input::Down);
                        model.setNotice(notice);
                    }
                }

                Model monitors = monitorsWith(config.monitorNames ? config : fullConfig(), difficultNames());
                monitors.setNotice(notice);
                views.append({ prefix + QStringLiteral("monitors") + suffix, monitors.view() });

                Model failed;
                failed.open(config, Page::ServerCommands);
                failed.setServerCommands({}, QStringLiteral("This device may not run server commands on the PC"));
                failed.setNotice(notice);
                views.append({ prefix + QStringLiteral("error") + suffix, failed.view() });

                QStringList names;
                for (int i = 0; i < 28; i++) {
                    names.append(difficultNames());
                }
                Model commands;
                commands.open(config, Page::ServerCommands);
                commands.setServerCommands(names);
                do {
                    commands.setNotice(notice);
                    views.append({ prefix + QStringLiteral("commands") + QString::number(commands.view().page) + suffix, commands.view() });
                } while (commands.handleInput(Input::NextPage).redraw && commands.view().page <= 28 &&
                         views.last().view.page != commands.view().page);
            }
        }

        for (const QString& name : difficultNames()) {
            MenuView view;
            view.message = QStringLiteral("The PC did not switch to this monitor:\n") + menuName(name, QStringLiteral("Monitor"));
            views.append({ QStringLiteral("message") + QString::number(views.size()), view });
        }
        MenuView view;
        view.message = QStringLiteral("Clipboard sent to the PC");
        views.append({ QStringLiteral("message"), view });
        return views;
    }

    static double textWidth(const Layout::Text& text, int unit, const QStringList& families)
    {
        // The sizes of menupanel.cpp
        QFont font(families);
        const double size = text.font == Layout::Font::Title ? 1.2 : text.font == Layout::Font::Detail ? 0.82 :
                            text.font == Layout::Font::Key ? 0.78 : 1.0;
        font.setPixelSize(qMax(1, qRound(unit * size)));
        font.setWeight(text.font == Layout::Font::Title || text.font == Layout::Font::Key ? QFont::DemiBold : QFont::Normal);
        font.setStyleStrategy(QFont::StyleStrategy(QFont::PreferAntialias | QFont::NoSubpixelAntialias));
        font.setHintingPreference(QFont::PreferVerticalHinting);
        return QFontMetricsF(font).horizontalAdvance(text.text);
    }

    // Returns what is wrong, or nothing
    static QString problem(const NamedView& item, const QSize& window, const QStringList& families)
    {
        const Layout layout = layoutMenuPanel(item.view, window, families);
        if (layout.unit == 0) {
            return QStringLiteral("no layout");
        }
        if (layout.size.width() > window.width() || layout.size.height() > window.height()) {
            return QStringLiteral("larger than the window");
        }
        if (!QRect(QPoint(0, 0), layout.size).contains(layout.panel)) {
            return QStringLiteral("the panel is cut off");
        }
        if (layout.rows.size() != item.view.rows.size()) {
            return QStringLiteral("rows are missing");
        }

        QVector<QRect> lines;
        for (int i = 0; i < layout.rows.size(); i++) {
            lines.append(layout.rows.at(i).rect);
            if (layout.rows.at(i).selected != item.view.rows.at(i).selected) {
                return QStringLiteral("wrong selection");
            }
        }
        lines += layout.lines;
        for (int i = 0; i < lines.size(); i++) {
            if (!layout.panel.contains(lines.at(i))) {
                return QStringLiteral("a row is cut off");
            }
            for (int j = 0; j < i; j++) {
                if (lines.at(i).intersects(lines.at(j))) {
                    return QStringLiteral("rows overlap");
                }
            }
        }

        // The text in a badge belongs there
        QVector<QRect> boxes;
        for (const Layout::Badge& badge : layout.badges) {
            boxes.append(badge.rect);
        }
        for (const Layout::Arrow& arrow : layout.arrows) {
            bool inBadge = false;
            for (const Layout::Badge& badge : layout.badges) {
                inBadge = inBadge || badge.rect.contains(arrow.rect);
            }
            if (!inBadge) {
                boxes.append(arrow.rect);
            }
        }
        if (!layout.stripe.isEmpty()) {
            boxes.append(layout.stripe);
        }

        QStringList allowedToShorten;
        for (const MenuView::Row& row : item.view.rows) {
            if (row.hostText) {
                allowedToShorten.append(row.label);
            }
        }
        allowedToShorten += item.view.message.split(QLatin1Char('\n')).mid(1);

        for (const Layout::Text& text : layout.texts) {
            if (!layout.panel.contains(text.rect)) {
                return text.text + QStringLiteral(": outside the panel");
            }
            if (textWidth(text, layout.unit, families) > text.rect.width() + 0.01) {
                return text.text + QStringLiteral(": wider than its place");
            }
            if (text.shortened) {
                const QString start = text.text.left(3);
                // Fonts without the ellipsis get three dots
                const bool allowed = text.text.endsWith(QChar(0x2026)) || text.text.endsWith(QStringLiteral("..."));
                bool found = false;
                for (const QString& name : allowedToShorten) {
                    found = found || name.startsWith(start);
                }
                if (!allowed || !found) {
                    return text.text + QStringLiteral(": must not be shortened");
                }
            }
            if (text.centered) {
                bool inBadge = false;
                for (const Layout::Badge& badge : layout.badges) {
                    inBadge = inBadge || badge.rect == text.rect;
                }
                if (!inBadge) {
                    return text.text + QStringLiteral(": not in a badge");
                }
            }
            else {
                boxes.append(text.rect);
            }
        }
        for (int i = 0; i < boxes.size(); i++) {
            if (!layout.panel.contains(boxes.at(i))) {
                return QStringLiteral("something is outside the panel");
            }
            for (int j = 0; j < i; j++) {
                if (boxes.at(i).intersects(boxes.at(j))) {
                    return QStringLiteral("something overlaps");
                }
            }
        }
        return QString();
    }

private slots:
    void layout_data()
    {
        QTest::addColumn<QSize>("window");
        QTest::addColumn<int>("minUnit");
        QTest::newRow("720p") << QSize(1280, 720) << 14;
        QTest::newRow("1080p") << QSize(1920, 1080) << 20;
        QTest::newRow("1440p") << QSize(2560, 1440) << 26;
        QTest::newRow("4K") << QSize(3840, 2160) << 40;
        QTest::newRow("ultrawide") << QSize(3440, 1440) << 26;
        QTest::newRow("4:3") << QSize(1024, 768) << 15;
        QTest::newRow("portrait") << QSize(1080, 1920) << 30;
        QTest::newRow("narrow") << QSize(600, 1000) << 15;
        QTest::newRow("small") << QSize(640, 360) << 6;
    }

    void layout()
    {
        QFETCH(QSize, window);
        QFETCH(int, minUnit);

        for (const NamedView& item : allViews()) {
            const QString message = problem(item, window, menuFontFamilies());
            QVERIFY2(message.isEmpty(), qPrintable(item.name + QStringLiteral(": ") + message));
            const Layout layout = layoutMenuPanel(item.view, window);
            QVERIFY2(layout.unit >= minUnit, qPrintable(item.name + QStringLiteral(": ") + QString::number(layout.unit)));
        }
    }

    // The pages of the menu must not change the size of the text from one to the next
    void sameSizeOnEveryPage()
    {
        for (const QSize& window : { QSize(1280, 720), QSize(1920, 1080), QSize(3840, 2160) }) {
            QSet<int> units;
            for (Page page : { Page::Main, Page::Keys, Page::More, Page::ConfirmQuit, Page::ServerCommands }) {
                Model model;
                model.open(fullConfig(), page);
                units.insert(layoutMenuPanel(model.view(), window).unit);
            }
            QCOMPARE(int(units.size()), 1);
        }
    }

    // Any size must work, and the image is never larger than the window
    void anyWindow()
    {
        Model model;
        model.open(fullConfig());
        MenuView message;
        message.message = QStringLiteral("Clipboard sent to the PC");
        for (const MenuView& view : { model.view(), message }) {
            for (const QSize& window : { QSize(1, 1), QSize(50, 50), QSize(320, 200), QSize(200, 3000), QSize(3000, 100), QSize(9000, 9000) }) {
                const QImage image = drawMenuPanel(view, window);
                QVERIFY(!image.isNull());
                QVERIFY(image.width() <= window.width() && image.height() <= window.height());
            }
            QVERIFY(drawMenuPanel(view, QSize()).isNull());
            QVERIFY(drawMenuPanel(view, QSize(0, 100)).isNull());
        }
        QVERIFY(drawMenuPanel(MenuView(), QSize(1920, 1080)).isNull());
    }

    void fonts()
    {
        QVERIFY(!menuFontFamilies().isEmpty());
        qInfo() << "Fonts:" << menuFontFamilies();
#ifdef Q_OS_WIN32
        QCOMPARE(menuFontFamilies().first(), QStringLiteral("Segoe UI"));
#endif

        Model model;
        model.open(fullConfig());
        QVERIFY(drawMenuPanel(model.view(), QSize(1920, 1080), {}).isNull());
        // Another font instead
        QVERIFY(!drawMenuPanel(model.view(), QSize(1920, 1080), { QStringLiteral("No such font") }).isNull());

        // A font with very wide letters, like the one of the plain text
        const int id = QFontDatabase::addApplicationFont(QStringLiteral(":/data/ModeSeven.ttf"));
        QVERIFY(id >= 0);
        const QStringList wide = QFontDatabase::applicationFontFamilies(id);
        for (const NamedView& item : allViews()) {
            for (const QSize& window : { QSize(1280, 720), QSize(1080, 1920) }) {
                const QString message = problem(item, window, wide);
                QVERIFY2(message.isEmpty(), qPrintable(item.name + QStringLiteral(": ") + message));
            }
        }
        QFontDatabase::removeApplicationFont(id);
    }

    void pixels()
    {
        Model model;
        model.open(fullConfig());
        const QSize window(1920, 1080);
        const Layout layout = layoutMenuPanel(model.view(), window);
        const QImage image = drawMenuPanel(model.view(), window);
        QCOMPARE(image.format(), QImage::Format_ARGB32);
        QCOMPARE(image.size(), layout.size);

        // The corners are round and nothing touches the edge of the window
        const QRect panel = layout.panel;
        const int panelAlpha = qAlpha(image.pixel(panel.center().x(), panel.top() + 4));
        QVERIFY(panelAlpha > 220 && panelAlpha < 255);
        for (const QPoint& corner : { panel.topLeft(), panel.topRight(), panel.bottomLeft(), panel.bottomRight() }) {
            QVERIFY(qAlpha(image.pixel(corner)) < 60);
        }
        for (int x = 0; x < image.width(); x++) {
            QCOMPARE(qAlpha(image.pixel(x, 0)), 0);
            QCOMPARE(qAlpha(image.pixel(x, image.height() - 1)), 0);
        }

        // Not premultiplied: the panel's color doesn't get darker where it is transparent
        const QRgb plain = image.pixel(panel.left() + 5, panel.center().y());
        QVERIFY(qAbs(qRed(plain) - 0x1D) <= 1 && qAbs(qBlue(plain) - 0x24) <= 1);

        // The selection is filled, only there
        QCOMPARE(image.pixel(layout.rows.at(0).rect.left() + 5, layout.rows.at(0).rect.center().y()), qRgb(0x3F, 0x51, 0xB5));
        QCOMPARE(image.pixel(layout.rows.at(1).rect.left() + 5, layout.rows.at(1).rect.center().y()), plain);

        // Every text is visible
        for (const Layout::Text& text : layout.texts) {
            QSet<QRgb> colors;
            for (int y = text.rect.top(); y <= text.rect.bottom(); y++) {
                for (int x = text.rect.left(); x <= text.rect.right(); x++) {
                    colors.insert(image.pixel(x, y));
                }
            }
            QVERIFY2(colors.size() > 8, qPrintable(text.text));
        }
    }

    void views()
    {
        Model model;
        model.open(fullConfig());
        const MenuView view = model.view();
        QCOMPARE(view.title, QStringLiteral("Moonlight menu"));
        QCOMPARE(int(view.rows.size()), 14);
        QCOMPARE(view.rows.at(1).digit, QStringLiteral("1"));
        QCOMPARE(view.rows.at(1).detail, QStringLiteral("Ctrl+Alt+Shift+Z"));
        QCOMPARE(view.rows.at(2).label, QStringLiteral("Monitor"));
        QVERIFY(view.rows.at(2).submenu && view.rows.at(2).firstOfGroup);
        QVERIFY(view.rows.last().warning && view.rows.last().submenu && view.rows.last().digit.isEmpty());
        int groups = 0;
        for (const MenuView::Row& row : view.rows) {
            groups += row.firstOfGroup;
        }
        QCOMPARE(groups, 3);
        QVERIFY(!view.rows.first().firstOfGroup);

        // The digits and the labels are those of the text
        for (const MenuView::Row& row : view.rows) {
            QVERIFY2(model.text().contains((row.digit.isEmpty() ? QString() : row.digit + QStringLiteral("  ")) + row.label), qPrintable(row.label));
        }

        Model keys;
        keys.open(fullConfig(), Page::Keys);
        QCOMPARE(keys.view().rows.at(4).label, QStringLiteral("Win+D"));
        QCOMPARE(keys.view().rows.at(4).detail, QStringLiteral("Desktop"));

        Model controller;
        controller.open(controllerConfig());
        for (const MenuView::Row& row : controller.view().rows) {
            QVERIFY(row.digit.isEmpty());
            QVERIFY(!row.detail.contains(QStringLiteral("Ctrl")));
        }
        QCOMPARE(controller.view().hints.last().keys, QStringList { QStringLiteral("B") });

        const Model monitors = monitorsWith(fullConfig(), difficultNames());
        QCOMPARE(monitors.view().rows.at(1).detail, QStringLiteral("Current"));
        QCOMPARE(monitors.view().rows.at(2).label, difficultNames().at(2));
        QVERIFY(monitors.view().rows.at(0).detail.isEmpty());
        // A bracket in a name of the host stays
        QVERIFY(monitors.view().rows.at(0).label.endsWith(QLatin1Char(')')));
        QCOMPARE(monitors.view().hints.last().label, QStringLiteral("Back"));
    }

    void names_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("name");
        const QString placeholder = QStringLiteral("Placeholder");
        QTest::newRow("plain") << QStringLiteral("Restart PC") << QStringLiteral("Restart PC");
        QTest::newRow("empty") << QString() << placeholder;
        QTest::newRow("spaces") << QStringLiteral(" \t ") << placeholder;
        QTest::newRow("symbols") << QStringLiteral("---") << placeholder;
        QTest::newRow("accents") << QString::fromUtf8("\xC3\x89\x63ran") << QString::fromUtf8("\xC3\x89\x63ran");
        QTest::newRow("decomposed") << (QStringLiteral("E") + QChar(0x0301)) << QString(QChar(0x00C9));
        QTest::newRow("chinese") << QString::fromUtf8("\xE9\x87\x8D\xE5\x90\xAF") << QString::fromUtf8("\xE9\x87\x8D\xE5\x90\xAF");
        QTest::newRow("emoji") << QString::fromUtf8("\xF0\x9F\x9A\x80") << QString::fromUtf8("\xF0\x9F\x9A\x80");
        QTest::newRow("lines") << QStringLiteral("a\r\nb\n9  c") + QChar(0x2028) + QStringLiteral("d") << QStringLiteral("a b 9 c d");
        QTest::newRow("bidi") << (QStringLiteral("a") + QChar(0x202E) + QChar(0x2066) + QChar(0x200F) + QChar(0x061C) + QStringLiteral("b"))
                              << QStringLiteral("ab");
        QTest::newRow("only fillers") << QString(5, QChar(0x3164)) << placeholder;
        QTest::newRow("lone surrogate") << (QStringLiteral("a") + QChar(0xD800)) << (QStringLiteral("a") + QChar(0xFFFD));
        QTest::newRow("marks") << (QStringLiteral("x") + QString(50, QChar(0x0301))) << (QStringLiteral("x") + QString(4, QChar(0x0301)));
        QTest::newRow("80") << QString(80, QLatin1Char('x')) << QString(79, QLatin1Char('x')) + QChar(0x2026);
        QTest::newRow("79") << QString(79, QLatin1Char('x')) << QString(79, QLatin1Char('x'));
    }

    void names()
    {
        QFETCH(QString, text);
        QFETCH(QString, name);
        QCOMPARE(menuName(text, QStringLiteral("Placeholder")), name);
    }

    // No character may break the line or change the direction of the text after it
    void namesAreSafe()
    {
        for (int u = 0; u <= 0xFFFF; u++) {
            const QString name = menuName(QStringLiteral("x") + QChar(ushort(u)) + QStringLiteral("x"), QString());
            QVERIFY(name.size() <= MAX_MENU_NAME_LENGTH);
            QVERIFY(name.isValidUtf16());
            for (const uint c : name.toUcs4()) {
                const QChar::Category category = QChar::category(c);
                QVERIFY2(category != QChar::Other_Control && category != QChar::Separator_Line &&
                         category != QChar::Separator_Paragraph &&
                         (category != QChar::Other_Format || c == 0x200C || c == 0x200D), qPrintable(QString::number(u, 16)));
            }
        }
    }

    void surface()
    {
        QCOMPARE(menuSurface(QImage()), nullptr);

        // An odd width, and half transparent white
        QImage image(33, 5, QImage::Format_ARGB32);
        image.fill(qRgba(255, 255, 255, 128));
        image.setPixel(32, 4, qRgba(1, 2, 3, 4));
        SDL_Surface* surface = menuSurface(image);
        QVERIFY(surface != nullptr);
        QCOMPARE(surface->format->format, Uint32(SDL_PIXELFORMAT_ARGB8888));
        QVERIFY(!SDL_MUSTLOCK(surface));
        const auto pixel = [surface](int x, int y) {
            return reinterpret_cast<Uint32*>(static_cast<Uint8*>(surface->pixels) + y * surface->pitch)[x];
        };
        QCOMPARE(pixel(0, 0), 0x80FFFFFFu);
        QCOMPARE(pixel(32, 4), 0x04010203u);

        // As SDL's renderer draws it: over a gray scene
        SDL_Surface* scene = SDL_CreateRGBSurfaceWithFormat(0, 40, 10, 32, SDL_PIXELFORMAT_ARGB8888);
        SDL_Renderer* renderer = SDL_CreateSoftwareRenderer(scene);
        QVERIFY(renderer != nullptr);
        SDL_SetRenderDrawColor(renderer, 100, 100, 100, 255);
        SDL_RenderClear(renderer);
        SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
        SDL_BlendMode mode = SDL_BLENDMODE_NONE;
        SDL_GetTextureBlendMode(texture, &mode);
        QCOMPARE(int(mode), int(SDL_BLENDMODE_BLEND));
        const SDL_Rect target = { 0, 0, surface->w, surface->h };
        SDL_RenderCopy(renderer, texture, nullptr, &target);
        SDL_RenderPresent(renderer);
        const int drawn = static_cast<Uint32*>(scene->pixels)[1] & 0xFF;
        QVERIFY2(qAbs(drawn - 178) <= 2, qPrintable(QString::number(drawn)));
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_FreeSurface(scene);
        SDL_FreeSurface(surface);
    }

    void hdr10()
    {
        convertMenuSurfaceToHdr10(nullptr);

        QImage image(4, 1, QImage::Format_ARGB32);
        image.setPixel(0, 0, qRgba(255, 255, 255, 200));
        image.setPixel(1, 0, qRgba(0, 0, 0, 17));
        image.setPixel(2, 0, qRgb(0x3F, 0x51, 0xB5));
        image.setPixel(3, 0, qRgba(255, 255, 255, 0));
        SDL_Surface* surface = menuSurface(image);
        convertMenuSurfaceToHdr10(surface);
        const Uint32* pixels = static_cast<Uint32*>(surface->pixels);

        // 203 nits are 58% of the PQ curve (ITU-R BT.2408)
        QCOMPARE(pixels[0], 0xC8949494u);
        QCOMPARE(pixels[1], 0x11000000u);
        QCOMPARE(pixels[3], 0x00949494u);
        // Still a dark blue
        const QRgb blue = pixels[2];
        QCOMPARE(qAlpha(blue), 255);
        QVERIFY(qBlue(blue) > qGreen(blue) && qGreen(blue) > 50 && qBlue(blue) < 130);
        SDL_FreeSurface(surface);
    }

    // What a renderer gets
    void overlay()
    {
        using namespace Overlay;
        OverlayManager manager;
        FakeRenderer renderer(manager);

        Model model;
        model.open(fullConfig());
        int painted = 0;
        bool works = true;
        manager.setServerCommandsPainter([&]() {
            painted++;
            return works ? menuSurface(drawMenuPanel(model.view(), QSize(1920, 1080))) : nullptr;
        });
        manager.updateOverlayText(OverlayServerCommands, model.text().toUtf8().constData());
        QCOMPARE(painted, 0); // Not shown yet
        manager.setOverlayState(OverlayServerCommands, true);
        QCOMPARE(painted, 1);
        QCOMPARE(renderer.updates, 1);
        QVERIFY(renderer.surface != nullptr);
        QCOMPARE(renderer.surface->w, drawMenuPanel(model.view(), QSize(1920, 1080)).width());

        // Without the panel, the text is shown as it was before
        works = false;
        manager.setOverlayTextUpdated(OverlayServerCommands);
        QCOMPARE(painted, 2);
        QVERIFY(renderer.surface != nullptr);
        QCOMPARE(renderer.surface->format->format, Uint32(SDL_PIXELFORMAT_ARGB8888));
        const int textWidth = renderer.surface->w;
        manager.setServerCommandsPainter(nullptr);
        manager.setOverlayTextUpdated(OverlayServerCommands);
        QCOMPARE(painted, 2);
        QCOMPARE(renderer.surface->w, textWidth);

        manager.setOverlayState(OverlayServerCommands, false);
        QVERIFY(renderer.surface == nullptr);

        // The other overlays never use it
        manager.setServerCommandsPainter([&]() { painted++; return nullptr; });
        manager.updateOverlayText(OverlayDebug, "Statistics");
        manager.setOverlayState(OverlayDebug, true);
        QVERIFY(renderer.surface != nullptr);
        QCOMPARE(painted, 2);
    }

    void speed_data()
    {
        QTest::addColumn<QSize>("window");
        QTest::addColumn<bool>("hdr");
        QTest::newRow("1080p") << QSize(1920, 1080) << false;
        QTest::newRow("4K") << QSize(3840, 2160) << false;
        QTest::newRow("4K HDR") << QSize(3840, 2160) << true;
    }

    void speed()
    {
        QFETCH(QSize, window);
        QFETCH(bool, hdr);
        Model model;
        model.open(fullConfig());
        const MenuView view = model.view();
        QBENCHMARK {
            SDL_Surface* surface = menuSurface(drawMenuPanel(view, window));
            if (hdr) {
                convertMenuSurfaceToHdr10(surface);
            }
            SDL_FreeSurface(surface);
        }
    }

    void saveImages()
    {
        const QString folder = qEnvironmentVariable("LTS_MENU_IMAGES");
        if (folder.isEmpty()) {
            return;
        }
        // The folder can be missing on a build server
        QVERIFY(QDir().mkpath(folder));

        const auto select = [](Model model, int row) {
            for (int i = 0; i < row; i++) {
                model.handleInput(Input::Down);
            }
            return model.view();
        };
        Model main;
        main.open(fullConfig());
        Model controller;
        controller.open(controllerConfig());
        Model keys;
        keys.open(fullConfig());
        for (int i = 0; i < 20 && !keys.isOn(Page::Keys); i++) {
            Model next = keys;
            next.handleInput(Input::Select);
            keys.handleInput(Input::Down);
            if (next.isOn(Page::Keys)) {
                keys = next;
            }
        }
        Model quit;
        quit.open(fullConfig());
        for (int i = 0; i < 13; i++) {
            quit.handleInput(Input::Down);
        }
        quit.handleInput(Input::Select);
        Model more;
        more.open(fullConfig(), Page::More);
        Model commands;
        commands.open(fullConfig(), Page::ServerCommands);
        commands.setServerCommands(difficultNames() + difficultNames());
        commands.setNotice(QStringLiteral("Command sent:\nRestart Steam"));
        Model error;
        error.open(fullConfig(), Page::ServerCommands);
        error.setServerCommands({}, QStringLiteral("Could not get the server commands from the PC"));
        const QStringList monitorNames = { difficultNames().at(0), QStringLiteral("DELL U2723QE"), difficultNames().at(2), difficultNames().at(3) };
        MenuView message;
        message.message = QStringLiteral("Command sent:\nRestart Steam");
        MenuView shortMessage;
        shortMessage.message = QStringLiteral("Clipboard sent to the PC");

        const QVector<NamedView> views = {
            { QStringLiteral("main"), select(main, 2) },
            { QStringLiteral("main-warning"), select(main, 12) },
            { QStringLiteral("controller"), select(controller, 5) },
            { QStringLiteral("monitors"), monitorsWith(fullConfig(), monitorNames).view() },
            { QStringLiteral("keys"), select(keys, 4) },
            { QStringLiteral("quit"), quit.view() },
            { QStringLiteral("quit-yes"), select(quit, 1) },
            { QStringLiteral("more"), select(more, 1) },
            { QStringLiteral("commands"), commands.view() },
            { QStringLiteral("loading"), monitorsWith(fullConfig(), {}).view() },
            { QStringLiteral("error"), error.view() },
            { QStringLiteral("message"), message },
            { QStringLiteral("short-message"), shortMessage },
        };
        for (const QSize& window : { QSize(1280, 720), QSize(1920, 1080), QSize(3840, 2160) }) {
            for (const NamedView& item : views) {
                const QString file = folder + QLatin1Char('/') + item.name + QLatin1Char('-') + QString::number(window.height()) + QStringLiteral(".png");
                QVERIFY(drawMenuPanel(item.view, window).save(file));
            }
        }
    }
};

int main(int argc, char* argv[])
{
#ifdef Q_OS_WIN32
    // As in the app: "offscreen" has no Windows fonts
    qputenv("QT_QPA_PLATFORM", "windows");
#else
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
#endif
    QGuiApplication app(argc, argv);
    const QString font = qEnvironmentVariable("LTS_MENU_FONT");
    if (!font.isEmpty()) {
        QGuiApplication::setFont(QFont(font));
    }
    TestMenuPanel test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_menupanel.moc"
