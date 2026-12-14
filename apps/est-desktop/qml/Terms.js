// Names shown for the stored identifiers (session states, shot statuses, data sources).
// The identifiers themselves never change with the language: QML compares and passes the
// English values, and only these labels are translated.

function connection(s) {
    switch (s) {
    case "Disconnected": return qsTr("Disconnected")
    case "Connecting": return qsTr("Connecting")
    case "Online": return qsTr("Online")
    case "Reconnecting": return qsTr("Reconnecting")
    }
    return s
}

function sessionState(s) {
    switch (s) {
    case "": return qsTr("waiting")
    case "PREPARATION": return qsTr("preparation")
    case "RUNNING": return qsTr("running")
    case "PAUSED": return qsTr("paused")
    case "COMPLETED": return qsTr("completed")
    case "ABORTED": return qsTr("aborted")
    }
    return s
}

function sessionKind(k) {
    switch (k) {
    case "TRAINING": return qsTr("Training")
    case "QUALIFICATION": return qsTr("Qualification")
    case "FINAL": return qsTr("Final")
    case "CUSTOM": return qsTr("Custom")
    }
    return k
}

function shotStatus(s) {
    switch (s) {
    case "VALID": return qsTr("valid")
    case "BOUNDARY_UNCERTAIN": return qsTr("near a line")
    case "INVALID": return qsTr("invalid")
    }
    return s
}

function dataSource(s) {
    switch (s) {
    case "REAL_HARDWARE": return qsTr("Real target")
    case "SIMULATION": return qsTr("Simulation")
    }
    return s
}
