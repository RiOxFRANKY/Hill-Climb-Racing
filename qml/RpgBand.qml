import QtQuick
import HillClimb

// The soft band behind a highlighted menu row, with its corners cut like the
// windows' (RpgWindow.qml), pulsing gently.
Item {
    id: root

    property color color: Theme.rgb(120, 160, 255)
    property real phase: 0

    NumberAnimation on phase {
        from: 0
        to: 2 * Math.PI
        duration: 1570
        loops: Animation.Infinite
        running: root.visible
    }

    opacity: 0.32 + 0.1 * Math.sin(phase)

    Rectangle {
        x: 4
        width: root.width - 8
        height: root.height
        color: root.color
    }
    Rectangle {
        y: 4
        width: root.width
        height: root.height - 8
        color: root.color
    }
}
