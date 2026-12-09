import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The range: several stations (one target each), the competition start list and live
// results, in one window.
ApplicationWindow {
    id: window
    required property var range
    width: 1280
    height: 820
    visible: true
    title: "EST ELITE"

    header: TabBar {
        id: pages
        objectName: "pageTabs"
        TabButton { text: "Stations" }
        TabButton { objectName: "competitionTab"; text: "Competition" }
        TabButton { objectName: "resultsTab"; text: "Results" }
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: pages.currentIndex

        // Stations
        ColumnLayout {
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                TabBar {
                    id: stationTabs
                    objectName: "stationTabs"
                    Layout.fillWidth: true
                    Repeater {
                        model: window.range.stations
                        delegate: TabButton {
                            required property var modelData
                            text: modelData.stationName
                                  + (modelData.sessionState === "RUNNING" ? " ●" : "")
                                  + (modelData.targetOnline ? "" : " (offline)")
                        }
                    }
                }
                Button {
                    objectName: "addStationButton"
                    text: "Add station"
                    onClicked: stationTabs.currentIndex = window.range.addStation()
                }
                Button {
                    objectName: "removeStationButton"
                    text: "Remove station"
                    enabled: window.range.stationCount > 1
                    onClicked: window.range.removeStation(stationTabs.currentIndex)
                }
            }
            Label {
                Layout.fillWidth: true
                visible: window.range.lastError !== "" || window.range.discoveryProblem !== ""
                text: window.range.lastError !== "" ? window.range.lastError : window.range.discoveryProblem
                color: "#721c24"
                padding: 4
            }
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: stationTabs.currentIndex
                Repeater {
                    model: window.range.stations
                    delegate: StationPanel {
                        required property var modelData
                        controller: modelData
                        competition: window.range.competition
                    }
                }
            }
        }

        CompetitionPage { competition: window.range.competition }
        ResultsPage { competition: window.range.competition }
    }
}
