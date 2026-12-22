#include "lts/streammenu/appafterstream.h"
#include "lts/streammenu/cursormove.h"
#include "lts/streammenu/hostkeys.h"
#include "lts/streammenu/inputgate.h"
#include "lts/streammenu/menulabel.h"
#include "lts/streammenu/monitorlist.h"
#include "lts/streammenu/streammenumodel.h"

#include <Limelight.h>

#include <QtTest>

using Model = StreamMenuModel;
using Input = Model::Input;
using Page = Model::Page;
using Step = PadGate::Step;
using Touch = TouchGate::Event;

class TestStreamMenu : public QObject
{
    Q_OBJECT

private:
    // The size of the overlay's text buffer, see overlaymanager.h
    static constexpr int OVERLAY_BUFFER_SIZE = 1024;
    // Checked against the real font: 56 characters fit into the overlay's width
    static constexpr int MAX_LINE_LENGTH = 56;
    static constexpr int MAX_LINES = 18;

    static StreamMenuConfig fullConfig()
    {
        StreamMenuConfig config;
        config.hostKeys = config.monitors = config.serverCommands = config.sendClipboard = config.fetchClipboard = true;
        config.quitGame = config.windowControls = config.desktopMouse = config.mouseCaptured = true;
        return config;
    }

    static QStringList names(int count)
    {
        QStringList list;
        for (int i = 0; i < count; i++) {
            list.append(QStringLiteral("Name %1").arg(i));
        }
        return list;
    }

    static Model listWith(const QStringList& list)
    {
        Model model;
        model.open(fullConfig(), Page::ServerCommands);
        model.setServerCommands(list);
        return model;
    }

    static QString selectedLine(const Model& model)
    {
        for (const QString& line : model.text().split(QLatin1Char('\n'))) {
            if (line.startsWith(QStringLiteral("> "))) {
                return line;
            }
        }
        return QString();
    }

    // Moves down to the entry and picks it
    static Model::Result pick(Model& model, const QString& label)
    {
        for (int i = 0; i < 300; i++) {
            if (selectedLine(model).contains(label)) {
                return model.handleInput(Input::Select);
            }
            model.handleInput(Input::Down);
        }
        return Model::Result();
    }

    static void checkSize(const Model& model)
    {
        const QString text = model.text();
        QVERIFY2(text.toUtf8().size() < OVERLAY_BUFFER_SIZE, qPrintable(text));
        const QStringList lines = text.split(QLatin1Char('\n'));
        QVERIFY(lines.size() <= MAX_LINES);
        for (const QString& line : lines) {
            QVERIFY2(line.size() <= MAX_LINE_LENGTH, qPrintable(line));
            for (const QChar c : line) {
                QVERIFY(c.unicode() >= ' ' && c.unicode() <= '}');
            }
        }
    }

    static PadState buttons(int flags)
    {
        PadState state;
        state.buttons = flags;
        return state;
    }

private slots:
    void keysForInput()
    {
        QCOMPARE(int(Model::inputForKey(SDL_SCANCODE_RETURN, true)->input), int(Input::Select));
        QCOMPARE(int(Model::inputForKey(SDL_SCANCODE_ESCAPE, true)->input), int(Input::Back));
        QCOMPARE(Model::inputForKey(SDL_SCANCODE_1, true)->digit, 1);
        QCOMPARE(Model::inputForKey(SDL_SCANCODE_9, true)->digit, 9);
        QCOMPARE(Model::inputForKey(SDL_SCANCODE_0, true)->digit, 0);
        QCOMPARE(Model::inputForKey(SDL_SCANCODE_KP_1, true)->digit, 1);
        QCOMPARE(Model::inputForKey(SDL_SCANCODE_KP_9, true)->digit, 9);
        QCOMPARE(Model::inputForKey(SDL_SCANCODE_KP_0, true)->digit, 0);
        for (SDL_Scancode key : { SDL_SCANCODE_O, SDL_SCANCODE_R, SDL_SCANCODE_LCTRL, SDL_SCANCODE_SPACE }) {
            QVERIFY(!Model::inputForKey(key, true));
        }
    }

    void keypadWithoutNumLock()
    {
        const auto input = [](SDL_Scancode key) { return int(Model::inputForKey(key, false)->input); };
        QCOMPARE(input(SDL_SCANCODE_KP_8), int(Input::Up));
        QCOMPARE(input(SDL_SCANCODE_KP_2), int(Input::Down));
        QCOMPARE(input(SDL_SCANCODE_KP_4), int(Input::PreviousPage));
        QCOMPARE(input(SDL_SCANCODE_KP_6), int(Input::NextPage));
        QCOMPARE(input(SDL_SCANCODE_KP_9), int(Input::PreviousPage));
        QCOMPARE(input(SDL_SCANCODE_KP_3), int(Input::NextPage));
        QCOMPARE(input(SDL_SCANCODE_KP_ENTER), int(Input::Select));
        for (SDL_Scancode key : { SDL_SCANCODE_KP_0, SDL_SCANCODE_KP_1, SDL_SCANCODE_KP_5, SDL_SCANCODE_KP_7 }) {
            QVERIFY(!Model::inputForKey(key, false));
        }

        // The other digits don't depend on it
        QCOMPARE(Model::inputForKey(SDL_SCANCODE_8, false)->digit, 8);
        QCOMPARE(Model::inputForKey(SDL_SCANCODE_0, false)->digit, 0);
    }

    void closedDoesNothing()
    {
        Model model;
        QVERIFY(!model.isOpen());
        QVERIFY(model.text().isEmpty());
        const auto result = model.handleInput(Input::Select);
        QVERIFY(!result.redraw && !result.closed && result.action == MenuAction::None);
    }

    void hiddenEntries()
    {
        Model model;
        model.open(StreamMenuConfig());
        const QString text = model.text();
        for (const char* label : { "Monitor", "Server", "clipboard", "Send keys", "Full screen", "Minimize", "Quit", "the mouse" }) {
            QVERIFY2(!text.contains(QLatin1String(label)), label);
        }
        for (const char* label : { "Resume", "statistics", "Mouse mode", "More", "Disconnect" }) {
            QVERIFY2(text.contains(QLatin1String(label)), label);
        }

        model.open(fullConfig());
        for (const char* label : { "Monitor", "Server", "Send clipboard", "Get clipboard", "Send keys", "Full screen", "Minimize", "Quit", "Free the mouse" }) {
            QVERIFY2(model.text().contains(QLatin1String(label)), label);
        }
        QVERIFY(!model.text().contains(QLatin1Char('/'))); // One page
        checkSize(model);
    }

    void selectionWrapsOnlyDown()
    {
        Model model;
        model.open(fullConfig());
        QVERIFY(selectedLine(model).contains(QStringLiteral("Resume")));
        QVERIFY(!model.handleInput(Input::Up).redraw);
        QVERIFY(selectedLine(model).contains(QStringLiteral("Resume")));

        QVERIFY(model.handleInput(Input::Down).redraw);
        QVERIFY(model.handleInput(Input::Up).redraw);
        QVERIFY(selectedLine(model).contains(QStringLiteral("Resume")));

        while (!selectedLine(model).contains(QStringLiteral("Quit the game"))) {
            QVERIFY(model.handleInput(Input::Down).redraw);
        }
        QVERIFY(model.handleInput(Input::Down).redraw);
        QVERIFY(selectedLine(model).contains(QStringLiteral("Resume")));

        const auto result = model.handleInput(Input::Select);
        QVERIFY(result.closed);
        QCOMPARE(int(result.action), int(MenuAction::Resume));
        QVERIFY(!model.isOpen());
    }

    // What a line says is what its digit does, and nothing with a digit ends the stream
    void digitsMatchText()
    {
        Model model;
        model.open(fullConfig());
        int found = 0;
        for (const QString& line : model.text().split(QLatin1Char('\n'))) {
            if (line.size() > 5 && line.at(2).isDigit()) {
                Model byDigit = model;
                Model bySelection = model;
                const auto a = byDigit.handleInput(Input::Digit, line.at(2).digitValue());
                const auto b = pick(bySelection, line.mid(5, 20).trimmed());
                QCOMPARE(int(a.action), int(b.action));
                QCOMPARE(byDigit.text(), bySelection.text());
                QVERIFY(a.action != MenuAction::Disconnect && a.action != MenuAction::QuitGame);
                found++;
            }
        }
        QCOMPARE(found, 10);
    }

    void unusedDigit()
    {
        Model model;
        model.open(StreamMenuConfig());
        const auto result = model.handleInput(Input::Digit, 9);
        QVERIFY(!result.redraw && !result.closed);
        QVERIFY(model.isOpen());
    }

    void submenuAndBack()
    {
        Model model;
        model.open(fullConfig());
        auto result = pick(model, QStringLiteral("Send keys"));
        QVERIFY(result.redraw && !result.closed && result.action == MenuAction::None);
        QVERIFY(model.isOn(Page::Keys));
        checkSize(model);

        // Back to the entry it came from
        result = model.handleInput(Input::Back);
        QVERIFY(result.redraw && !result.closed);
        QVERIFY(model.isOn(Page::Main));
        QVERIFY(selectedLine(model).contains(QStringLiteral("Send keys")));

        result = model.handleInput(Input::Back);
        QVERIFY(result.closed);
        QCOMPARE(int(result.action), int(MenuAction::None));
    }

    void sendKeysValues()
    {
        int digit = 0;
        for (int i = 0; i < hostKeysForMenu().size(); i++) {
            const HostKeys& keys = hostKeysForMenu().at(i);
            const QString label = QString::fromLatin1(keys.label);
            Model model;
            model.open(fullConfig());
            pick(model, QStringLiteral("Send keys"));

            // Alt+F4 could close a game, so a slip must not press it
            QCOMPARE(keys.hasDigit, label != QStringLiteral("Alt+F4"));
            const auto result = keys.hasDigit ? model.handleInput(Input::Digit, ++digit) : pick(model, label);
            QVERIFY(result.closed);
            QCOMPARE(int(result.action), int(MenuAction::SendKeys));
            QCOMPARE(result.value, i);
            QCOMPARE(result.label, label);
        }
        QCOMPARE(digit, int(hostKeysForMenu().size()) - 1);
    }

    void quitAsks()
    {
        Model model;
        model.open(fullConfig());
        pick(model, QStringLiteral("Quit the game"));
        QVERIFY(model.isOn(Page::ConfirmQuit));
        checkSize(model);

        // A second press of the same button is a "no", and digits do nothing
        QVERIFY(!model.handleInput(Input::Digit, 2).closed);
        Model no = model;
        QVERIFY(!no.handleInput(Input::Select).closed);
        QVERIFY(no.isOn(Page::Main));

        const auto result = pick(model, QStringLiteral("Yes"));
        QVERIFY(result.closed);
        QCOMPARE(int(result.action), int(MenuAction::QuitGame));
    }

    void stateLabels()
    {
        StreamMenuConfig config = fullConfig();
        config.statisticsShown = config.desktopMouse = config.fullScreen = config.disconnectQuitsGame = true;
        Model model;
        model.open(config);
        for (const char* label : { "Hide statistics", "use game", "in a window", "Disconnect and quit game" }) {
            QVERIFY2(model.text().contains(QLatin1String(label)), label);
        }
        checkSize(model);
    }

    void controllerHints()
    {
        StreamMenuConfig config = fullConfig();
        config.usesController = true;
        Model model;
        model.open(config);
        QVERIFY(!model.text().contains(QStringLiteral("Ctrl")));
        QVERIFY(model.text().contains(QStringLiteral("Select+L1+R1+X")));
        QVERIFY(model.text().contains(QStringLiteral("Start+Select+L1+R1")));
        QVERIFY(model.text().endsWith(QStringLiteral("A: select  B: close")));
        checkSize(model);

        config.controllerQuitCombo = false;
        model.open(config);
        QVERIFY(!model.text().contains(QStringLiteral("Start+Select+L1+R1")));
    }

    void moreEntries()
    {
        Model model;
        model.open(fullConfig());
        pick(model, QStringLiteral("More"));
        QVERIFY(model.isOn(Page::More));
        for (const char letter : { 'V', 'C', 'L', 'K' }) {
            QVERIFY(model.text().contains(QStringLiteral("Ctrl+Alt+Shift+") + QLatin1Char(letter)));
        }
        QVERIFY(!model.text().contains(QStringLiteral("Ctrl+Alt+Shift+Z")));
        // Freeing the mouse is on the first page only
        for (const char* label : { "Free the mouse", "Capture" }) {
            QVERIFY2(!model.text().contains(QLatin1String(label)), label);
        }
        checkSize(model);
    }

    // Right after "Resume", whatever else the host offers
    void freeTheMouse_data()
    {
        QTest::addColumn<bool>("captured");
        QTest::addColumn<QString>("label");
        QTest::addColumn<int>("action");
        QTest::newRow("captured") << true << "Free the mouse" << int(MenuAction::FreeMouse);
        QTest::newRow("free") << false << "Capture the mouse" << int(MenuAction::CaptureMouse);
    }

    void freeTheMouse()
    {
        QFETCH(bool, captured);
        QFETCH(QString, label);
        QFETCH(int, action);

        StreamMenuConfig config = fullConfig();
        config.mouseCaptured = captured;
        for (bool everything : { true, false }) {
            config.hostKeys = config.monitors = config.serverCommands = everything;
            config.sendClipboard = config.fetchClipboard = config.quitGame = everything;

            Model model;
            model.open(config);
            const QString line = model.text().split(QLatin1Char('\n')).at(2);
            QVERIFY2(line.startsWith(QStringLiteral("  1  ") + label), qPrintable(line));
            QVERIFY2(line.endsWith(QStringLiteral(" Ctrl+Alt+Shift+Z")), qPrintable(line));
            QCOMPARE(model.text().count(QStringLiteral("Ctrl+Alt+Shift+Z")), 1);

            const auto result = model.handleInput(Input::Digit, 1);
            QVERIFY(result.closed);
            QCOMPARE(int(result.action), action);
        }

        // There is no controller combo for it
        config.usesController = true;
        Model model;
        model.open(config);
        model.handleInput(Input::Down);
        QCOMPARE(selectedLine(model), QStringLiteral("> ") + label);
        QCOMPARE(int(model.handleInput(Input::Select).action), action);

        config.windowControls = false;
        model.open(config);
        QVERIFY(!model.text().contains(label));
    }

    // With everything, there is one entry more than there are digits
    void digitsOfFullMenu()
    {
        Model model;
        model.open(fullConfig());
        QStringList numbered, others;
        for (const QString& line : model.text().split(QLatin1Char('\n')).mid(1)) {
            if (line.size() > 5) {
                (line.at(2).isDigit() ? numbered : others).append(line.mid(line.at(2).isDigit() ? 2 : 5));
            }
        }
        QCOMPARE(numbered.size(), 10);
        QVERIFY2(numbered.last().startsWith(QStringLiteral("0  More...")), qPrintable(numbered.last()));
        for (const char* label : { "Minimize", "Disconnect", "Quit the game" }) {
            for (const QString& line : numbered) {
                QVERIFY2(!line.contains(QLatin1String(label)), qPrintable(line));
            }
        }
    }

    // It must not say or do the same as Ctrl+Alt+Shift+E, which also quits the game
    void exitKeepsGame()
    {
        for (bool setting : { false, true }) {
            StreamMenuConfig config = fullConfig();
            config.disconnectQuitsGame = setting;
            Model model;
            model.open(config, Page::More);
            QVERIFY(!model.text().contains(QStringLiteral("Ctrl+Alt+Shift+E")));
            const auto result = pick(model, QStringLiteral("close Moonlight (game keeps running)"));
            QVERIFY(result.closed);
            QCOMPARE(int(result.action), int(MenuAction::DisconnectAndExit));

            QVERIFY(!quitsApp(AppAfterStream::Keep, setting));
            QVERIFY(quitsApp(AppAfterStream::Quit, setting));
            QCOMPARE(quitsApp(AppAfterStream::FollowSetting, setting), setting);
        }
    }

    void serverCommandsLoad()
    {
        Model model;
        model.open(fullConfig());
        auto result = pick(model, QStringLiteral("Server commands"));
        QCOMPARE(int(result.action), int(MenuAction::OpenServerCommands));
        QVERIFY(!result.closed);
        QVERIFY(model.isLoading());

        // Nothing to pick yet
        QVERIFY(!model.handleInput(Input::Select).closed);
        QVERIFY(!model.handleInput(Input::Digit, 1).closed);
        QVERIFY(!model.handleInput(Input::Down).redraw);
        checkSize(model);

        model.setServerCommands(names(3));
        QVERIFY(!model.isLoading());
        result = model.handleInput(Input::Digit, 2);
        QVERIFY(result.closed);
        QCOMPARE(int(result.action), int(MenuAction::RunServerCommand));
        QCOMPARE(result.value, 1);
        QCOMPARE(result.label, QStringLiteral("Name 1"));
    }

    void serverCommandsFail()
    {
        Model model;
        model.open(fullConfig());
        pick(model, QStringLiteral("Server commands"));
        model.setServerCommands({}, QStringLiteral("The PC has no server commands"));
        QVERIFY(!model.isLoading());
        for (Input input : { Input::Select, Input::Down, Input::Up, Input::NextPage, Input::PreviousPage, Input::Digit }) {
            QVERIFY(!model.handleInput(input, 1).closed);
        }
        QCOMPARE(model.text(), QStringLiteral("Server commands\nThe PC has no server commands\nEsc: back"));
        QVERIFY(!model.handleInput(Input::Back).closed);
        QVERIFY(model.isOn(Page::Main));
    }

    void lateListIsIgnored()
    {
        Model model;
        model.open(fullConfig());
        pick(model, QStringLiteral("Server commands"));
        model.handleInput(Input::Back);
        const QString text = model.text();
        model.setServerCommands(names(3));
        model.setMonitors({ { QStringLiteral("Screen"), 7, true } });
        QCOMPARE(model.text(), text);

        model.close();
        model.setServerCommands(names(3));
        QVERIFY(!model.isOpen());
    }

    void directOpenHasNoWayBack()
    {
        Model model = listWith(names(2));
        QVERIFY(model.text().endsWith(QStringLiteral("Esc: close")));
        QVERIFY(model.handleInput(Input::Back).closed);
        QVERIFY(!model.isOpen());
    }

    void pages_data()
    {
        QTest::addColumn<int>("count");
        QTest::addColumn<int>("pages");
        QTest::newRow("1") << 1 << 1;
        QTest::newRow("9") << 9 << 1;
        QTest::newRow("10") << 10 << 2;
        QTest::newRow("256") << 256 << 29;
    }

    void pages()
    {
        QFETCH(int, count);
        QFETCH(int, pages);
        Model model = listWith(names(count));

        int index = 0;
        for (int page = 0; page < pages; page++) {
            const QStringList lines = model.text().split(QLatin1Char('\n'));
            QCOMPARE(lines.first(), pages == 1 ? QStringLiteral("Server commands") :
                                                 QStringLiteral("Server commands (%1/%2)").arg(page + 1).arg(pages));
            QCOMPARE(lines.last().contains(QStringLiteral("page")), pages > 1);
            for (int i = 1; i < lines.size() - 1; i++) {
                QCOMPARE(lines.at(i).mid(2), QStringLiteral("%1  Name %2").arg(i).arg(index));
                Model copy = model;
                QCOMPARE(copy.handleInput(Input::Digit, i).value, index);
                index++;
            }
            QCOMPARE(model.handleInput(Input::NextPage).redraw, page < pages - 1);
        }
        QCOMPARE(index, count);

        for (int page = pages - 1; page > 0; page--) {
            QVERIFY(model.handleInput(Input::PreviousPage).redraw);
        }
        QVERIFY(!model.handleInput(Input::PreviousPage).redraw);

        // The selection reaches every entry and crosses pages
        for (int i = 0; i < count; i++) {
            Model copy = model;
            QCOMPARE(copy.handleInput(Input::Select).value, i);
            model.handleInput(Input::Down);
        }
        QCOMPARE(model.handleInput(Input::Select).value, 0);
    }

    void monitorsFallBack()
    {
        Model model;
        model.open(fullConfig());
        const auto opened = pick(model, QStringLiteral("Monitor"));
        QCOMPARE(int(opened.action), int(MenuAction::None)); // Nothing to load
        QVERIFY(!model.isLoading());
        for (int i = 0; i < 4; i++) {
            Model copy = model;
            const auto result = copy.handleInput(Input::Digit, i + 1);
            QCOMPARE(int(result.action), int(MenuAction::SwitchMonitorByKey));
            QCOMPARE(result.value, i);
            QCOMPARE(result.label, QStringLiteral("Monitor %1").arg(i + 1));
        }
        QVERIFY(!model.handleInput(Input::Digit, 5).closed);
    }

    void monitorsWithNames()
    {
        StreamMenuConfig config = fullConfig();
        config.monitorNames = true;
        Model model;
        model.open(config);
        QCOMPARE(int(pick(model, QStringLiteral("Monitor")).action), int(MenuAction::OpenMonitors));
        QVERIFY(model.isLoading());
        Model failed = model;

        model.setMonitors({ { QStringLiteral("LG\nULTRAGEAR"), 5, false },
                            { QStringLiteral("Dell"), 9, true },
                            { QString(), 2, false },
                            { QString(200, QLatin1Char('W')), 3, false } });
        checkSize(model);
        QVERIFY(model.text().contains(QStringLiteral("LG ULTRAGEAR")));
        QVERIFY(model.text().contains(QStringLiteral("Monitor 3")));
        QVERIFY(selectedLine(model).contains(QStringLiteral("Dell")));
        QVERIFY(selectedLine(model).endsWith(QStringLiteral("(active)")));
        QCOMPARE(model.text().count(QStringLiteral("(active)")), 1);
        const auto picked = model.handleInput(Input::Digit, 1);
        QCOMPARE(int(picked.action), int(MenuAction::SwitchMonitor));
        QCOMPARE(picked.value, 5);

        failed.setMonitors({});
        QVERIFY(!failed.isLoading());
        const auto byKey = failed.handleInput(Input::Digit, 4);
        QCOMPARE(int(byKey.action), int(MenuAction::SwitchMonitorByKey));
        QCOMPARE(byKey.value, 3);
    }

    void monitorList()
    {
        const auto monitors = parseMonitorList(R"json({"displays":[
            {"id":"{aaaaaaaa-0000-0000-0000-000000000001}","number":1,"name":"LG ULTRAGEAR","label":"LG ULTRAGEAR (1)",
             "virtual":false,"primary":true,"capturing":false,"x":0,"y":0,"width":2560,"height":1440,"new":[1]},
            {"number":2,"label":"No id"}, 7,
            {"id":"b","label":5,"capturing":"yes"},
            {"id":"c","label":"\u00c9cran","capturing":true}]})json");
        QCOMPARE(int(monitors.size()), 3);
        QCOMPARE(monitors.at(0).id, QStringLiteral("{aaaaaaaa-0000-0000-0000-000000000001}"));
        QCOMPARE(monitors.at(0).label, QStringLiteral("LG ULTRAGEAR (1)"));
        QVERIFY(!monitors.at(0).capturing);
        QVERIFY(monitors.at(1).label.isEmpty() && !monitors.at(1).capturing);
        QVERIFY(monitors.at(2).capturing);

        for (const char* json : { "", "{}", "[]", "null", "{\"displays\":[]}", "{\"displays\":{}}", "{\"displays\":[{\"id\":\"a\"}",
                                  "{\"error\":\"not_streaming\",\"message\":\"x\"}",
                                  "<?xml version=\"1.0\"?><root status_code=\"404\"/>" }) {
            QVERIFY2(parseMonitorList(json).isEmpty(), json);
        }

        QByteArray many = "{\"displays\":[{\"id\":\"0\"}";
        for (int i = 0; i < 1000; i++) {
            many += ",{\"id\":\"a\"}";
        }
        QCOMPARE(int(parseMonitorList(many + "]}").size()), 64);
        QVERIFY(parseMonitorList(many + "]}" + QByteArray(300000, ' ')).isEmpty());
    }

    void monitorUrls()
    {
        const QUrl base(QStringLiteral("https://192.0.2.1:47984"));
        QCOMPARE(monitorListUrl(base).toEncoded(), QByteArray("https://192.0.2.1:47984/actions/displays"));
        QCOMPARE(monitorSwitchUrl(base, QStringLiteral("{a-1}"), false).toEncoded(),
                 QByteArray("https://192.0.2.1:47984/actions/displays?id=%7Ba-1%7D"));
        QCOMPARE(monitorSwitchUrl(base, QStringLiteral("a&centerCursor=0#+% \\"), true).toEncoded(),
                 QByteArray("https://192.0.2.1:47984/actions/displays?id=a%26centerCursor%3D0%23%2B%25%20%5C&centerCursor=1"));
    }

    void monitorSwitchReplies()
    {
        QVERIFY(isMonitorSwitchReply("{\"id\": \"{a}\"}", QStringLiteral("{a}")));
        QVERIFY(!isMonitorSwitchReply("{\"id\": \"b\"}", QStringLiteral("a")));
        QVERIFY(!isMonitorSwitchReply("{\"error\": \"unknown_display\"}", QStringLiteral("a")));
        QVERIFY(!isMonitorSwitchReply("", QStringLiteral("a")));
    }

    void notice()
    {
        Model model;
        model.open(fullConfig());
        const QString before = model.text();
        model.setNotice(QStringLiteral("Command sent:\nName"));
        QVERIFY(model.text().contains(QStringLiteral("\nCommand sent:\nName\n")));
        QVERIFY(model.handleInput(Input::PreviousPage).redraw);
        QCOMPARE(model.text(), before);
    }

    // The longest things that can be shown
    void fitsOverlayBuffer()
    {
        const QString notice = QStringLiteral("Command not sent, not supported by this PC:\n") + QString(40, QLatin1Char('W'));

        // One of these decomposes to 18 characters
        for (const QString& name : { QString(128, QLatin1Char('W')), QString(128, QChar(0xFDFA)), QString(128, QChar(0x91CD)) }) {
            QStringList list;
            QVector<StreamMenuMonitor> monitors;
            for (int i = 0; i < 256; i++) {
                list.append(name);
                monitors.append({ name, i, true });
            }

            Model model = listWith(list);
            for (int page = 0; page < 29; page++) {
                model.setNotice(notice);
                checkSize(model);
                model.handleInput(Input::NextPage);
            }

            StreamMenuConfig config = fullConfig();
            config.monitorNames = true;
            model.open(config, Page::Monitors);
            model.setMonitors(monitors);
            model.setNotice(notice);
            checkSize(model);
        }

        for (Page page : { Page::Main, Page::Keys, Page::More, Page::ConfirmQuit }) {
            Model model;
            model.open(fullConfig(), page);
            model.setNotice(notice);
            checkSize(model);
        }
    }

    void labels_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("label");
        const QString placeholder = QStringLiteral("Placeholder");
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
        QCOMPARE(menuLabel(name, QStringLiteral("Placeholder")), label);
    }

    // Any character, also a lone surrogate, must leave printable ASCII on one line
    void labelsAreAscii()
    {
        for (int u = 0; u <= 0xFFFF; u++) {
            const QString label = menuLabel(QStringLiteral("x") + QChar(ushort(u)) + QStringLiteral("x"), QString());
            for (const QChar c : label) {
                QVERIFY2(c.unicode() >= ' ' && c.unicode() <= '}', qPrintable(QString::number(u, 16)));
            }
        }
    }

    // Presses and releases every combination on a pretend keyboard
    void hostKeysAreBalanced()
    {
        QVector<HostKeys> all = hostKeysForMenu();
        for (int i = 0; i < 4; i++) {
            all.append(hostKeysForMonitor(i));
        }

        for (const HostKeys& keys : all) {
            QList<short> down;
            const auto pressed = hostKeysDown(keys);
            QCOMPARE(pressed.size(), keys.modifiers.size() + 1);
            for (const HostKeyEvent& event : pressed) {
                QVERIFY(event.pressed);
                QVERIFY(event.keyCode & 0x8000);
                down.append(event.keyCode);
            }
            // The key itself is last
            QCOMPARE(short(down.last() & 0xFF), keys.key);

            for (const HostKeyEvent& event : hostKeysUp(keys)) {
                QVERIFY(!event.pressed);
                QCOMPARE(event.keyCode, down.takeLast()); // In reverse order
                QVERIFY(!(event.modifiers & MODIFIER_META));
            }
            QVERIFY(down.isEmpty());
            QCOMPARE(int(hostKeysUp(keys).last().modifiers & ~MODIFIER_EXTENDED), 0);
        }
    }

    void hostKeysModifiers()
    {
        const auto events = hostKeysDown(hostKeysForMonitor(1));
        QCOMPARE(int(events.size()), 4);
        QCOMPARE(int(events.last().keyCode & 0xFF), 0x71); // F2
        QCOMPARE(int(events.last().modifiers), MODIFIER_CTRL | MODIFIER_ALT | MODIFIER_SHIFT);
        QCOMPARE(int(events.first().modifiers), MODIFIER_CTRL);
    }

    void keysPassWhileClosed()
    {
        KeyGate gate;
        for (int key = 0; key < SDL_NUM_SCANCODES; key++) {
            QVERIFY(!gate.handleKey(SDL_Scancode(key), true));
            QVERIFY(!gate.handleKey(SDL_Scancode(key), false));
        }
    }

    // Ctrl+Alt+Shift+O, all still held after the menu was used
    void keysHeldAcrossMenu()
    {
        KeyGate gate;
        const auto combo = { SDL_SCANCODE_LCTRL, SDL_SCANCODE_LALT, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_O };
        for (SDL_Scancode key : combo) {
            QVERIFY(!gate.handleKey(key, true));
        }
        gate.open();
        QVERIFY(gate.handleKey(SDL_SCANCODE_O, false));
        QVERIFY(gate.handleKey(SDL_SCANCODE_RETURN, true));
        gate.close();

        // The host was told that all of these are up
        for (SDL_Scancode key : { SDL_SCANCODE_RETURN, SDL_SCANCODE_LCTRL, SDL_SCANCODE_LALT, SDL_SCANCODE_LSHIFT }) {
            QVERIFY(gate.handleKey(key, false));
        }
        for (SDL_Scancode key : { SDL_SCANCODE_RETURN, SDL_SCANCODE_LCTRL, SDL_SCANCODE_O }) {
            QVERIFY(!gate.handleKey(key, true));
            QVERIFY(!gate.handleKey(key, false));
        }
    }

    void keyUpLost()
    {
        KeyGate gate;
        gate.open();
        QVERIFY(gate.handleKey(SDL_SCANCODE_ESCAPE, true));
        gate.close();
        QVERIFY(!gate.handleKey(SDL_SCANCODE_ESCAPE, true));
        QVERIFY(!gate.handleKey(SDL_SCANCODE_ESCAPE, false));
    }

    void buttonsHeldAcrossMenu()
    {
        const int combo = BACK_FLAG | LB_FLAG | RB_FLAG | Y_FLAG;
        PadGate gate;
        QVERIFY(!gate.handleButton(Y_FLAG, true));
        QVERIFY(!gate.isActive());
        gate.open(buttons(combo));
        QVERIFY(gate.isActive());
        QCOMPARE(gate.filter(buttons(combo)).buttons, 0);

        // Y is let go, A picks an entry, and the rest is still held when the menu closes
        QVERIFY(gate.handleButton(Y_FLAG, false));
        QVERIFY(gate.handleButton(A_FLAG, true));
        int held = BACK_FLAG | LB_FLAG | RB_FLAG | A_FLAG;
        gate.close(buttons(held));
        QCOMPARE(gate.filter(buttons(held)).buttons, 0);

        // Another button works at once
        QVERIFY(!gate.handleButton(B_FLAG, true));
        QCOMPARE(gate.filter(buttons(held | B_FLAG)).buttons, B_FLAG);

        for (int button : { A_FLAG, BACK_FLAG, LB_FLAG, RB_FLAG }) {
            QVERIFY(gate.isActive());
            QVERIFY(gate.handleButton(button, false));
            held &= ~button;
            QCOMPARE(gate.filter(buttons(held)).buttons, 0);
        }
        QVERIFY(!gate.isActive());

        // Released once, it is the host's again
        QVERIFY(!gate.handleButton(A_FLAG, true));
        QCOMPARE(gate.filter(buttons(A_FLAG)).buttons, A_FLAG);
        QVERIFY(!gate.handleButton(A_FLAG, false));
    }

    void buttonUpLost()
    {
        PadGate gate;
        gate.open(PadState());
        gate.close(buttons(A_FLAG));
        QVERIFY(!gate.handleButton(A_FLAG, true));
        QCOMPARE(gate.filter(buttons(A_FLAG)).buttons, A_FLAG);
    }

    void axesHeldAcrossMenu()
    {
        PadState state;
        state.lt = 255;
        state.lsY = -32767;
        state.rsX = 3000; // Drift

        PadGate gate;
        gate.open(state);
        QCOMPARE(int(gate.filter(state).lt), 0);
        QCOMPARE(int(gate.filter(state).rsX), 0);
        gate.close(state);

        PadState seen = gate.filter(state);
        QCOMPARE(int(seen.lt), 0);
        QCOMPARE(int(seen.lsY), 0);
        QCOMPARE(int(seen.rsX), 3000);

        // Not at rest yet
        state.lsY = -15000;
        QCOMPARE(int(gate.filter(state).lsY), 0);
        // At rest once, then free
        state.lsY = -500;
        gate.filter(state);
        state.lsY = -20000;
        QCOMPARE(int(gate.filter(state).lsY), -20000);
        QCOMPARE(int(gate.filter(state).lt), 0);
        state.lt = 0;
        gate.filter(state);
        QVERIFY(!gate.isActive());
        state.lt = 10;
        QCOMPARE(int(gate.filter(state).lt), 10);
    }

    void stickSteps()
    {
        PadGate gate;
        PadState state;
        gate.open(state);

        const auto at = [&](short x, short y) {
            state.lsX = x;
            state.lsY = y;
            return int(gate.handleStick(state));
        };
        QCOMPARE(at(0, 10000), int(Step::None));
        QCOMPARE(at(0, 25000), int(Step::Up));
        QCOMPARE(at(0, 32767), int(Step::None));
        QCOMPARE(at(0, 15000), int(Step::None));
        QCOMPARE(at(0, 25000), int(Step::None)); // Never went back far enough
        QCOMPARE(at(0, 5000), int(Step::None));
        QCOMPARE(at(0, -25000), int(Step::Down));
        QCOMPARE(at(0, 0), int(Step::None));
        QCOMPARE(at(30000, 1000), int(Step::Right));
        QCOMPARE(at(0, 0), int(Step::None));
        QCOMPARE(at(-32768, 0), int(Step::Left));

        // Pushed while opening
        gate.open(state);
        QCOMPARE(at(-32768, 0), int(Step::None));
    }

    void cursorMove()
    {
        CursorMove move;
        QVERIFY(!move.hdrModeReceived(1000)); // The one at the start of the stream

        move.switchRequested(2000);
        QVERIFY(move.hdrModeReceived(2300));
        QVERIFY(!move.hdrModeReceived(2400));

        // Two fast switches with two restarts
        move.switchRequested(3000);
        move.switchRequested(3100);
        QVERIFY(move.hdrModeReceived(3500));
        QVERIFY(move.hdrModeReceived(4100));
        QVERIFY(!move.hdrModeReceived(4200));

        // With one restart, a UAC prompt a little later must not move the mouse
        move.switchRequested(10000);
        move.switchRequested(10100);
        QVERIFY(move.hdrModeReceived(10500));
        QVERIFY(!move.hdrModeReceived(10500 + CursorMove::NEXT_SWITCH_MS + 1));

        // The first switch doesn't give the second one more time than it had
        move.switchRequested(20000);
        move.switchRequested(20000);
        QVERIFY(move.hdrModeReceived(20000 + CursorMove::TIMEOUT_MS - 100));
        QVERIFY(!move.hdrModeReceived(20000 + CursorMove::TIMEOUT_MS + 1));

        // The host never switched
        move.switchRequested(50000);
        QVERIFY(!move.hdrModeReceived(50000 + CursorMove::TIMEOUT_MS + 1));
        QVERIFY(!move.hdrModeReceived(50001));

        // The host does it itself
        move.switchRequested(80000);
        move.cancel();
        QVERIFY(!move.hdrModeReceived(80100));

        // The time wraps around
        move.switchRequested(0xFFFFFFF0u);
        QVERIFY(move.hdrModeReceived(0x10u));
    }

    void cursorMoveKeys()
    {
        for (int i = 0; i < 13; i++) {
            QSet<quint32> down;
            for (const HostKeyEvent& event : hostKeysDown(hostKeysForMonitor(i))) {
                QVERIFY(!CursorMove::isSwitchKey(event.keyCode, down) || event.keyCode == short(0x8070 + i));
                down.insert(quint16(event.keyCode));
            }
            QVERIFY(CursorMove::isSwitchKey(short(0x8070 + i), down));
        }

        // The keys on the right, with flags in the upper bits like in SdlInputHandler
        const QSet<quint32> right = { 0x80A1, 0x180A3, 0x180A5 };
        QVERIFY(CursorMove::isSwitchKey(0x70, right));
        QVERIFY(!CursorMove::isSwitchKey(0x6F, right));
        QVERIFY(!CursorMove::isSwitchKey(0x7D, right));

        // Held since the menu was open, so the host has none or only some of them
        QVERIFY(!CursorMove::isSwitchKey(0x70, { 0x8070 }));
        QVERIFY(!CursorMove::isSwitchKey(0x70, { 0x80A0, 0x80A2, 0x8070 }));
        QVERIFY(!CursorMove::isSwitchKey(0x70, { 0x80A0, 0x80A4, 0x8070 }));
        QVERIFY(!CursorMove::isSwitchKey(0x70, { 0x80A2, 0x80A4, 0x8070 }));
    }

    void mouseReleasedWhenFreed()
    {
        MouseGate gate;
        QVERIFY(gate.release().isEmpty());

        QVERIFY(!gate.handleButton(SDL_BUTTON_LEFT, true));
        gate.sent(SDL_BUTTON_LEFT, BUTTON_LEFT);
        QCOMPARE(gate.release(), QVector<int> { BUTTON_LEFT });

        // Only once, and the release of this PC neither reaches the host nor captures the mouse again
        QVERIFY(gate.release().isEmpty());
        QVERIFY(gate.handleButton(SDL_BUTTON_LEFT, false));

        // The next click is a normal one
        QVERIFY(!gate.handleButton(SDL_BUTTON_LEFT, true));
        QVERIFY(!gate.handleButton(SDL_BUTTON_LEFT, false));
    }

    void mouseReleasedBeforeFreed()
    {
        MouseGate gate;
        QVERIFY(!gate.handleButton(SDL_BUTTON_LEFT, true));
        gate.sent(SDL_BUTTON_LEFT, BUTTON_LEFT);
        QVERIFY(!gate.handleButton(SDL_BUTTON_LEFT, false));
        QVERIFY(gate.release().isEmpty());

        // A press that the host never got
        QVERIFY(!gate.handleButton(SDL_BUTTON_RIGHT, true));
        QVERIFY(gate.release().isEmpty());
        QVERIFY(!gate.handleButton(SDL_BUTTON_RIGHT, false));
    }

    // With swapped buttons, the host has the other one down
    void mouseButtonsSwapped()
    {
        MouseGate gate;
        gate.sent(SDL_BUTTON_LEFT, BUTTON_RIGHT);
        gate.sent(SDL_BUTTON_X1, BUTTON_X1);

        QVector<int> released = gate.release();
        std::sort(released.begin(), released.end());
        QVector<int> expected { BUTTON_RIGHT, BUTTON_X1 };
        std::sort(expected.begin(), expected.end());
        QCOMPARE(released, expected);

        QVERIFY(!gate.handleButton(SDL_BUTTON_RIGHT, false));
        QVERIFY(gate.handleButton(SDL_BUTTON_LEFT, false));
        QVERIFY(gate.handleButton(SDL_BUTTON_X1, false));
    }

    void mouseUpLost()
    {
        MouseGate gate;
        gate.sent(SDL_BUTTON_LEFT, BUTTON_LEFT);
        gate.release();
        QVERIFY(!gate.handleButton(SDL_BUTTON_LEFT, true));
        QVERIFY(!gate.handleButton(SDL_BUTTON_LEFT, false));
    }

    void fullScreenCapture_data()
    {
        QTest::addColumn<bool>("fullScreen");
        QTest::addColumn<bool>("gameMouse");
        QTest::addColumn<bool>("captured");
        QTest::addColumn<bool>("locked");
        QTest::addColumn<int>("expected");

        const auto row = [](const char* name, bool fullScreen, bool gameMouse, bool captured, bool locked,
                            FullScreenCapture expected) {
            QTest::newRow(name) << fullScreen << gameMouse << captured << locked << int(expected);
        };
        row("enter, game, free", true, true, false, false, FullScreenCapture::Capture);
        row("enter, desktop, free", true, false, false, false, FullScreenCapture::Capture);
        row("enter, desktop, free, locked", true, false, false, true, FullScreenCapture::Capture);
        row("enter, captured", true, true, true, false, FullScreenCapture::Keep);
        row("leave, game, captured", false, true, true, false, FullScreenCapture::Free);
        row("leave, game, captured, locked", false, true, true, true, FullScreenCapture::Free);
        row("leave, game, free", false, true, false, false, FullScreenCapture::Keep);
        row("leave, desktop, captured", false, false, true, false, FullScreenCapture::Keep);
        row("leave, desktop, free", false, false, false, false, FullScreenCapture::Keep);
        row("leave, desktop, captured, locked", false, false, true, true, FullScreenCapture::Unlock);
        row("leave, desktop, free, locked", false, false, false, true, FullScreenCapture::Unlock);
    }

    void fullScreenCapture()
    {
        QFETCH(bool, fullScreen);
        QFETCH(bool, gameMouse);
        QFETCH(bool, captured);
        QFETCH(bool, locked);
        QFETCH(int, expected);
        QCOMPARE(int(captureAfterFullScreenChange(fullScreen, gameMouse, captured, locked)), expected);
    }

    void touches()
    {
        TouchGate gate;
        QVERIFY(!gate.open());
        QVERIFY(gate.handleFinger(0, 1, Touch::Down));
        gate.close();
        QVERIFY(gate.handleFinger(0, 1, Touch::Move));
        QVERIFY(gate.handleFinger(0, 1, Touch::Up));

        QVERIFY(!gate.handleFinger(0, 0, Touch::Down));
        QVERIFY(!gate.handleFinger(0, 0, Touch::Move));
        QVERIFY(gate.open()); // The host must cancel it
        gate.close();
        QVERIFY(gate.handleFinger(0, 0, Touch::Move));
        QVERIFY(gate.handleFinger(0, 0, Touch::Up));
        QVERIFY(!gate.handleFinger(0, 0, Touch::Down));
        QVERIFY(!gate.handleFinger(0, 0, Touch::Up));
    }
};

QTEST_APPLESS_MAIN(TestStreamMenu)
#include "tst_streammenu.moc"
