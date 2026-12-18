import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Terms.js" as Terms

// Competitions and their start list (relay and firing point per athlete).
Item {
    id: page
    required property var competition

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10

        Rectangle {
            Layout.fillWidth: true
            visible: page.competition.lastError !== ""
            color: "#f8d7da"
            implicitHeight: 26
            Label {
                objectName: "competitionErrorLabel"
                anchors.centerIn: parent
                text: page.competition.lastError
                color: "#721c24"
            }
        }

        GroupBox {
            title: qsTr("New competition")
            Layout.fillWidth: true
            RowLayout {
                anchors.fill: parent
                TextField { id: compName; objectName: "competitionNameField"; placeholderText: qsTr("Name"); Layout.fillWidth: true }
                TextField { id: compVenue; placeholderText: qsTr("Venue"); Layout.preferredWidth: 160 }
                ComboBox {
                    id: compRules
                    objectName: "competitionRuleCombo"
                    Layout.preferredWidth: 220
                    model: page.competition.ruleSets
                    textRole: "code"
                }
                ComboBox {
                    id: compSource
                    objectName: "competitionSourceCombo"
                    Layout.preferredWidth: 170
                    textRole: "label"
                    valueRole: "source"
                    model: ["REAL_HARDWARE", "SIMULATION"].map(s => ({ source: s, label: Terms.dataSource(s) }))
                }
                Button {
                    objectName: "createCompetitionButton"
                    text: qsTr("Create")
                    enabled: compName.text.trim() !== "" && compRules.currentIndex >= 0
                    onClicked: {
                        const r = page.competition.ruleSets[compRules.currentIndex]
                        if (page.competition.createCompetition(compName.text, compVenue.text, r.code,
                                                               r.version, compSource.currentValue) > 0) {
                            compName.text = ""; compVenue.text = ""
                        }
                    }
                }
            }
        }

        RowLayout {
            Label { text: qsTr("Competition") }
            ComboBox {
                id: compBox
                objectName: "competitionCombo"
                Layout.fillWidth: true
                model: page.competition.competitions
                textRole: "label"
                valueRole: "id"
                currentIndex: indexOfValue(page.competition.currentId)
                onActivated: page.competition.selectCompetition(currentValue)
                displayText: count > 0 ? currentText : qsTr("No competitions yet")
            }
        }
        Label {
            visible: page.competition.currentId > 0
            text: page.competition.currentRuleSet + " · " + Terms.dataSource(page.competition.currentDataSource)
                  + (page.competition.currentVerified ? "" : " · " + qsTr("rule set not yet verified"))
            color: page.competition.currentVerified ? "#333" : "#c77700"
        }

        GroupBox {
            title: qsTr("Final")
            Layout.fillWidth: true
            visible: page.competition.currentId > 0
            RowLayout {
                anchors.fill: parent
                Button {
                    objectName: "createFinalButton"
                    text: qsTr("Create final from the qualification")
                    enabled: !page.competition.hasFinal
                    onClicked: page.competition.createFinal()
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: page.competition.hasFinal
                          ? page.competition.finalFormatText + " · " + qsTr("format not yet verified")
                          : qsTr("Takes the top finalists once every qualification is completed")
                }
            }
        }

        GroupBox {
            title: qsTr("Start list")
            Layout.fillWidth: true
            Layout.fillHeight: true
            enabled: page.competition.currentId > 0
            ColumnLayout {
                anchors.fill: parent
                RowLayout {
                    TextField { id: firstName; objectName: "entryFirstName"; placeholderText: qsTr("First name"); Layout.fillWidth: true }
                    TextField { id: lastName; objectName: "entryLastName"; placeholderText: qsTr("Last name"); Layout.fillWidth: true }
                    Button {
                        objectName: "entryNewAthleteButton"
                        text: qsTr("New athlete")
                        enabled: firstName.text.trim() !== "" && lastName.text.trim() !== ""
                        onClicked: {
                            const id = page.competition.createAthlete(firstName.text, lastName.text, "")
                            if (id > 0) {
                                firstName.text = ""; lastName.text = ""
                                entryAthlete.currentIndex = entryAthlete.indexOfValue(id)
                            }
                        }
                    }
                }
                RowLayout {
                    ComboBox {
                        id: entryAthlete
                        objectName: "entryAthleteCombo"
                        Layout.fillWidth: true
                        model: page.competition.athletes
                        textRole: "name"
                        valueRole: "id"
                    }
                    Label { text: qsTr("Relay") }
                    SpinBox { id: relayBox; objectName: "relaySpin"; from: 1; to: 20; value: 1 }
                    Label { text: qsTr("Firing point") }
                    SpinBox { id: fpBox; objectName: "firingPointSpin"; from: 1; to: 200; value: 1 }
                    TextField { id: bibField; placeholderText: qsTr("Bib"); Layout.preferredWidth: 70 }
                    Button {
                        objectName: "addEntryButton"
                        text: qsTr("Enter")
                        enabled: entryAthlete.currentIndex >= 0
                        onClicked: {
                            if (page.competition.addEntry(entryAthlete.currentValue, relayBox.value,
                                                          fpBox.value, bibField.text) > 0) {
                                bibField.text = ""
                                fpBox.value = fpBox.value + 1
                            }
                        }
                    }
                }
                ListView {
                    objectName: "entryList"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: page.competition.ranking
                    delegate: Label {
                        required property var modelData
                        width: ListView.view.width
                        padding: 4
                        text: qsTr("Relay %1, firing point %2").arg(modelData.relay).arg(modelData.firingPoint)
                              + " · " + modelData.name + " · " + Terms.sessionState(modelData.state)
                    }
                }
            }
        }
    }
}
