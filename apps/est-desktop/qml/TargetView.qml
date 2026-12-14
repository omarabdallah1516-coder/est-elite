import QtQuick

// Draws the scoring target from the session's rule set and every located shot.
// Coordinates are millimetres from the centre, +y up. Never mirrored in a right-to-left
// language: left and right on the target are physical directions.
Item {
    id: root
    LayoutMirroring.enabled: false
    LayoutMirroring.childrenInherit: true
    property var rings: []            // outer diameters, largest first
    property real blackDiameter: 0
    property real innerTenDiameter: 0
    property real projectileDiameter: 4.5
    property var shots: null          // ShotListModel
    readonly property real span: rings.length > 0 ? rings[0] + 10 : 170
    readonly property real scale: Math.min(width, height) / span
    readonly property real cx: width / 2
    readonly property real cy: height / 2

    Rectangle {
        anchors.centerIn: parent
        width: root.span * root.scale
        height: width
        color: "#f4efe1"
        border.color: "#999"
    }
    Rectangle {
        visible: root.blackDiameter > 0
        x: root.cx - width / 2
        y: root.cy - height / 2
        width: root.blackDiameter * root.scale
        height: width
        radius: width / 2
        color: "#111"
    }
    Repeater {
        model: root.rings
        delegate: Rectangle {
            required property real modelData
            x: root.cx - width / 2
            y: root.cy - height / 2
            width: modelData * root.scale
            height: width
            radius: width / 2
            color: "transparent"
            border.width: 1
            border.color: modelData <= root.blackDiameter ? "#ddd" : "#333"
        }
    }
    Rectangle {
        visible: root.innerTenDiameter > 0
        x: root.cx - width / 2
        y: root.cy - height / 2
        width: root.innerTenDiameter * root.scale
        height: width
        radius: width / 2
        color: "transparent"
        border.width: 1
        border.color: "#ddd"
    }
    Repeater {
        model: root.shots
        delegate: Rectangle {
            required property int index
            required property bool located
            required property real xMm
            required property real yMm
            required property bool sighter
            required property string status
            readonly property bool last: index === (root.shots ? root.shots.count - 1 : -1)
            visible: located
            width: Math.max(6, root.projectileDiameter * root.scale)
            height: width
            radius: width / 2
            x: root.cx + (located ? xMm : 0) * root.scale - width / 2
            y: root.cy - (located ? yMm : 0) * root.scale - height / 2
            color: status === "INVALID" ? "#888888"
                 : last ? "#e8431f"
                 : sighter ? "#3a7bd5" : "#2aa84a"
            opacity: last ? 1.0 : 0.8
            border.color: "white"
            border.width: 1
        }
    }
}
