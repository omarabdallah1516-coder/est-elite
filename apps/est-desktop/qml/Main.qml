import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window
    required property var controller
    width: 1280
    height: 800
    visible: true
    title: "EST ELITE"

    readonly property bool inSession: controller.sessionState === "RUNNING"
                                      || controller.sessionState === "PAUSED"

    header: ColumnLayout {
        spacing: 0
        // Connection bar
        ToolBar {
            Layout.fillWidth: true
            RowLayout {
                anchors.fill: parent
                spacing: 8
                Label { text: "Target"; leftPadding: 8 }
                ComboBox {
                    id: discovered
                    objectName: "discoveredCombo"
                    Layout.preferredWidth: 220
                    enabled: !window.inSession && count > 0
                    model: controller.discoveredTargets
                    textRole: "deviceId"
                    displayText: count > 0 ? currentText : "No targets found"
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
                    enabled: !window.inSession
                    Layout.preferredWidth: 160
                    placeholderText: "address"
                }
                TextField {
                    id: portField
                    objectName: "portField"
                    text: "5555"
                    enabled: !window.inSession
                    Layout.preferredWidth: 70
                    validator: IntValidator { bottom: 1; top: 65535 }
                }
                Button {
                    objectName: "connectButton"
                    text: controller.connectionState === "Disconnected" ? "Connect" : "Disconnect"
                    enabled: !window.inSession
                    onClicked: controller.connectionState === "Disconnected"
                               ? controller.connectToTarget(hostField.text, parseInt(portField.text))
                               : controller.disconnectTarget()
                }
                Label {
                    objectName: "connectionLabel"
                    text: controller.connectionState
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
                text: "SIMULATION — shots come from the simulator, not a real target"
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
                text: "Rule set not yet verified against the current ISSF edition — not for official results"
            }
        }
        Rectangle {
            Layout.fillWidth: true
            visible: controller.sessionState !== "NONE" && !controller.layoutCalibrated
            color: "#fff3cd"
            implicitHeight: 24
            Label {
                anchors.centerIn: parent
                text: "Sensor layout not calibrated — positions use the nominal sensor square"
            }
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
        anchors.fill: parent
        anchors.margins: 8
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
                title: "New session"
                Layout.fillWidth: true
                visible: !window.inSession
                ColumnLayout {
                    anchors.fill: parent
                    RowLayout {
                        Label { text: "Athlete" }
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
                        TextField { id: firstName; objectName: "firstNameField"; placeholderText: "First name"; Layout.fillWidth: true }
                        TextField { id: lastName; objectName: "lastNameField"; placeholderText: "Last name"; Layout.fillWidth: true }
                        TextField { id: athleteCode; placeholderText: "Code"; Layout.preferredWidth: 80 }
                        Button {
                            objectName: "addAthleteButton"
                            text: "Add"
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
                        Label { text: "Type" }
                        ComboBox {
                            id: kindBox
                            objectName: "kindCombo"
                            model: ["TRAINING", "QUALIFICATION", "FINAL", "CUSTOM"]
                        }
                        Label { text: "Rules" }
                        ComboBox {
                            id: ruleBox
                            objectName: "ruleCombo"
                            Layout.fillWidth: true
                            model: controller.ruleSets
                            textRole: "code"
                        }
                    }
                    RowLayout {
                        Label { text: "Planned match shots (0 = open)" }
                        SpinBox { id: plannedBox; from: 0; to: 200; value: 60; editable: true }
                    }
                    Button {
                        objectName: "startButton"
                        text: "Start session"
                        Layout.fillWidth: true
                        enabled: controller.targetOnline && athleteBox.currentIndex >= 0
                                 && ruleBox.currentIndex >= 0
                        onClicked: {
                            const r = controller.ruleSets[ruleBox.currentIndex]
                            controller.startSession(athleteBox.currentValue, kindBox.currentText,
                                                    r.code, r.version, plannedBox.value)
                        }
                    }
                }
            }

            // Running session
            GroupBox {
                title: controller.sessionKind + " · " + controller.sessionState
                Layout.fillWidth: true
                visible: controller.sessionState !== "NONE"
                ColumnLayout {
                    anchors.fill: parent
                    RowLayout {
                        visible: window.inSession
                        Button {
                            objectName: "pauseButton"
                            text: controller.sessionState === "PAUSED" ? "Resume" : "Pause"
                            onClicked: controller.sessionState === "PAUSED"
                                       ? controller.resumeSession() : controller.pauseSession()
                        }
                        Button {
                            objectName: "completeButton"
                            text: "Complete"
                            onClicked: controller.completeSession()
                        }
                        TextField { id: abortReason; placeholderText: "Abort reason"; Layout.fillWidth: true }
                        Button {
                            objectName: "abortButton"
                            text: "Abort"
                            enabled: abortReason.text.trim().length > 0
                            onClicked: if (controller.abortSession(abortReason.text)) abortReason.text = ""
                        }
                    }
                    Switch {
                        objectName: "sighterSwitch"
                        visible: window.inSession
                        text: controller.sighterMode ? "Sighting shots" : "Match shots"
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
                            Label { text: controller.scoredShots + (controller.plannedShots > 0 ? " / " + controller.plannedShots : "") + " shots" }
                            Label { text: controller.integerTotal + " (integer) · " + controller.innerTens + " inner tens" }
                            Label {
                                visible: controller.invalidShots > 0 || controller.boundaryUncertain > 0
                                color: "#c77700"
                                text: controller.invalidShots + " invalid · " + controller.boundaryUncertain + " near a line"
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
                                text: "S" + modelData.series + ": " + modelData.total
                                padding: 4
                                background: Rectangle { color: "#eee"; radius: 3 }
                            }
                        }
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
                    width: ListView.view.width
                    text: (sighter ? "S" : "") + number + "   " + scoreText + (innerTen ? " *" : "")
                          + (status !== "VALID" ? "   [" + status + (reason ? ": " + reason : "") + "]" : "")
                    font.bold: status === "VALID"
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
