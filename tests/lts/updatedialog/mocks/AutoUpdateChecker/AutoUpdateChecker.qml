pragma Singleton
import QtQuick 2.15

// The part of LtsUpdater that the dialog and the settings use
QtObject {
    property QtObject updater: QtObject {
        property string phase: ""
        property string message: ""
        property string installedVersion: "1.0.0-rc.1"
        property string newVersion: "1.0.0-rc.2"
        property url releasePage: "https://github.com/Adam4125-officiel/moonlight-desktop-lts/releases/tag/v1.0.0-rc.2"
        property real progress: 0
        property bool streaming: false
        property int installs: 0
        property bool restarts: false
        property string checkState: ""
        property bool checkedTooSoon: false
        property int checks: 0

        signal installerStarted()

        onStreamingChanged: {
            if (streaming) {
                cancel()
            }
        }

        function checkNow() {
            checks++
        }

        function install() {
            installs++
            phase = "downloading"
        }

        function cancel() {
            if (phase !== "starting" && phase !== "started") {
                phase = "available"
            }
        }
    }
}
