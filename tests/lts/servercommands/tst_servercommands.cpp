#include "lts/servercommands/servercommandmenu.h"

#include <QtTest>

using Effect = ServerCommandMenu::Effect;

class TestServerCommands : public QObject
{
    Q_OBJECT

private:
    // The size of the overlay's text buffer, see overlaymanager.h
    static constexpr int OVERLAY_BUFFER_SIZE = 1024;

    static QStringList names(int count)
    {
        QStringList list;
        for (int i = 0; i < count; i++) {
            list.append(QStringLiteral("Name %1").arg(i));
        }
        return list;
    }

    static ServerCommandMenu menuWith(const QStringList& list)
    {
        ServerCommandMenu menu;
        menu.open();
        menu.setCommands(list);
        return menu;
    }

    static void press(ServerCommandMenu& menu, SDL_Scancode key, bool swallow, Effect effect, int index = -1)
    {
        const auto result = menu.handleKey(key, true);
        QCOMPARE(result.swallow, swallow);
        QCOMPARE(int(result.effect), int(effect));
        QCOMPARE(result.index, index);
    }

    static void release(ServerCommandMenu& menu, SDL_Scancode key, bool swallow)
    {
        const auto result = menu.handleKey(key, false);
        QCOMPARE(result.swallow, swallow);
        QCOMPARE(int(result.effect), int(Effect::None));
    }

private slots:
    void closedPassesEverything()
    {
        ServerCommandMenu menu;
        for (int key = 0; key < SDL_NUM_SCANCODES; key++) {
            press(menu, SDL_Scancode(key), false, Effect::None);
            release(menu, SDL_Scancode(key), false);
        }
    }

    void openPassesOtherKeys()
    {
        ServerCommandMenu menu = menuWith(names(3));
        for (int key = 0; key < SDL_NUM_SCANCODES; key++) {
            const bool taken = (key >= SDL_SCANCODE_1 && key <= SDL_SCANCODE_0) ||
                    (key >= SDL_SCANCODE_KP_1 && key <= SDL_SCANCODE_KP_0) || key == SDL_SCANCODE_ESCAPE;
            if (!taken) {
                // Including the page keys: there is only one page
                press(menu, SDL_Scancode(key), false, Effect::None);
                release(menu, SDL_Scancode(key), false);
            }
        }
        QVERIFY(menu.isOpen());
    }

    void digitRunsAndCloses_data()
    {
        QTest::addColumn<int>("key");
        QTest::addColumn<int>("index");
        QTest::newRow("1") << int(SDL_SCANCODE_1) << 0;
        QTest::newRow("9") << int(SDL_SCANCODE_9) << 8;
        QTest::newRow("keypad 1") << int(SDL_SCANCODE_KP_1) << 0;
        QTest::newRow("keypad 9") << int(SDL_SCANCODE_KP_9) << 8;
    }

    void digitRunsAndCloses()
    {
        QFETCH(int, key);
        QFETCH(int, index);
        ServerCommandMenu menu = menuWith(names(9));
        press(menu, SDL_Scancode(key), true, Effect::Run, index);
        QVERIFY(!menu.isOpen());
        QCOMPARE(menu.label(index), QStringLiteral("Name %1").arg(index));

        // The key up event comes after the list was closed. After that the key is the host's again.
        release(menu, SDL_Scancode(key), true);
        press(menu, SDL_Scancode(key), false, Effect::None);
        release(menu, SDL_Scancode(key), false);
    }

    void digitWithoutCommand()
    {
        ServerCommandMenu menu = menuWith(names(3));
        for (SDL_Scancode key : { SDL_SCANCODE_4, SDL_SCANCODE_0, SDL_SCANCODE_KP_0, SDL_SCANCODE_KP_9 }) {
            press(menu, key, true, Effect::None);
            release(menu, key, true);
        }
        QVERIFY(menu.isOpen());
    }

    void escapeCloses()
    {
        ServerCommandMenu menu = menuWith(names(3));
        press(menu, SDL_SCANCODE_ESCAPE, true, Effect::Close);
        QVERIFY(!menu.isOpen());
        release(menu, SDL_SCANCODE_ESCAPE, true);
        press(menu, SDL_SCANCODE_ESCAPE, false, Effect::None);
    }

    void loadingRunsNothing()
    {
        ServerCommandMenu menu = menuWith(names(3));
        menu.close();
        menu.open();
        QVERIFY(menu.isLoading());
        QVERIFY(!menu.text().contains(QStringLiteral("Name")));
        press(menu, SDL_SCANCODE_1, true, Effect::None);

        // Still down when the list arrives
        menu.setCommands(names(3));
        QVERIFY(!menu.isLoading());
        release(menu, SDL_SCANCODE_1, true);
        QVERIFY(menu.isOpen());

        menu.open();
        press(menu, SDL_SCANCODE_ESCAPE, true, Effect::Close);
    }

    // The host saw these go down, so it must see them go up
    void keysHeldBeforeOpening()
    {
        ServerCommandMenu menu;
        for (SDL_Scancode key : { SDL_SCANCODE_LCTRL, SDL_SCANCODE_LALT, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_1 }) {
            press(menu, key, false, Effect::None);
        }
        menu.open();
        menu.setCommands(names(3));
        for (SDL_Scancode key : { SDL_SCANCODE_LCTRL, SDL_SCANCODE_LALT, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_1 }) {
            release(menu, key, false);
        }
    }

    void lostKeyUp()
    {
        ServerCommandMenu menu = menuWith(names(3));
        press(menu, SDL_SCANCODE_2, true, Effect::Run, 1);
        press(menu, SDL_SCANCODE_2, false, Effect::None);
        release(menu, SDL_SCANCODE_2, false);
    }

    void pages_data()
    {
        QTest::addColumn<int>("count");
        QTest::addColumn<int>("pages");
        QTest::newRow("1") << 1 << 1;
        QTest::newRow("9") << 9 << 1;
        QTest::newRow("10") << 10 << 2;
        QTest::newRow("18") << 18 << 2;
        QTest::newRow("256") << 256 << 29;
    }

    void pages()
    {
        QFETCH(int, count);
        QFETCH(int, pages);
        ServerCommandMenu menu = menuWith(names(count));

        int index = 0;
        for (int page = 0; page < pages; page++) {
            const QStringList lines = menu.text().split(QLatin1Char('\n'));
            QCOMPARE(lines.first(), pages == 1 ? QStringLiteral("Server commands") :
                                                 QStringLiteral("Server commands (%1/%2)").arg(page + 1).arg(pages));
            QCOMPARE(lines.last().contains(QStringLiteral("PgDn")), pages > 1);
            for (int i = 1; i < lines.size() - 1; i++) {
                QCOMPARE(lines.at(i), QStringLiteral("%1  Name %2").arg(i).arg(index));

                // What the line says is what its digit runs
                ServerCommandMenu copy = menu;
                press(copy, SDL_Scancode(SDL_SCANCODE_1 + i - 1), true, Effect::Run, index);
                index++;
            }
            if (page < pages - 1) {
                press(menu, SDL_SCANCODE_PAGEDOWN, true, Effect::Redraw);
                release(menu, SDL_SCANCODE_PAGEDOWN, true);
            }
        }
        QCOMPARE(index, count);

        if (pages > 1) {
            // The ends don't wrap around
            press(menu, SDL_SCANCODE_PAGEDOWN, true, Effect::None);
            for (int page = pages - 1; page > 0; page--) {
                press(menu, SDL_SCANCODE_PAGEUP, true, Effect::Redraw);
            }
            press(menu, SDL_SCANCODE_PAGEUP, true, Effect::None);
            QVERIFY(menu.text().contains(QStringLiteral("1  Name 0\n")));

            // Opening it again starts at the first page
            press(menu, SDL_SCANCODE_PAGEDOWN, true, Effect::Redraw);
            menu.open();
            menu.setCommands(names(count));
            QVERIFY(menu.text().contains(QStringLiteral("1  Name 0\n")));
        }
    }

    void labels_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("label");
        const QString placeholder = QStringLiteral("Command 5");
        QTest::newRow("plain") << QStringLiteral("Restart PC") << QStringLiteral("Restart PC");
        QTest::newRow("empty") << QString() << placeholder;
        QTest::newRow("spaces") << QStringLiteral(" \t ") << placeholder;
        QTest::newRow("symbols") << QStringLiteral("---") << placeholder;
        QTest::newRow("no glyphs") << QString::fromUtf8("\xE9\x87\x8D\xE5\x90\xAF") << placeholder;
        QTest::newRow("accents") << QString::fromUtf8("Red\xC3\xA9marrer l\xE2\x80\x99h\xC3\xB4te") << QStringLiteral("Redemarrer l'hote");
        QTest::newRow("emoji") << QString::fromUtf8("Go \xF0\x9F\x9A\x80") << QStringLiteral("Go ?");
        QTest::newRow("lines") << QStringLiteral("a\r\nb\n9  c") << QStringLiteral("a b 9 c");
        QTest::newRow("nul and bidi") << (QStringLiteral("a") + QChar(0) + QChar(0x202E) + QStringLiteral("b")) << QStringLiteral("a b");
        QTest::newRow("format") << QStringLiteral("%s %n %1 100%") << QStringLiteral("%s %n %1 100%");
        QTest::newRow("40") << QString(40, QLatin1Char('x')) << QString(40, QLatin1Char('x'));
        QTest::newRow("41") << QString(41, QLatin1Char('x')) << QString(37, QLatin1Char('x')) + QStringLiteral("...");
    }

    void labels()
    {
        QFETCH(QString, name);
        QFETCH(QString, label);
        QCOMPARE(ServerCommandMenu::makeLabel(name, 4), label);
    }

    // Any character, also a lone surrogate, must leave printable ASCII on one line
    void labelsAreAscii()
    {
        for (int u = 0; u <= 0xFFFF; u++) {
            const QString label = ServerCommandMenu::makeLabel(QStringLiteral("x") + QChar(ushort(u)) + QStringLiteral("x"), 0);
            for (const QChar c : label) {
                QVERIFY2(c.unicode() >= ' ' && c.unicode() <= '}', qPrintable(QString::number(u, 16)));
            }
        }
    }

    void fitsOverlayBuffer()
    {
        // One of these decomposes to 18 characters
        for (const QString& name : { QString(128, QLatin1Char('W')), QString(128, QChar(0xFDFA)), QString(128, QChar(0x91CD)) }) {
            QStringList list;
            for (int i = 0; i < 256; i++) {
                list.append(name);
            }
            ServerCommandMenu menu = menuWith(list);
            for (int page = 0; page < 29; page++) {
                QVERIFY(menu.text().toUtf8().size() < OVERLAY_BUFFER_SIZE);
                QVERIFY(menu.text().count(QLatin1Char('\n')) <= 10);
                menu.handleKey(SDL_SCANCODE_PAGEDOWN, true);
            }
        }
    }
};

QTEST_APPLESS_MAIN(TestServerCommands)
#include "tst_servercommands.moc"
