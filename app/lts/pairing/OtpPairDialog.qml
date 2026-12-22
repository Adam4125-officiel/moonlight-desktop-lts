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
    // An attempt keeps running when the dialog is closed, so remember which PC a result belongs to
    property bool resultPending: false
    property string pendingUuid
    readonly property bool pairingInProgress: resultPending && pendingUuid === pcUuid
    property bool active: false
    property bool newSession: true

    // don't allow edits to the rest of the window while open
    closePolicy: Popup.CloseOnEscape

    function openFor(uuid, name) {
        pcUuid = uuid
        pcName = name
        newSession = true
        active = true
        open()
    }

    // For when no result will follow: another pairing replaced the attempt, or the PC was deleted
    function forgetResult() {
        resultPending = false
    }

    function startPairing() {
        if (pairingInProgress) {
            return
        }

        // Returns a message if the input is invalid. Otherwise pairingComplete() follows, but not during this call.
        var inputError = computerModel.pairComputerWithOtp(pcUuid, pinField.text, passphraseField.text, newSession)
        if (inputError) {
            showError(inputError)
            return
        }

        errorText = ""
        newSession = false
        pendingUuid = pcUuid
        resultPending = true
        cancelKeyGuard.restart()
        cancelButton.forceActiveFocus(Qt.TabFocus)
    }

    function showError(error) {
        errorText = error
        pinField.forceActiveFocus()
        pinField.selectAll()
    }

    // Returns false if the dialog no longer shows this attempt. The caller must then show the error.
    function pairingComplete(error) {
        var shown = active && pairingInProgress
        resultPending = false
        if (!shown) {
            return false
        }

        if (error === undefined) {
            close()
        }
        else {
            showError(error)
        }
        return true
    }

    // Focus moves to Cancel when pairing starts, so a second press of the key that started it must not cancel
    function cancelByKey(event) {
        if (!event.isAutoRepeat && !cancelKeyGuard.running) {
            cancelButton.clicked()
        }
    }

    Timer {
        id: cancelKeyGuard
        interval: 1000
    }

    onOpened: {
        // Force keyboard focus on a control so keyboard navigation works. The last attempt for this PC may still run.
        if (pairingInProgress) {
            cancelButton.forceActiveFocus(Qt.TabFocus)
        }
        else {
            pinField.forceActiveFocus()
        }
    }

    onAboutToHide: {
        active = false
    }

    onClosed: {
        errorText = ""
        pinField.clear()
        passphraseField.clear()
    }

    ColumnLayout {
        spacing: 10

        Label {
            text: qsTr("Pair with %1 using a one-time PIN").arg(dialog.pcName)
            textFormat: Text.PlainText // The name comes from the host
            font.bold: true
            wrapMode: Text.Wrap
            Layout.maximumWidth: 400
        }

        Label {
            text: qsTr("This works only with Apollo hosts. In the Apollo web UI, open the PIN page, choose OTP Pairing, enter a passphrase and generate a PIN. Then enter that PIN and the same passphrase here within 3 minutes. Use a long, random passphrase, because someone who intercepts the pairing could guess a short one.")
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
            Keys.onReturnPressed: function(event) { if (!event.isAutoRepeat) passphraseField.forceActiveFocus(Qt.TabFocus) }
            Keys.onEnterPressed: function(event) { if (!event.isAutoRepeat) passphraseField.forceActiveFocus(Qt.TabFocus) }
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
            Keys.onReturnPressed: function(event) { if (!event.isAutoRepeat) dialog.startPairing() }
            Keys.onEnterPressed: function(event) { if (!event.isAutoRepeat) dialog.startPairing() }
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
            textFormat: Text.PlainText // Can contain text from the host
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
            Keys.onReturnPressed: function(event) { if (!event.isAutoRepeat) clicked() }
            Keys.onEnterPressed: function(event) { if (!event.isAutoRepeat) clicked() }
            Keys.onRightPressed: cancelButton.forceActiveFocus(Qt.TabFocus)
            Keys.onLeftPressed: cancelButton.forceActiveFocus(Qt.TabFocus)
        }

        Button {
            id: cancelButton
            text: qsTr("Cancel")
            flat: true
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole

            KeyNavigation.up: passphraseField
            Keys.onReturnPressed: function(event) { dialog.cancelByKey(event) }
            Keys.onEnterPressed: function(event) { dialog.cancelByKey(event) }
            Keys.onSpacePressed: function(event) { dialog.cancelByKey(event) }
            Keys.onRightPressed: if (pairButton.enabled) pairButton.forceActiveFocus(Qt.TabFocus)
            Keys.onLeftPressed: if (pairButton.enabled) pairButton.forceActiveFocus(Qt.TabFocus)
        }
    }
}
