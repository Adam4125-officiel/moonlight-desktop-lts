import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.3

import AutoUpdateChecker 1.0
import SystemProperties 1.0

// Offers and installs an update of Moonlight Desktop LTS. All the work is in app/lts/updater/ltsupdater.cpp.
NavigableDialog {
    readonly property var updater: AutoUpdateChecker.updater
    readonly property string phase: updater.phase

    // A stream blocks the main thread, so nothing may be going on when it starts
    readonly property bool streaming: stackView.currentItem instanceof StreamSegue

    id: dialog
    title: phase === "failed" ? qsTr("Update failed") : qsTr("Update Moonlight Desktop LTS")

    // Escape is handled by the buttons, because it must not close the dialog while the installer starts
    closePolicy: Popup.NoAutoClose

    function focusFirstButton() {
        if (!opened) {
            return
        }

        var buttons = [updateButton, cancelButton, closeButton]
        for (var i = 0; i < buttons.length; i++) {
            if (buttons[i].visible) {
                buttons[i].forceActiveFocus(Qt.TabFocus)
                return
            }
        }

        // A hidden button would keep the focus and still react to keys
        progressBar.forceActiveFocus()
    }

    onOpened: focusFirstButton()

    // The focused button may just have disappeared, which would leave gamepad users stuck
    onPhaseChanged: Qt.callLater(focusFirstButton)

    onStreamingChanged: {
        updater.streaming = streaming
        if (streaming) {
            close()
        }
    }

    // Stops the download, or dismisses the error
    onClosed: updater.cancel()

    Connections {
        target: dialog.updater

        // Our files can't be replaced while we run
        function onInstallerStarted() {
            Qt.quit()
        }
    }

    component DialogButton: Button {
        flat: true

        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()
        Keys.onEscapePressed: dialog.close()
        Keys.onBackPressed: dialog.close()
        Keys.onRightPressed: nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocus)
        Keys.onLeftPressed: nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocus)
    }

    ColumnLayout {
        spacing: 10

        Label {
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            Layout.preferredWidth: 400

            text: {
                switch (dialog.phase) {
                case "downloading":
                    return qsTr("Downloading version %1...").arg(dialog.updater.newVersion)
                case "checking":
                    return qsTr("Checking the download...")
                case "starting":
                case "started":
                    return qsTr("Starting the installer. Windows asks for administrator rights, then Moonlight closes.")
                case "failed":
                    return dialog.updater.message
                default:
                    return qsTr("Installed version: %1").arg(dialog.updater.installedVersion) + "\n" +
                           qsTr("New version: %1").arg(dialog.updater.newVersion) + "\n\n" +
                           (dialog.updater.restarts ?
                                qsTr("Moonlight closes to install the update, and opens again when the installer has finished.") :
                                qsTr("Moonlight closes to install the update. Open it again when the installer has finished."))
                }
            }
        }

        ProgressBar {
            id: progressBar
            visible: dialog.phase !== "available" && dialog.phase !== "failed"
            indeterminate: dialog.phase !== "downloading"
            value: dialog.updater.progress
            Layout.fillWidth: true
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight

            DialogButton {
                visible: SystemProperties.hasBrowser && closeButton.visible
                text: qsTr("Release notes")
                onClicked: Qt.openUrlExternally(dialog.updater.releasePage)
            }

            DialogButton {
                id: closeButton
                visible: dialog.phase === "available" || dialog.phase === "failed"
                text: dialog.phase === "failed" ? qsTr("Close") : qsTr("Not now")
                onClicked: dialog.close()
            }

            DialogButton {
                id: updateButton
                visible: closeButton.visible
                text: dialog.phase === "failed" ? qsTr("Try again") : qsTr("Update")
                onClicked: dialog.updater.install()
            }

            DialogButton {
                id: cancelButton
                visible: dialog.phase === "downloading"
                text: qsTr("Cancel")
                onClicked: dialog.close()
            }
        }
    }
}
