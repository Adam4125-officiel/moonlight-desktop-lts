import QtQuick 2.15
import QtQuick.Controls 2.15

import AutoUpdateChecker 1.0

// The "Updates" group in the settings. All the work is in app/lts/updater/ltsupdater.cpp.
GroupBox {
    readonly property var updater: AutoUpdateChecker.updater
    readonly property string checkState: updater.checkState

    // The user wants to see the update that was found
    signal showUpdate

    id: group
    padding: 12
    title: "<font color=\"skyblue\">" + qsTr("Updates") + "</font>"
    font.pointSize: 12

    Column {
        anchors.fill: parent
        spacing: 5

        Label {
            width: parent.width
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.pointSize: 12

            text: {
                var text
                switch (group.checkState) {
                case "checking":
                    return qsTr("Checking for updates...")
                case "available":
                    return qsTr("Version %1 is available.").arg(group.updater.newVersion)
                case "upToDate":
                    text = qsTr("Moonlight is up to date.")
                    break
                case "failed":
                    text = qsTr("The check failed. Check your Internet connection and try again.")
                    break
                case "rateLimited":
                    text = qsTr("GitHub got too many requests from your network. Try again later.")
                    break
                default:
                    text = qsTr("Installed version: %1").arg(group.updater.installedVersion)
                }
                if (group.updater.checkedTooSoon) {
                    text += "\n" + qsTr("The last check was a moment ago. You can check again in a minute.")
                }
                return text
            }
        }

        // Never disabled during a check: it would lose the focus, and gamepad users would be stuck
        Button {
            text: group.checkState === "available" ? qsTr("Show update") : qsTr("Check for updates")
            enabled: !group.updater.streaming

            onClicked: {
                if (group.checkState === "available") {
                    group.showUpdate()
                } else {
                    group.updater.checkNow()
                }
            }

            // Buttons only react to the space bar, which is also what gamepads send here
            Keys.onReturnPressed: clicked()
            Keys.onEnterPressed: clicked()
        }
    }
}
