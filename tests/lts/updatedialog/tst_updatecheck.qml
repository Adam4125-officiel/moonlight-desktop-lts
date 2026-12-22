import QtQuick 2.15
import QtQuick.Window 2.15
import QtTest 1.15

import AutoUpdateChecker 1.0
import "../../../app/gui"

Item {
    id: root
    width: 400
    height: 300

    readonly property var updater: AutoUpdateChecker.updater

    LtsUpdateCheck {
        id: group
        width: parent.width
    }

    SignalSpy {
        id: showUpdate
        target: group
        signalName: "showUpdate"
    }

    TestCase {
        name: "LtsUpdateCheck"
        when: windowShown

        function find(item, matches) {
            for (var i = 0; i < item.children.length; i++) {
                var found = matches(item.children[i]) ? item.children[i] : find(item.children[i], matches)
                if (found) {
                    return found
                }
            }
            return null
        }

        function status() {
            return find(group.contentItem, function(item) { return item.textFormat !== undefined }).text
        }

        function button() {
            return find(group.contentItem, function(item) { return item.checkable !== undefined })
        }

        function init() {
            updater.checkState = ""
            updater.checkedTooSoon = false
            updater.streaming = false
            updater.checks = 0
            showUpdate.clear()
            button().forceActiveFocus(Qt.TabFocus)
        }

        function test_states_data() {
            return [
                { tag: "nothing yet", state: "", text: "Installed version: 1.0.0-rc.1", soon: true },
                { tag: "checking", state: "checking", text: "Checking for updates...", soon: false },
                { tag: "up to date", state: "upToDate", text: "up to date", soon: true },
                { tag: "failed", state: "failed", text: "check failed", soon: true },
                { tag: "rate limit", state: "rateLimited", text: "Try again later", soon: true },
                { tag: "available", state: "available", text: "Version 1.0.0-rc.2 is available", soon: false }
            ]
        }

        function test_states(data) {
            updater.checkState = data.state
            verify(status().indexOf(data.text) >= 0, status())
            compare(status().indexOf("again in a minute"), -1)
            updater.checkedTooSoon = true
            compare(status().indexOf("again in a minute") >= 0, data.soon)

            // The focus never gets lost
            verify(button().activeFocus && button().enabled)
        }

        function test_check_data() {
            // A gamepad sends the space bar on this page
            return [{ tag: "space", key: Qt.Key_Space }, { tag: "return", key: Qt.Key_Return }, { tag: "enter", key: Qt.Key_Enter }]
        }

        function test_check(data) {
            compare(button().text, "Check for updates")
            keyClick(data.key)
            compare(updater.checks, 1)
            compare(showUpdate.count, 0)

            updater.checkState = "available"
            compare(button().text, "Show update")
            keyClick(data.key)
            compare(updater.checks, 1)
            compare(showUpdate.count, 1)
        }

        function test_notDuringStream() {
            updater.streaming = true
            verify(!button().enabled)
            mouseClick(button())
            compare(updater.checks, 0)
        }
    }
}
