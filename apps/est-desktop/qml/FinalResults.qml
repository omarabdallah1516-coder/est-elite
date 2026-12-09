import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Live final standings with eliminations, and the referee's decision after a shoot-off.
Item {
    id: view
    required property var competition

    readonly property var tied: competition.finalStandings.filter(f => f.tied)

    ColumnLayout {
        anchors.fill: parent
        spacing: 6

        Label {
            objectName: "finalStatusLabel"
            font.pixelSize: 18
            font.bold: true
            text: view.competition.finalStatus === "FINISHED" ? "Final finished"
                  : view.competition.finalStatus === "TIE_AT_ELIMINATION"
                    ? "Tie after shot " + view.competition.finalStageShot + ": shoot-off, then record the referee's decision"
                    : "Next elimination after shot " + view.competition.finalStageShot
            color: view.competition.finalStatus === "TIE_AT_ELIMINATION" ? "#b00020" : "#222"
        }

        GroupBox {
            title: "Referee decision after the shoot-off"
            Layout.fillWidth: true
            visible: view.competition.finalStatus === "TIE_AT_ELIMINATION"
            RowLayout {
                anchors.fill: parent
                Label { text: "Eliminated" }
                ComboBox {
                    id: loserBox
                    objectName: "finalLoserCombo"
                    Layout.preferredWidth: 220
                    model: view.tied
                    textRole: "name"
                    valueRole: "athleteId"
                }
                TextField { id: refField; objectName: "finalRefereeField"; placeholderText: "Referee"; Layout.preferredWidth: 140 }
                TextField { id: whyField; objectName: "finalReasonField"; placeholderText: "Shoot-off result"; Layout.fillWidth: true }
                Button {
                    objectName: "finalDecisionButton"
                    text: "Record"
                    enabled: loserBox.currentIndex >= 0 && refField.text.trim() !== "" && whyField.text.trim() !== ""
                    onClicked: if (view.competition.recordFinalDecision(loserBox.currentValue, refField.text, whyField.text)) {
                                   refField.text = ""; whyField.text = ""
                               }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Label { text: "Place"; Layout.preferredWidth: 60; font.bold: true }
            Label { text: "Athlete"; Layout.fillWidth: true; font.bold: true }
            Label { text: "Q rank"; Layout.preferredWidth: 70; font.bold: true }
            Label { text: "Shots"; Layout.preferredWidth: 60; font.bold: true }
            Label { text: "Last"; Layout.preferredWidth: 70; font.bold: true }
            Label { text: "Total"; Layout.preferredWidth: 90; font.bold: true }
            Label { text: "Out after"; Layout.preferredWidth: 80; font.bold: true }
            Label { text: "State"; Layout.preferredWidth: 110; font.bold: true }
        }
        ListView {
            objectName: "finalList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: view.competition.finalStandings
            delegate: Rectangle {
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 34
                color: modelData.tied ? "#fde2e4" : modelData.eliminatedAfter > 0 ? "#eeeeee" : index % 2 === 0 ? "#f7f7f7" : "white"
                RowLayout {
                    anchors.fill: parent
                    Label { Layout.preferredWidth: 60; text: modelData.place === undefined ? "" : modelData.place; font.bold: true; font.pixelSize: 18 }
                    Label { Layout.fillWidth: true; text: modelData.name; font.pixelSize: 18; elide: Text.ElideRight }
                    Label { Layout.preferredWidth: 70; text: modelData.qualificationRank }
                    Label { Layout.preferredWidth: 60; text: modelData.shots + (modelData.excess > 0 ? " (+" + modelData.excess + " not counted)" : "") }
                    Label { Layout.preferredWidth: 70; text: modelData.lastShot }
                    Label { Layout.preferredWidth: 90; text: modelData.total; font.bold: true; font.pixelSize: 18 }
                    Label { Layout.preferredWidth: 80; text: modelData.eliminatedAfter > 0 ? modelData.eliminatedAfter : "" }
                    Label { Layout.preferredWidth: 110; text: modelData.state }
                }
            }
        }
    }
}
