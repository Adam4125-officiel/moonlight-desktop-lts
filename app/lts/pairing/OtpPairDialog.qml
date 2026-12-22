import QtQuick 2.9
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.3

// Pairing with Apollo's one-time PIN: the host shows the PIN, the user types it here with the passphrase
// chosen on the host. The dialog stays open on failure, because the host keeps the PIN after a wrong attempt.
NavigableDialog {
    id: dialog

    property var computerModel
    property string pcUuid
    property string pcName
    property string errorText
    property bool pairingInProgress: false
    property bool newSession: true

    // don't allow edits to the rest of the window while open
    closePolicy: Popup.CloseOnEscape

    function openFor(uuid, name) {
        pcUuid = uuid
        pcName = name
        newSession = true
        open()
    }

    function startPairing() {
        if (pairingInProgress) {
            return
        }

        errorText = ""
        pairingInProgress = true
        cancelButton.forceActiveFocus(Qt.TabFocus)

        // Returns a message if the input is invalid. Otherwise pairingComplete() follows.
        var inputError = computerModel.pairComputerWithOtp(pcUuid, pinField.text, passphraseField.text, newSession)
        if (inputError) {
            pairingComplete(inputError)
        }
        else {
            newSession = false
        }
    }

    function pairingComplete(error) {
        pairingInProgress = false

        if (error === undefined) {
            close()
        }
        else {
            errorText = error
            pinField.forceActiveFocus()
            pinField.selectAll()
        }
    }

    onOpened: {
        // Force keyboard focus on the textbox so keyboard navigation works
        pinField.forceActiveFocus()
    }

    onClosed: {
        // A running attempt ends by itself within seconds. Its result is ignored then, as for normal pairing.
        pairingInProgress = false
        errorText = ""
        pinField.clear()
        passphraseField.clear()
    }

    ColumnLayout {
        spacing: 10

        Label {
            text: qsTr("Pair with %1 using a one-time PIN").arg(dialog.pcName)
            font.bold: true
            wrapMode: Text.Wrap
            Layout.maximumWidth: 400
        }

        Label {
            text: qsTr("This works only with Apollo hosts. In the Apollo web UI, open the PIN page, choose OTP Pairing, enter a passphrase and generate a PIN. Then enter that PIN and the same passphrase here within 3 minutes.")
            wrapMode: Text.Wrap
            Layout.maximumWidth: 400
        }

        TextField {
            id: pinField
            placeholderText: qsTr("PIN shown by the host")
            inputMethodHints: Qt.ImhDigitsOnly | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
            readOnly: dialog.pairingInProgress
            selectByMouse: true
            focus: true
            Layout.fillWidth: true

            // Gamepads send arrow keys, not Tab
            KeyNavigation.down: passphraseField
            Keys.onReturnPressed: passphraseField.forceActiveFocus(Qt.TabFocus)
            Keys.onEnterPressed: passphraseField.forceActiveFocus(Qt.TabFocus)
        }

        TextField {
            id: passphraseField
            placeholderText: qsTr("Passphrase entered on the host")
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            readOnly: dialog.pairingInProgress
            selectByMouse: true
            Layout.fillWidth: true

            KeyNavigation.up: pinField
            KeyNavigation.down: pairButton
            Keys.onReturnPressed: dialog.startPairing()
            Keys.onEnterPressed: dialog.startPairing()
        }

        RowLayout {
            visible: dialog.pairingInProgress
            spacing: 10

            BusyIndicator {
                running: visible
            }

            Label {
                text: qsTr("Pairing…")
            }
        }

        Label {
            text: dialog.errorText
            visible: text !== ""
            wrapMode: Text.Wrap
            Layout.maximumWidth: 400
        }
    }

    footer: DialogButtonBox {
        Button {
            id: pairButton
            text: qsTr("Pair")
            flat: true
            enabled: !dialog.pairingInProgress
            // Not AcceptRole, which would close the dialog
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: dialog.startPairing()

            KeyNavigation.up: passphraseField
            Keys.onReturnPressed: clicked()
            Keys.onEnterPressed: clicked()
            Keys.onRightPressed: cancelButton.forceActiveFocus(Qt.TabFocus)
            Keys.onLeftPressed: cancelButton.forceActiveFocus(Qt.TabFocus)
        }

        Button {
            id: cancelButton
            text: qsTr("Cancel")
            flat: true
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole

            KeyNavigation.up: passphraseField
            Keys.onReturnPressed: clicked()
            Keys.onEnterPressed: clicked()
            Keys.onRightPressed: if (pairButton.enabled) pairButton.forceActiveFocus(Qt.TabFocus)
            Keys.onLeftPressed: if (pairButton.enabled) pairButton.forceActiveFocus(Qt.TabFocus)
        }
    }
}
