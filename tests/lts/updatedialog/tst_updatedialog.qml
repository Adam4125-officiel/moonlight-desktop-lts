import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Window 2.15
import QtTest 1.15

import AutoUpdateChecker 1.0
import "../../../app/gui"

Item {
    id: root
    width: 800
    height: 600

    readonly property var updater: AutoUpdateChecker.updater

    // The dialogs of the app expect these two ids in main.qml
    Item {
        id: toolBar
    }

    StackView {
        id: stackView
        anchors.fill: parent
        initialItem: Item {}
    }

    LtsUpdateDialog {
        id: dialog
    }

    TestCase {
        name: "LtsUpdateDialog"
        when: windowShown

        function focusedText() {
            var item = root.Window.activeFocusItem
            return item ? item.text : undefined
        }

        // All visible text, to see what the user sees
        function visibleText(item) {
            var text = item.visible && typeof item.text === "string" ? item.text + "\n" : ""
            for (var i = 0; item.visible && i < item.children.length; i++) {
                text += visibleText(item.children[i])
            }
            return text
        }

        function dialogText() {
            return visibleText(dialog.contentItem)
        }

        function init() {
            updater.phase = "available"
            updater.message = ""
            updater.installs = 0
            dialog.open()
            tryCompare(dialog, "opened", true)
        }

        function cleanup() {
            updater.phase = "available"
            dialog.close()
            tryCompare(dialog, "visible", false)
        }

        function test_offer() {
            verify(dialogText().indexOf("Installed version: 1.0.0-rc.1") >= 0)
            verify(dialogText().indexOf("New version: 1.0.0-rc.2") >= 0)
            verify(dialogText().indexOf("Release notes") >= 0)
            compare(focusedText(), "Update")
            compare(updater.installs, 0)

            // Every button can be reached
            keyClick(Qt.Key_Left)
            compare(focusedText(), "Not now")
            keyClick(Qt.Key_Left)
            compare(focusedText(), "Release notes")
            keyClick(Qt.Key_Tab)
            compare(focusedText(), "Not now")
            keyClick(Qt.Key_Return)
            tryCompare(dialog, "visible", false)
            compare(updater.installs, 0)
            compare(updater.phase, "available")
        }

        // It says so if the user has to open Moonlight by hand
        function test_restart() {
            verify(dialogText().indexOf("Open it again") >= 0)
            updater.restarts = true
            compare(dialogText().indexOf("Open it again"), -1)
            verify(dialogText().indexOf("opens again") >= 0)
            updater.restarts = false
        }

        function test_escapeCloses() {
            keyClick(Qt.Key_Escape)
            tryCompare(dialog, "visible", false)
            compare(updater.installs, 0)
        }

        function test_install() {
            keyClick(Qt.Key_Return)
            compare(updater.installs, 1)
            tryVerify(function() { return focusedText() === "Cancel" })
            verify(dialogText().indexOf("Downloading version 1.0.0-rc.2") >= 0)
            compare(dialogText().indexOf("Not now"), -1, dialogText())

            // From here on nothing can be cancelled
            var phases = ["checking", "starting", "started"]
            for (var i = 0; i < phases.length; i++) {
                updater.phase = phases[i]
                wait(50)
                keyClick(Qt.Key_Return)
                keyClick(Qt.Key_Escape)
                wait(50)
                verify(dialog.opened, phases[i] + " " + dialogText())
                compare(updater.phase, phases[i])
                compare(dialogText().indexOf("Cancel"), -1)
            }
            compare(updater.installs, 1)
        }

        function test_cancelDownload_data() {
            return [{ tag: "button", key: Qt.Key_Return }, { tag: "escape", key: Qt.Key_Escape }]
        }

        function test_cancelDownload(data) {
            keyClick(Qt.Key_Return)
            tryVerify(function() { return focusedText() === "Cancel" })
            keyClick(data.key)
            tryCompare(dialog, "visible", false)
            compare(updater.phase, "available")
        }

        function test_failure() {
            keyClick(Qt.Key_Return)
            updater.message = "It <b>failed</b>"
            updater.phase = "failed"

            // Plain text, and the focus is on a button that exists
            verify(dialogText().indexOf("It <b>failed</b>") >= 0)
            tryVerify(function() { return focusedText() === "Try again" })
            keyClick(Qt.Key_Return)
            compare(updater.installs, 2)
            updater.phase = "failed"
            tryVerify(function() { return focusedText() === "Try again" })
            keyClick(Qt.Key_Left)
            compare(focusedText(), "Close")
            keyClick(Qt.Key_Return)
            tryCompare(dialog, "visible", false)
            compare(updater.phase, "available")
        }

        function test_streamStopsDownload() {
            keyClick(Qt.Key_Return)
            compare(updater.phase, "downloading")

            // Popped again before the transition ends, which would start the stream
            stackView.push(streamSegue)
            compare(updater.streaming, true)
            compare(updater.phase, "available")
            tryCompare(dialog, "visible", false)
            stackView.pop(null, StackView.Immediate)
            compare(updater.streaming, false)
            dialog.open()
        }
    }

    Component {
        id: streamSegue

        StreamSegue {
            appName: "Test"
        }
    }
}
