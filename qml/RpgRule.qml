import QtQuick
import HillClimb

// A dotted gold rule, 4 px tall, dividing the inside of a menu window.
Item {
    id: root

    height: 4

    Repeater {
        model: Math.max(0, Math.floor((root.width + 8) / 16))

        Rectangle {
            required property int index
            x: index * 16
            width: 8
            height: 4
            color: Theme.rgb(204, 146, 54, 150)
        }
    }
}
