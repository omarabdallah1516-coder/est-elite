import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Terms.js" as Terms

// One shooting station: its target connection, session controls, target view, shot
// list and referee corrections.
Item {
    id: panel
    objectName: "stationPanel"
    required property var controller
    property var competition: null   // CompetitionController, for qualification starts
    property bool rtl: false          // right-to-left language (for the correction dialog)

    readonly property bool inSession: controller.sessionState === "RUNNING"
                                      || controller.sessionState === "PAUSED"

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            // Connection bar
            ToolBar {
                Layout.fillWidth: true
                RowLayout {
                    anchors.fill: parent
                    spacing: 8
                    Label { text: controller.stationName; leftPadding: 8; rightPadding: 8; font.bold: true }
                    Label { text: qsTr("Target") }
                    ComboBox {
                        id: discovered
                        objectName: "discoveredCombo"
                        Layout.preferredWidth: 220
                        enabled: !panel.inSession && count > 0
                        model: controller.discoveredTargets
                        textRole: "deviceId"
                        displayText: count > 0 ? currentText : qsTr("No targets found")
                        onActivated: (i) => {
                            const t = controller.discoveredTargets[i]
                            hostField.text = t.host
                            portField.text = String(t.port)
                        }
                    }
                    TextField {
                        id: hostField
                        objectName: "hostField"
                        text: "127.0.0.1"
                        enabled: !panel.inSession
                        Layout.preferredWidth: 160
                        placeholderText: qsTr("address")
                    }
                    TextField {
                        id: portField
                        objectName: "portField"
                        text: "5555"
                        enabled: !panel.inSession
                        Layout.preferredWidth: 70
                        validator: IntValidator { bottom: 1; top: 65535 }
                    }
                    Button {
                        objectName: "connectButton"
                        text: controller.connectionState === "Disconnected" ? qsTr("Connect") : qsTr("Disconnect")
                        enabled: !panel.inSession
                        onClicked: controller.connectionState === "Disconnected"
                                   ? controller.connectToTarget(hostField.text, parseInt(portField.text))
                                   : controller.disconnectTarget()
                    }
                    Label {
                        objectName: "connectionLabel"
                        text: Terms.connection(controller.connectionState)
                              + (controller.deviceName ? " · " + controller.deviceName : "")
                        color: controller.targetOnline ? "#2aa84a" : "#c77700"
                        font.bold: true
                    }
                    Item { Layout.fillWidth: true }
                }
            }
            // Warnings that must never be hidden
            Rectangle {
                Layout.fillWidth: true
                visible: controller.simulatedTarget || controller.dataSource === "SIMULATION"
                color: "#ff9800"
                implicitHeight: 28
                Label {
                    anchors.centerIn: parent
                    text: qsTr("SIMULATION — shots come from the simulator, not a real target")
                    font.bold: true
                }
            }
            Rectangle {
                Layout.fillWidth: true
                visible: controller.sessionState !== "NONE" && !controller.ruleSetVerified
                color: "#fff3cd"
                implicitHeight: 24
                Label {
                    anchors.centerIn: parent
                    text: qsTr("Rule set not yet verified against the current ISSF edition — not for official results")
                }
            }
            Rectangle {
                Layout.fillWidth: true
                visible: controller.sessionState !== "NONE" && !controller.layoutCalibrated
                color: "#fff3cd"
                implicitHeight: 24
                Label {
                    anchors.centerIn: parent
                    text: qsTr("Sensor layout not calibrated — positions use the nominal sensor square")
                }
            }
            Label {
                objectName: "calibrationLabel"
                Layout.fillWidth: true
                visible: controller.sessionState !== "NONE" && controller.layoutCalibrated
                text: controller.calibrationText
                color: "#2a6f2a"
            }
            Rectangle {
                Layout.fillWidth: true
                visible: controller.lastError !== ""
                color: "#f8d7da"
                implicitHeight: 26
                Label {
                    objectName: "errorLabel"
                    anchors.centerIn: parent
                    text: controller.lastError
                    color: "#721c24"
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 8
            spacing: 12

            TargetView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 360
                rings: controller.ringDiameters
                blackDiameter: controller.blackDiameter
                innerTenDiameter: controller.innerTenDiameter
                projectileDiameter: controller.projectileDiameter > 0 ? controller.projectileDiameter : 4.5
                shots: controller.shots
            }

            ColumnLayout {
                Layout.preferredWidth: 440
                Layout.maximumWidth: 480
                Layout.fillHeight: true
                spacing: 8

                // Session setup
                GroupBox {
                    title: qsTr("New session")
                    Layout.fillWidth: true
                    visible: !panel.inSession
                    ColumnLayout {
                        anchors.fill: parent
                        RowLayout {
                            Label { text: qsTr("Athlete") }
                            ComboBox {
                                id: athleteBox
                                objectName: "athleteCombo"
                                Layout.fillWidth: true
                                model: controller.athletes
                                textRole: "name"
                                valueRole: "id"
                            }
                        }
                        RowLayout {
                            TextField { id: firstName; objectName: "firstNameField"; placeholderText: qsTr("First name"); Layout.fillWidth: true }
                            TextField { id: lastName; objectName: "lastNameField"; placeholderText: qsTr("Last name"); Layout.fillWidth: true }
                            TextField { id: athleteCode; placeholderText: qsTr("Code"); Layout.preferredWidth: 80 }
                            Button {
                                objectName: "addAthleteButton"
                                text: qsTr("Add")
                                onClicked: {
                                    const id = controller.createAthlete(firstName.text, lastName.text, athleteCode.text)
                                    if (id > 0) {
                                        firstName.text = ""; lastName.text = ""; athleteCode.text = ""
                                        athleteBox.currentIndex = athleteBox.indexOfValue(id)
                                    }
                                }
                            }
                        }
                        RowLayout {
                            Label { text: qsTr("Type") }
                            ComboBox {
                                id: kindBox
                                objectName: "kindCombo"
                                textRole: "label"
                                valueRole: "kind"
                                model: ["TRAINING", "QUALIFICATION", "FINAL", "CUSTOM"].map(
                                           k => ({ kind: k, label: Terms.sessionKind(k) }))
                            }
                            Label { text: qsTr("Rules") }
                            ComboBox {
                                id: ruleBox
                                objectName: "ruleCombo"
                                Layout.fillWidth: true
                                model: controller.ruleSets
                                textRole: "code"
                            }
                        }
                        RowLayout {
                            Label { text: qsTr("Planned match shots (0 = open)") }
                            SpinBox { id: plannedBox; from: 0; to: 200; value: 60; editable: true }
                        }
                        Button {
                            objectName: "startButton"
                            text: qsTr("Start session")
                            Layout.fillWidth: true
                            enabled: controller.targetOnline && athleteBox.currentIndex >= 0
                                     && ruleBox.currentIndex >= 0
                            onClicked: {
                                const r = controller.ruleSets[ruleBox.currentIndex]
                                controller.startSession(athleteBox.currentValue, kindBox.currentValue,
                                                        r.code, r.version, plannedBox.value)
                            }
                        }
                        // Competition: a finalist's final on this target
                        RowLayout {
                            visible: panel.competition !== null && panel.competition.hasFinal
                            Label { text: qsTr("Final") }
                            ComboBox {
                                id: finalistBox
                                objectName: "finalistCombo"
                                Layout.fillWidth: true
                                model: panel.competition ? panel.competition.finalStandings.filter(
                                           f => f.state === "PREPARATION") : []
                                textRole: "name"
                                displayText: currentIndex >= 0
                                             ? qsTr("Position %1").arg(model[currentIndex].startPosition) + " · " + currentText
                                             : qsTr("No finalists waiting")
                            }
                            Button {
                                objectName: "startFinalButton"
                                text: qsTr("Start")
                                enabled: controller.targetOnline && finalistBox.count > 0
                                onClicked: controller.startPreparedSession(finalistBox.model[finalistBox.currentIndex].sessionId)
                            }
                        }
                        // Competition: the entry's qualification on this target
                        RowLayout {
                            visible: panel.competition !== null && panel.competition.currentId > 0
                            Label { text: qsTr("Qualification") }
                            ComboBox {
                                id: entryBox
                                objectName: "entryCombo"
                                Layout.fillWidth: true
                                model: panel.competition ? panel.competition.ranking.filter(
                                           e => e.state === "" || e.state === "ABORTED") : []
                                textRole: "name"
                                displayText: currentIndex >= 0
                                             ? qsTr("Relay %1, firing point %2").arg(model[currentIndex].relay)
                                                   .arg(model[currentIndex].firingPoint) + " · " + currentText
                                             : qsTr("No entries waiting")
                            }
                            Button {
                                objectName: "startQualificationButton"
                                text: qsTr("Start")
                                enabled: controller.targetOnline && entryBox.count > 0
                                onClicked: controller.startQualification(entryBox.model[entryBox.currentIndex].entryId)
                            }
                        }
                    }
                }

                // Running session
                GroupBox {
                    title: qsTr("Session %1").arg(controller.sessionId) + " · " + Terms.sessionKind(controller.sessionKind)
                       + " · " + Terms.sessionState(controller.sessionState)
                       + (controller.athleteName ? " · " + controller.athleteName : "")
                    Layout.fillWidth: true
                    visible: controller.sessionState !== "NONE"
                    ColumnLayout {
                        anchors.fill: parent
                        RowLayout {
                            visible: panel.inSession
                            Button {
                                objectName: "pauseButton"
                                text: controller.sessionState === "PAUSED" ? qsTr("Resume") : qsTr("Pause")
                                onClicked: controller.sessionState === "PAUSED"
                                           ? controller.resumeSession() : controller.pauseSession()
                            }
                            Button {
                                objectName: "completeButton"
                                text: qsTr("Complete")
                                onClicked: controller.completeSession()
                            }
                            TextField { id: abortReason; placeholderText: qsTr("Abort reason"); Layout.fillWidth: true }
                            Button {
                                objectName: "abortButton"
                                text: qsTr("Abort")
                                enabled: abortReason.text.trim().length > 0
                                onClicked: if (controller.abortSession(abortReason.text)) abortReason.text = ""
                            }
                        }
                        Switch {
                            objectName: "sighterSwitch"
                            visible: panel.inSession
                            text: controller.sighterMode ? qsTr("Sighting shots") : qsTr("Match shots")
                            checked: controller.sighterMode
                            enabled: controller.sighterMode || controller.sightersAllowed
                            onToggled: if (!controller.setSighterMode(checked)) checked = controller.sighterMode
                        }
                        RowLayout {
                            Label {
                                objectName: "totalLabel"
                                text: controller.totalText
                                font.pixelSize: 40
                                font.bold: true
                            }
                            ColumnLayout {
                                Label {
                                    text: controller.plannedShots > 0
                                          ? qsTr("%1 / %2 shots").arg(controller.scoredShots).arg(controller.plannedShots)
                                          : qsTr("%1 shots").arg(controller.scoredShots)
                                }
                                Label {
                                    text: qsTr("%1 (integer) · %2 inner tens").arg(controller.integerTotal)
                                                                              .arg(controller.innerTens)
                                }
                                Label {
                                    visible: controller.invalidShots > 0 || controller.boundaryUncertain > 0
                                    color: "#c77700"
                                    text: qsTr("%1 invalid · %2 near a line").arg(controller.invalidShots)
                                                                             .arg(controller.boundaryUncertain)
                                }
                            }
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            Repeater {
                                model: controller.seriesTotals
                                delegate: Label {
                                    required property var modelData
                                    text: qsTr("Series %1: %2").arg(modelData.series).arg(modelData.total)
                                    padding: 4
                                    background: Rectangle { color: "#eee"; radius: 3 }
                                }
                            }
                        }
                        RowLayout {
                            Label { text: qsTr("Report") }
                            Button { objectName: "exportPdfButton"; text: "PDF"; onClicked: controller.exportSessionReport("PDF") }
                            Button { objectName: "exportXlsxButton"; text: "Excel"; onClicked: controller.exportSessionReport("XLSX") }
                            Button { objectName: "exportCsvButton"; text: "CSV"; onClicked: controller.exportSessionReport("CSV") }
                            Button {
                                text: qsTr("Open folder")
                                visible: controller.lastExport !== ""
                                onClicked: Qt.openUrlExternally(controller.reportsFolderUrl)
                            }
                        }
                        Label {
                            objectName: "lastExportLabel"
                            Layout.fillWidth: true
                            visible: controller.lastExport !== ""
                            text: qsTr("Saved: %1").arg(controller.lastExport)
                            elide: Text.ElideMiddle
                            color: "#2a6a2a"
                        }
                    }
                }

                // Shot list
                ListView {
                    id: shotList
                    objectName: "shotList"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: controller.shots
                    onCountChanged: positionViewAtEnd()
                    delegate: ItemDelegate {
                        required property int number
                        required property bool sighter
                        required property string scoreText
                        required property bool innerTen
                        required property string status
                        required property string reason
                        required property int corrections
                        required property int index
                        width: ListView.view.width
                        text: (sighter ? qsTr("S") : "") + number + "   " + scoreText + (innerTen ? " *" : "")
                              + (status !== "VALID" ? "   [" + Terms.shotStatus(status) + (reason ? ": " + reason : "") + "]" : "")
                              + (corrections > 0 ? "   " + qsTr("(referee)") : "")
                        font.bold: status === "VALID"
                        onClicked: correctionDialog.openFor(index)
                    }
                }
                Label {
                    objectName: "problemLabel"
                    Layout.fillWidth: true
                    visible: controller.lastProblem !== ""
                    text: controller.lastProblem
                    color: "#666"
                    elide: Text.ElideRight
                }
            }
        }
    }

    CorrectionDialog {
        id: correctionDialog
        controller: panel.controller
        rtl: panel.rtl
    }
}
