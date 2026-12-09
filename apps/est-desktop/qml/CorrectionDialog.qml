import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Referee decision on one shot. Every decision is stored as a new correction with the
// referee's name and reason; the shot record itself never changes.
Dialog {
    id: dialog
    objectName: "correctionDialog"
    required property var controller
    property int row: -1
    property var history: []

    title: "Referee decision"
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 460
    standardButtons: Dialog.Cancel

    function openFor(r) {
        row = r
        history = controller.correctionHistory(r)
        refereeField.text = ""
        reasonField.text = ""
        actionBox.currentIndex = 0
        errorText.text = ""
        open()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 8
        RowLayout {
            Label { text: "Decision" }
            ComboBox {
                id: actionBox
                objectName: "correctionActionCombo"
                Layout.fillWidth: true
                textRole: "label"
                valueRole: "action"
                model: [
                    { action: "ACCEPT", label: "Accept at the measured position" },
                    { action: "RESCORE", label: "Rescore at a position measured by the referee" },
                    { action: "INVALID", label: "Shot does not count" }
                ]
            }
        }
        RowLayout {
            visible: actionBox.currentValue === "RESCORE"
            Label { text: "x (mm)" }
            TextField { id: xField; objectName: "correctionX"; text: "0"; Layout.preferredWidth: 80
                        validator: DoubleValidator { bottom: -200; top: 200 } }
            Label { text: "y (mm)" }
            TextField { id: yField; objectName: "correctionY"; text: "0"; Layout.preferredWidth: 80
                        validator: DoubleValidator { bottom: -200; top: 200 } }
        }
        TextField { id: refereeField; objectName: "refereeField"; placeholderText: "Referee"; Layout.fillWidth: true }
        TextField { id: reasonField; objectName: "reasonField"; placeholderText: "Reason"; Layout.fillWidth: true }
        Label { id: errorText; color: "#721c24"; visible: text !== ""; wrapMode: Text.Wrap; Layout.fillWidth: true }
        Button {
            objectName: "applyCorrectionButton"
            text: "Record decision"
            Layout.fillWidth: true
            enabled: refereeField.text.trim() !== "" && reasonField.text.trim() !== ""
            onClicked: {
                if (dialog.controller.correctShot(dialog.row, actionBox.currentValue,
                                                  Number(xField.text.replace(",", ".")), Number(yField.text.replace(",", ".")),
                                                  refereeField.text, reasonField.text)) {
                    dialog.close()
                } else {
                    errorText.text = dialog.controller.lastError
                }
            }
        }
        Label { text: "History"; font.bold: true; visible: dialog.history.length > 0 }
        Repeater {
            model: dialog.history
            delegate: Label {
                required property var modelData
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: modelData.at + " · " + modelData.referee + " · " + modelData.status
                      + " " + modelData.score + " · " + modelData.reason
            }
        }
    }
}
