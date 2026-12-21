import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.3

import SpeedTest 1.0
import StreamingPreferences 1.0

// Measures how much of a stream gets from the host to this device (Apollo's built-in speed test).
NavigableDialog {
    id: dialog

    property var computerModel
    property int computerIndex: -1
    property string pcName: ""

    property int recommendedKbps: 0
    property string summary: ""
    property string status: ""
    property bool done: false

    title: qsTr("Speed test: %1").arg(pcName)
    closePolicy: Popup.CloseOnEscape
    modal: true

    function formatMbps(kbps) {
        return (kbps / 1000).toLocaleString(Qt.locale(), 'f', kbps % 1000 === 0 ? 0 : 1)
    }

    function clearResults() {
        results.clear()
        recommendedKbps = 0
        summary = ""
        status = ""
        done = false
    }

    SpeedTest {
        id: speedTest

        onStepStarted: function(bitrateKbps) {
            dialog.status = qsTr("Testing %1 Mbps…").arg(dialog.formatMbps(bitrateKbps))
        }
        onStepFinished: function(bitrateKbps, receivedKbps, lossPercent, jitterMs) {
            results.append({
                "line": qsTr("%1 Mbps → %2 Mbps received, %3% lost, %4 ms jitter")
                            .arg(dialog.formatMbps(bitrateKbps))
                            .arg(dialog.formatMbps(Math.round(receivedKbps)))
                            .arg(lossPercent.toLocaleString(Qt.locale(), 'f', 1))
                            .arg(jitterMs.toLocaleString(Qt.locale(), 'f', 1)),
                "bad": lossPercent > 1.0
            })
        }
        onFinished: function(rttMs, recommendedKbps) {
            dialog.status = ""
            dialog.done = true
            dialog.recommendedKbps = recommendedKbps
            if (recommendedKbps > 0) {
                dialog.summary = qsTr("Round trip: %1 ms · Recommended bitrate: %2 Mbps")
                                    .arg(rttMs).arg(dialog.formatMbps(recommendedKbps))
            }
            else {
                dialog.summary = qsTr("Round trip: %1 ms · This connection loses too much even at 5 Mbps: streaming will stutter.")
                                    .arg(rttMs)
            }
        }
        onFailed: function(message) {
            dialog.status = message
            dialog.done = true
        }
    }

    ListModel {
        id: results
    }

    onAboutToShow: clearResults()
    onClosed: speedTest.cancel()

    ColumnLayout {
        spacing: 10

        Label {
            Layout.maximumWidth: 520
            wrapMode: Text.Wrap
            text: qsTr("Measures how much of a stream gets from %1 to this device, at 5 to 80 Mbps. It takes up to 25 seconds. Don't run it while streaming.").arg(dialog.pcName)
        }

        Repeater {
            model: results
            Label {
                Layout.maximumWidth: 520
                wrapMode: Text.Wrap
                text: model.line
                // Only lossy rows get a colour; the others keep the theme's text colour.
                // (palette needs QtQuick.Controls 2.3, which the Qt 5.15 build doesn't import.)
                Component.onCompleted: {
                    if (model.bad) {
                        color = "#e57373"
                    }
                }
            }
        }

        RowLayout {
            visible: speedTest.running
            BusyIndicator {
                running: speedTest.running
                Layout.preferredWidth: 32
                Layout.preferredHeight: 32
            }
            Label {
                text: dialog.status
            }
        }

        Label {
            visible: !speedTest.running && dialog.status !== ""
            Layout.maximumWidth: 520
            wrapMode: Text.Wrap
            text: dialog.status
            color: "#e57373"
        }

        Label {
            visible: dialog.summary !== ""
            Layout.maximumWidth: 520
            wrapMode: Text.Wrap
            font.bold: true
            text: dialog.summary
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 10

            Button {
                text: dialog.done ? qsTr("Test again") : qsTr("Start")
                visible: !speedTest.running
                onClicked: {
                    dialog.clearResults()
                    speedTest.start(dialog.computerModel, dialog.computerIndex)
                }
            }
            Button {
                visible: dialog.done && dialog.recommendedKbps > 0
                text: qsTr("Use %1 Mbps").arg(dialog.formatMbps(dialog.recommendedKbps))
                onClicked: {
                    // Like setting the bitrate by hand in Settings: stop adjusting it automatically.
                    StreamingPreferences.autoAdjustBitrate = false
                    StreamingPreferences.bitrateKbps = dialog.recommendedKbps
                    StreamingPreferences.save()
                    dialog.close()
                }
            }
            Button {
                text: speedTest.running ? qsTr("Cancel") : qsTr("Close")
                onClicked: {
                    if (speedTest.running) {
                        speedTest.cancel()
                        dialog.status = qsTr("Cancelled.")
                        dialog.done = true
                    }
                    else {
                        dialog.close()
                    }
                }
            }
        }
    }
}
