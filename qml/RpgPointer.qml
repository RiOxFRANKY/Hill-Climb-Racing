import QtQuick
import HillClimb

// The menus' pointer: a gold pixel arrow with a dark outline, pointing right
// with its tip at this item's position, bobbing towards it in 4 px steps.
Item {
    id: root

    property real phase: 0

    NumberAnimation on phase {
        from: 0
        to: 2 * Math.PI
        duration: 1050
        loops: Animation.Infinite
        running: root.visible
    }

    readonly property real nudge: Math.floor((Math.sin(phase) + 1) * 1.5) * 4

    Repeater {
        model: 2 * 6

        Rectangle {
            required property int index
            readonly property bool outline: index < 6
            readonly property int column: index % 6
            readonly property real grow: outline ? 4 : 0
            readonly property real halfHeight: (6 - column) * 4 + grow

            x: root.nudge - 24 + column * 4 - grow
            y: -halfHeight
            width: 4 + grow * 2
            height: halfHeight * 2
            color: outline ? Theme.rgb(14, 10, 22) : Theme.rgb(255, 214, 90)
        }
    }
}
