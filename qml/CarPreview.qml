import QtQuick
import HillClimb

// A car standing still, drawn from its look (GameController::carLook), for
// the garage. This item's position is the chassis centre; the wheels sit
// on the line wheelY + wheelRadius below it.
Item {
    id: root

    required property var look

    Repeater {
        model: [-1, 1]

        Image {
            required property int modelData
            readonly property real radius: root.look.wheelRadius

            x: modelData * root.look.wheelX - radius
            y: root.look.wheelY - radius
            z: root.look.wheelsInFront ? 2 : 0
            width: radius * 2
            height: radius * 2
            source: root.look.wheel
            smooth: false
        }
    }

    Image {
        x: root.look.offsetX
        y: root.look.offsetY
        z: 1
        width: implicitWidth * root.look.scale
        height: implicitHeight * root.look.scale
        source: root.look.body
        smooth: false
    }
}
