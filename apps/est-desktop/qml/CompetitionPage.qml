import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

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
            title: "New competition"
            Layout.fillWidth: true
            RowLayout {
                anchors.fill: parent
                TextField { id: compName; objectName: "competitionNameField"; placeholderText: "Name"; Layout.fillWidth: true }
                TextField { id: compVenue; placeholderText: "Venue"; Layout.preferredWidth: 160 }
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
                    model: ["REAL_HARDWARE", "SIMULATION"]
                }
                Button {
                    objectName: "createCompetitionButton"
                    text: "Create"
                    enabled: compName.text.trim() !== "" && compRules.currentIndex >= 0
                    onClicked: {
                        const r = page.competition.ruleSets[compRules.currentIndex]
                        if (page.competition.createCompetition(compName.text, compVenue.text, r.code,
                                                               r.version, compSource.currentText) > 0) {
                            compName.text = ""; compVenue.text = ""
                        }
                    }
                }
            }
        }

        RowLayout {
            Label { text: "Competition" }
            ComboBox {
                id: compBox
                objectName: "competitionCombo"
                Layout.fillWidth: true
                model: page.competition.competitions
                textRole: "label"
                valueRole: "id"
                currentIndex: indexOfValue(page.competition.currentId)
                onActivated: page.competition.selectCompetition(currentValue)
                displayText: count > 0 ? currentText : "No competitions yet"
            }
        }
        Label {
            visible: page.competition.currentId > 0
            text: page.competition.currentRuleSet + " · " + page.competition.currentDataSource
                  + (page.competition.currentVerified ? "" : " · rule set not yet verified")
            color: page.competition.currentVerified ? "#333" : "#c77700"
        }

        GroupBox {
            title: "Final"
            Layout.fillWidth: true
            visible: page.competition.currentId > 0
            RowLayout {
                anchors.fill: parent
                Button {
                    objectName: "createFinalButton"
                    text: "Create final from the qualification"
                    enabled: !page.competition.hasFinal
                    onClicked: page.competition.createFinal()
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: page.competition.hasFinal
                          ? page.competition.finalFormatText + " · format not yet verified"
                          : "Takes the top finalists once every qualification is completed"
                }
            }
        }

        GroupBox {
            title: "Start list"
            Layout.fillWidth: true
            Layout.fillHeight: true
            enabled: page.competition.currentId > 0
            ColumnLayout {
                anchors.fill: parent
                RowLayout {
                    TextField { id: firstName; objectName: "entryFirstName"; placeholderText: "First name"; Layout.fillWidth: true }
                    TextField { id: lastName; objectName: "entryLastName"; placeholderText: "Last name"; Layout.fillWidth: true }
                    Button {
                        objectName: "entryNewAthleteButton"
                        text: "New athlete"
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
                    Label { text: "Relay" }
                    SpinBox { id: relayBox; objectName: "relaySpin"; from: 1; to: 20; value: 1 }
                    Label { text: "Firing point" }
                    SpinBox { id: fpBox; objectName: "firingPointSpin"; from: 1; to: 200; value: 1 }
                    TextField { id: bibField; placeholderText: "Bib"; Layout.preferredWidth: 70 }
                    Button {
                        objectName: "addEntryButton"
                        text: "Enter"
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
                        text: "Relay " + modelData.relay + " · FP " + modelData.firingPoint + " · "
                              + modelData.name + (modelData.state ? " · " + modelData.state : " · waiting")
                    }
                }
            }
        }
    }
}
