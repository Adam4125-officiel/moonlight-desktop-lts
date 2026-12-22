#include "apollohost.h"
#include "apollolaunch.h"

#include <QtTest>

using Access = ApolloHost::Access;

// Field order and values as written by Apollo's serverinfo()
static QString serverInfo(const QString& apolloFields)
{
    return "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
           "<root status_code=\"200\"><hostname>Test</hostname><appversion>7.1.431.-1</appversion>"
           "<GfeVersion>3.23.0.74</GfeVersion><uniqueid>00000000-0000-0000-0000-000000000000</uniqueid>"
           "<HttpsPort>47984</HttpsPort><ExternalPort>47989</ExternalPort>"
           "<MaxLumaPixelsHEVC>1869449984</MaxLumaPixelsHEVC><mac>00:00:00:00:00:00</mac>" + apolloFields +
           "<LocalIP>192.0.2.1</LocalIP><ServerCodecModeSupport>259</ServerCodecModeSupport>"
           "<PairStatus>1</PairStatus><currentgame>0</currentgame><state>SUNSHINE_SERVER_FREE</state></root>\n";
}

static const char* const ALL_FIELDS =
        "<ServerCommand>Sleep</ServerCommand><ServerCommand>Lock &amp; leave</ServerCommand>"
        "<Permission>119480064</Permission>" // 0x071F1F00, all permissions
        "<VirtualDisplayCapable>true</VirtualDisplayCapable>"
        "<VirtualDisplayDriverReady>true</VirtualDisplayDriverReady>";

static ApolloHost https(const QString& apolloFields)
{
    return ApolloHost::fromServerInfo(serverInfo(apolloFields), true);
}

static ApolloHost http(const QString& apolloFields)
{
    return ApolloHost::fromServerInfo(serverInfo(apolloFields), false);
}

class ApolloTest : public QObject
{
    Q_OBJECT

private slots:
    void apolloOverHttps()
    {
        const ApolloHost host = https(ALL_FIELDS);
        QVERIFY(host.isApollo);
        QVERIFY(host.isConfirmed);
        QCOMPARE(host.permissions, 0x071F1F00u);
        QVERIFY(host.virtualDisplayCapable);
        QVERIFY(host.virtualDisplayDriverReady);
        QCOMPARE(host.serverCommands, QStringList({"Sleep", "Lock & leave"}));
        QVERIFY(host.viewAccess() == Access::Allowed);
        QVERIFY(host.launchAccess() == Access::Allowed);
        QVERIFY(host.serverCommandAccess() == Access::Allowed);
        QVERIFY(host.keyboardAccess() == Access::Allowed);
        QVERIFY(host.clipboardReadAccess() == Access::Allowed);
        QVERIFY(host.clipboardSetAccess() == Access::Allowed);
    }

    void apolloDefaultPermissions()
    {
        // What a newly paired client gets: view and list
        const ApolloHost host = https("<Permission>50331648</Permission>");
        QVERIFY(host.viewAccess() == Access::Allowed);
        QVERIFY(host.launchAccess() == Access::Denied);
        QVERIFY(host.keyboardAccess() == Access::Denied);
        QVERIFY(host.serverCommandAccess() == Access::Denied);
        QVERIFY(host.clipboardReadAccess() == Access::Denied);
        QVERIFY(host.clipboardSetAccess() == Access::Denied);
        // A host that isn't on Windows
        QVERIFY(!host.virtualDisplayCapable);
        QVERIFY(!host.virtualDisplayDriverReady);
    }

    void displaySwitch()
    {
        // Most hosts don't have it
        const QString field = "<DisplaySwitchCapable>true</DisplaySwitchCapable>";
        QVERIFY(!https(ALL_FIELDS).displaySwitchCapable);
        QVERIFY(https(ALL_FIELDS + field).displaySwitchCapable);
        QVERIFY(!https(QString(ALL_FIELDS) + "<DisplaySwitchCapable>false</DisplaySwitchCapable>").displaySwitchCapable);
        QVERIFY(!http(ALL_FIELDS + field).displaySwitchCapable);
        QVERIFY(!https(field).displaySwitchCapable); // Not Apollo

        ApolloHost host = https(ALL_FIELDS);
        QVERIFY(host.update(https(ALL_FIELDS + field)));
        QVERIFY(host.displaySwitchCapable);
    }

    void singlePermissions()
    {
        // The host lets a client with only the launch permission view too
        ApolloHost host = https("<Permission>67108864</Permission>");
        QVERIFY(host.viewAccess() == Access::Allowed);
        QVERIFY(host.launchAccess() == Access::Allowed);

        host = https("<Permission>65536</Permission>");
        QVERIFY(host.clipboardSetAccess() == Access::Allowed);
        QVERIFY(host.clipboardReadAccess() == Access::Denied);

        host = https("<Permission>131072</Permission>");
        QVERIFY(host.clipboardSetAccess() == Access::Denied);
        QVERIFY(host.clipboardReadAccess() == Access::Allowed);

        host = https("<Permission>1048576</Permission>");
        QVERIFY(host.serverCommandAccess() == Access::Allowed);
        QVERIFY(host.viewAccess() == Access::Denied);
    }

    void zeroIsDeniedOnlyOverHttps()
    {
        const ApolloHost overHttps = https("<Permission>0</Permission>");
        QVERIFY(overHttps.isConfirmed);
        QVERIFY(overHttps.launchAccess() == Access::Denied);

        const ApolloHost overHttp = http("<Permission>0</Permission>");
        QVERIFY(overHttp.isApollo);
        QVERIFY(!overHttp.isConfirmed);
        QVERIFY(overHttp.viewAccess() == Access::Unknown);
        QVERIFY(overHttp.launchAccess() == Access::Unknown);
        QVERIFY(overHttp.serverCommandAccess() == Access::Unknown);
    }

    void httpFieldsAreNotTrusted()
    {
        const ApolloHost host = http(ALL_FIELDS);
        QVERIFY(host.isApollo);
        QVERIFY(!host.isConfirmed);
        QCOMPARE(host.permissions, 0u);
        QVERIFY(!host.virtualDisplayCapable);
        QVERIFY(!host.virtualDisplayDriverReady);
        QVERIFY(host.serverCommands.isEmpty());
    }

    void otherHosts()
    {
        QVERIFY(https("") == ApolloHost());
        QVERIFY(http("") == ApolloHost());
        QVERIFY(ApolloHost().launchAccess() == Access::Unknown);
        // The other fields don't make a host an Apollo host
        QVERIFY(https("<VirtualDisplayCapable>true</VirtualDisplayCapable>"
                      "<VirtualDisplayDriverReady>true</VirtualDisplayDriverReady>"
                      "<ServerCommand>Sleep</ServerCommand>") == ApolloHost());
    }

    void malformedPermission_data()
    {
        QTest::addColumn<QString>("value");
        for (const char* value : {"", " ", "-1", "+1", "abc", "0x1", "1.5", "4294967296", "99999999999999999999",
                                  "\u0661\u0662", "<a>1</a>"}) {
            QTest::newRow(value) << QString::fromUtf8(value);
        }
    }

    void malformedPermission()
    {
        QFETCH(QString, value);
        QVERIFY(https("<Permission>" + value + "</Permission><VirtualDisplayCapable>true</VirtualDisplayCapable>") == ApolloHost());
    }

    void largestPermission()
    {
        QCOMPARE(https("<Permission>4294967295</Permission>").permissions, 0xFFFFFFFFu);
    }

    void malformedXml()
    {
        const QString good = serverInfo(ALL_FIELDS);
        for (int length = 0; length < good.lastIndexOf("</root>"); length++) {
            QVERIFY(ApolloHost::fromServerInfo(good.left(length), true) == ApolloHost());
        }
        QVERIFY(ApolloHost::fromServerInfo("<other><Permission>1</Permission></other>", true) == ApolloHost());
        // Only direct children of the root count
        QVERIFY(https("<x><Permission>1</Permission></x>") == ApolloHost());
    }

    void booleans()
    {
        const QString permission = "<Permission>1</Permission>";
        for (const char* value : {"true", "1"}) {
            QVERIFY(https(permission + "<VirtualDisplayCapable>" + value + "</VirtualDisplayCapable>").virtualDisplayCapable);
        }
        for (const char* value : {"", "false", "0", "2", "yes"}) {
            QVERIFY(!https(permission + "<VirtualDisplayCapable>" + value + "</VirtualDisplayCapable>").virtualDisplayCapable);
        }
    }

    void serverCommandsKeepTheirIndex()
    {
        const ApolloHost host = https("<ServerCommand>A</ServerCommand><ServerCommand/>"
                                      "<ServerCommand>A</ServerCommand><ServerCommand>x<b>y</b></ServerCommand>"
                                      "<Permission>1048576</Permission><ServerCommand>B</ServerCommand>");
        QCOMPARE(host.serverCommands, QStringList({"A", "", "A", "x", "B"}));
    }

    void serverCommandsAreBounded()
    {
        QString fields = "<Permission>1048576</Permission>";
        for (int i = 0; i < 1000; i++) {
            fields += "<ServerCommand>" + QString::number(i) + "</ServerCommand>";
        }
        const ApolloHost host = https(fields);
        QCOMPARE(int(host.serverCommands.size()), ApolloHost::MAX_SERVER_COMMANDS);
        QCOMPARE(host.serverCommands.last(), QString("255"));

        const int max = ApolloHost::MAX_SERVER_COMMAND_LENGTH;
        QCOMPARE(https("<Permission>1</Permission><ServerCommand>" + QString(100000, 'x') + "</ServerCommand>").serverCommands.first(),
                 QString(max, 'x'));
        // Don't cut a surrogate pair in half
        QCOMPARE(https("<Permission>1</Permission><ServerCommand>" + QString(max - 1, 'x') +
                       QString::fromUtf8("\U0001F600") + "</ServerCommand>").serverCommands.first(),
                 QString(max - 1, 'x'));
    }

    void serverCommandsHaveNoControlCharacters()
    {
        QCOMPARE(https("<Permission>1</Permission><ServerCommand>a\nb&#x9;c&#x202E;d&#x2028;e&#x85;f</ServerCommand>").serverCommands.first(),
                 QString("a b c d e f"));
    }

    void httpKeepsWhatHttpsTold()
    {
        ApolloHost host;
        QVERIFY(host.update(http("<Permission>0</Permission>")));
        QVERIFY(host.isApollo && !host.isConfirmed);
        QVERIFY(host.update(https(ALL_FIELDS)));
        QVERIFY(!host.update(https(ALL_FIELDS)));

        QVERIFY(!host.update(http("<Permission>0</Permission>")));
        QVERIFY(host == https(ALL_FIELDS));
        QVERIFY(host.launchAccess() == Access::Allowed);

        // Permissions taken away on the host
        QVERIFY(host.update(https("<Permission>0</Permission>")));
        QVERIFY(host.launchAccess() == Access::Denied);
        QVERIFY(host.serverCommands.isEmpty());
    }

    void replacedByOtherHostSoftware()
    {
        ApolloHost host = https(ALL_FIELDS);
        QVERIFY(host.update(https("")));
        QVERIFY(host == ApolloHost());

        host = https(ALL_FIELDS);
        QVERIFY(host.update(http("")));
        QVERIFY(host == ApolloHost());

        // Nothing changes for a host that never was Apollo
        QVERIFY(!host.update(http("")));
        QVERIFY(!host.update(https("")));
    }

    void appUuid()
    {
        // The host compares it case-sensitively
        for (const char* uuid : {"8902CB19-674A-403D-A587-41B092E900BA", "8902cb19-674a-403d-a587-41b092e900ba"}) {
            QCOMPARE(ApolloHost::validateAppUuid(uuid), QString(uuid));
        }
        for (const char* uuid : {"", "8902CB19", "{902CB19-674A-403D-A587-41B092E900BA}", "8902CB19-674A-403D-A587-41B092E900B&",
                                 "8902CB19-674A-403D-A587-41B092E900BA&x=1", "8902CB190674A-403D-A587-41B092E900BA",
                                 "--------------------------------------"}) {
            QVERIFY(ApolloHost::validateAppUuid(uuid).isEmpty());
        }
    }

    // NvHTTP::startApp() appends queryParameters() to upstream's query, so empty means unchanged
    void launchQueryIsUnchangedForOtherHosts()
    {
        const QString uuid = "8902CB19-674A-403D-A587-41B092E900BA";
        const ApolloLaunch::Options options {true, 150};
        for (const ApolloHost& host : {ApolloHost(), https(""), http(""), http(ALL_FIELDS),
                                       https("<Permission>-1</Permission><VirtualDisplayCapable>true</VirtualDisplayCapable>")}) {
            QVERIFY(ApolloLaunch::queryParameters(host, options, uuid).isEmpty());
            QVERIFY(ApolloLaunch::queryParameters(host, {}, uuid).isEmpty());
            QVERIFY(ApolloLaunch::checkSupport(host, options) == ApolloLaunch::Support::NotApplicable);
        }
    }

    void launchQueryForApollo()
    {
        const QString uuid = "8902CB19-674A-403D-A587-41B092E900BA";
        const ApolloHost host = https(ALL_FIELDS);
        QCOMPARE(ApolloLaunch::queryParameters(host, {}, uuid),
                 "&virtualDisplay=0&scaleFactor=100&appuuid=" + uuid);
        QCOMPARE(ApolloLaunch::queryParameters(host, {true, 150}, uuid),
                 "&virtualDisplay=1&scaleFactor=150&appuuid=" + uuid);
        // The host may use a virtual display on its own
        QCOMPARE(ApolloLaunch::queryParameters(host, {false, 50}, uuid),
                 "&virtualDisplay=0&scaleFactor=50&appuuid=" + uuid);
        // No app list since the app was started
        QCOMPARE(ApolloLaunch::queryParameters(host, {}, QString()), QString("&virtualDisplay=0&scaleFactor=100"));
        QCOMPARE(ApolloLaunch::queryParameters(host, {}, "x&virtualDisplay=1"), QString("&virtualDisplay=0&scaleFactor=100"));
    }

    void launchOptionsTheHostCannotDo()
    {
        using ApolloLaunch::Support;
        const ApolloHost notCapable = https("<Permission>1</Permission><VirtualDisplayDriverReady>true</VirtualDisplayDriverReady>");
        const ApolloHost notReady = https("<Permission>1</Permission><VirtualDisplayCapable>true</VirtualDisplayCapable>"
                                          "<VirtualDisplayDriverReady>false</VirtualDisplayDriverReady>");
        for (const ApolloLaunch::Options& options : {ApolloLaunch::Options {true, 100}, ApolloLaunch::Options {false, 150}}) {
            QVERIFY(ApolloLaunch::checkSupport(notCapable, options) == Support::NotCapable);
            QVERIFY(ApolloLaunch::checkSupport(notReady, options) == Support::DriverNotReady);
            QVERIFY(ApolloLaunch::checkSupport(https(ALL_FIELDS), options) == Support::Available);
            QCOMPARE(ApolloLaunch::queryParameters(notCapable, options, QString()), QString("&virtualDisplay=0&scaleFactor=100"));
            QCOMPARE(ApolloLaunch::queryParameters(notReady, options, QString()), QString("&virtualDisplay=0&scaleFactor=100"));
        }
        // Nothing to warn about with the default settings
        QVERIFY(ApolloLaunch::checkSupport(notReady, {}) == Support::NotApplicable);
    }

    void scaleFactorRange()
    {
        for (int value : {20, 100, 133, 200}) {
            QCOMPARE(ApolloLaunch::validateScaleFactor(value), value);
        }
        for (int value : {-1, 0, 19, 201, 2147483647}) {
            QCOMPARE(ApolloLaunch::validateScaleFactor(value), 100);
            QCOMPARE(ApolloLaunch::queryParameters(https(ALL_FIELDS), {true, value}, QString()),
                     QString("&virtualDisplay=1&scaleFactor=100"));
        }
    }
};

QTEST_APPLESS_MAIN(ApolloTest)

#include "tst_apollo.moc"
