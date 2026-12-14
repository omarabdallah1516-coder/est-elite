import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The range: several stations (one target each), the competition start list and live
// results, in one window.
//
// Language: every text goes through qsTr. In Arabic the whole layout is mirrored (right
// to left) with LayoutMirroring, inherited by every page; the target drawing is not
// mirrored (TargetView), because left and right on the target are physical directions.
ApplicationWindow {
    id: window
    required property var range
    readonly property bool rtl: range.language.rightToLeft
    width: 1280
    height: 820
    visible: true
    title: "EST ELITE"

    header: ToolBar {
        LayoutMirroring.enabled: window.rtl
        LayoutMirroring.childrenInherit: true
        RowLayout {
            anchors.fill: parent
            TabBar {
                id: pages
                objectName: "pageTabs"
                Layout.fillWidth: true
                TabButton { objectName: "stationsTab"; text: qsTr("Stations") }
                TabButton { objectName: "competitionTab"; text: qsTr("Competition") }
                TabButton { objectName: "resultsTab"; text: qsTr("Results") }
            }
            Label { text: qsTr("Language") }
            ComboBox {
                id: languageBox
                objectName: "languageCombo"
                Layout.preferredWidth: 130
                model: window.range.language.available
                textRole: "name"
                valueRole: "code"
                // From the model itself: indexOfValue() does not follow the model filling.
                currentIndex: model.findIndex(l => l.code === window.range.language.code)
                onActivated: window.range.language.setCode(currentValue)
            }
        }
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: pages.currentIndex
        LayoutMirroring.enabled: window.rtl
        LayoutMirroring.childrenInherit: true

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
                                  + (modelData.targetOnline ? "" : " " + qsTr("(offline)"))
                        }
                    }
                }
                Button {
                    objectName: "addStationButton"
                    text: qsTr("Add station")
                    onClicked: stationTabs.currentIndex = window.range.addStation()
                }
                Button {
                    objectName: "removeStationButton"
                    text: qsTr("Remove station")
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
                        rtl: window.rtl
                    }
                }
            }
        }

        CompetitionPage { competition: window.range.competition }
        ResultsPage { competition: window.range.competition }
    }
}
