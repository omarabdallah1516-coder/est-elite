import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Terms.js" as Terms

// Live qualification results of the selected competition, updated with every stored or
// corrected shot.
Item {
    id: page
    required property var competition
    readonly property string stage: stageTabs.currentIndex === 0 ? "QUALIFICATION" : "FINAL"

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 6

        Label {
            text: page.competition.currentId > 0 ? page.competition.currentName
                                                 : qsTr("No competition selected")
            font.pixelSize: 24
            font.bold: true
        }
        RowLayout {
            visible: page.competition.currentId > 0
            Label { text: stageTabs.currentIndex === 0 ? qsTr("Export qualification") : qsTr("Export final") }
            Button { objectName: "resultsPdfButton"; text: "PDF"; onClicked: page.competition.exportResults(page.stage, "PDF") }
            Button { objectName: "resultsXlsxButton"; text: "Excel"; onClicked: page.competition.exportResults(page.stage, "XLSX") }
            Button { objectName: "resultsCsvButton"; text: "CSV"; onClicked: page.competition.exportResults(page.stage, "CSV") }
            Button {
                text: qsTr("Open folder")
                visible: page.competition.lastExport !== ""
                onClicked: Qt.openUrlExternally(page.competition.reportsFolderUrl)
            }
            Label {
                objectName: "resultsExportLabel"
                Layout.fillWidth: true
                text: page.competition.lastExport !== "" ? qsTr("Saved: %1").arg(page.competition.lastExport)
                      : page.competition.lastError
                color: page.competition.lastExport !== "" ? "#2a6a2a" : "#721c24"
                elide: Text.ElideMiddle
            }
        }
        TabBar {
            id: stageTabs
            objectName: "resultsStageTabs"
            TabButton { text: qsTr("Qualification"); width: implicitWidth }
            TabButton { objectName: "finalResultsTab"; text: qsTr("Final"); enabled: page.competition.hasFinal; width: implicitWidth }
        }
        Rectangle {
            Layout.fillWidth: true
            visible: page.competition.currentDataSource === "SIMULATION"
            color: "#ff9800"
            implicitHeight: 26
            Label { anchors.centerIn: parent; text: qsTr("SIMULATION — not real results"); font.bold: true }
        }
        Rectangle {
            Layout.fillWidth: true
            visible: page.competition.currentId > 0 && !page.competition.currentVerified
            color: "#fff3cd"
            implicitHeight: 24
            Label {
                anchors.centerIn: parent
                text: qsTr("Rule set not yet verified against the current ISSF edition — not for official results")
            }
        }
        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: stageTabs.currentIndex
            ColumnLayout {
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: qsTr("Rank"); Layout.preferredWidth: 60; font.bold: true; elide: Text.ElideRight }
                    Label { text: qsTr("Athlete"); Layout.fillWidth: true; font.bold: true; elide: Text.ElideRight }
                    Label { text: qsTr("Relay / FP"); Layout.preferredWidth: 90; font.bold: true; elide: Text.ElideRight }
                    Label { text: qsTr("Series"); Layout.preferredWidth: 360; font.bold: true; elide: Text.ElideRight }
                    Label { text: qsTr("Shots"); Layout.preferredWidth: 60; font.bold: true; elide: Text.ElideRight }
                    Label { text: qsTr("Inner 10"); Layout.preferredWidth: 70; font.bold: true; elide: Text.ElideRight }
                    Label { text: qsTr("Total"); Layout.preferredWidth: 90; font.bold: true; elide: Text.ElideRight }
                    Label { text: qsTr("State"); Layout.preferredWidth: 110; font.bold: true; elide: Text.ElideRight }
                }
                ListView {
                    objectName: "resultsList"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: page.competition.ranking
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        width: ListView.view.width
                        height: 34
                        color: index % 2 === 0 ? "#f7f7f7" : "white"
                        RowLayout {
                            anchors.fill: parent
                            Label {
                                Layout.preferredWidth: 60
                                text: modelData.rank === undefined ? "" : modelData.rank + (modelData.tied ? " =" : "")
                                font.bold: true
                                font.pixelSize: 18
                            }
                            Label { Layout.fillWidth: true; text: modelData.name; font.pixelSize: 18; elide: Text.ElideRight }
                            Label { Layout.preferredWidth: 90; text: modelData.relay + " / " + modelData.firingPoint }
                            Label { Layout.preferredWidth: 360; text: modelData.series; elide: Text.ElideRight }
                            Label { Layout.preferredWidth: 60; text: modelData.shots }
                            Label { Layout.preferredWidth: 70; text: modelData.innerTens }
                            Label { Layout.preferredWidth: 90; text: modelData.total; font.bold: true; font.pixelSize: 18 }
                            Label { Layout.preferredWidth: 110; text: Terms.sessionState(modelData.state) }
                        }
                    }
                }
                Label {
                    text: qsTr("= tied after every tie-break step: the jury decides")
                    color: "#666"
                    visible: page.competition.ranking.some(e => e.tied)
                }
            }
            FinalResults { competition: page.competition }
        }
    }
}
