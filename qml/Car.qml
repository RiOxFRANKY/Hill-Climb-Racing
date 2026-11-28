import QtQuick
import HillClimb

Item {
    id: root

    required property GameController game

    readonly property var themePrefixes: [
        "",         // 0: grassland
        "beach/",   // 1: beach
        "swamp/",   // 2: swamp
        "snow/",    // 3: snow
        "moon/"     // 4: moon
    ]
    readonly property string prefix: (root.game && root.game.map >= 0 && root.game.map < themePrefixes.length)
                                     ? themePrefixes[root.game.map] : ""

    component Wheel: Image {
        required property point position
        required property real angle
        readonly property real radius: root.game.wheelSpriteRadius

        x: position.x - radius
        y: position.y - radius
        width: radius * 2
        height: radius * 2
        rotation: angle
        source: "qrc:/assets/" + root.prefix + "wheel.png"
        smooth: false
    }

    Wheel {
        position: root.game.rearWheelPos
        angle: root.game.rearWheelRotation
    }
    Wheel {
        position: root.game.frontWheelPos
        angle: root.game.frontWheelRotation
    }

    // Mud over a tyre sunk into a mud patch (Swampy Vibe): it hides the part
    // of the tyre below the ground and heaps up a little on either side. It
    // is tilted with the car, which roughly follows the ground.
    component MudOverTyre: Item {
        required property point position
        required property real sink

        readonly property real tyre: 40   // the tyre's radius on the ground
        readonly property real buried: Math.min(sink, tyre)
        readonly property real chord: 2 * Math.sqrt(tyre * tyre - (tyre - buried) * (tyre - buried))
        readonly property real across: Math.round((chord + 12) / 4) * 4

        visible: sink > 2
        x: position.x
        y: position.y
        rotation: root.game.chassisRotation

        // Mud from the ground line down past the bottom of the tyre.
        Rectangle {
            x: -parent.across / 2
            y: Math.round((parent.tyre - parent.buried) / 4) * 4
            width: parent.across
            height: Math.round((parent.buried + 6) / 4) * 4
            color: Theme.rgb(34, 32, 22)

            Rectangle {
                y: 8
                width: parent.width
                height: Math.max(0, parent.height - 8)
                color: Theme.rgb(26, 24, 16)
            }
        }
        // Heaps pushed up on either side of the tyre, with a wet glint.
        Repeater {
            model: [-1, 1]

            Item {
                required property var modelData
                readonly property real side: modelData

                x: side * (parent.across / 2 - 4) - 8
                y: Math.round((parent.tyre - parent.buried) / 4) * 4 - 4

                Rectangle { width: 16; height: 8; color: Theme.rgb(46, 42, 28) }
                Rectangle { x: side < 0 ? 4 : 8; width: 4; height: 4; color: Theme.rgb(150, 156, 120) }
            }
        }
    }

    MudOverTyre {
        position: root.game.rearWheelPos
        sink: root.game.rearWheelMud
    }
    MudOverTyre {
        position: root.game.frontWheelPos
        sink: root.game.frontWheelMud
    }

    // The body pivots about the chassis centre of mass.
    Image {
        id: body

        readonly property point offset: root.game.carSpriteOffset

        x: root.game.chassisPos.x + offset.x
        y: root.game.chassisPos.y + offset.y
        width: implicitWidth * root.game.carSpriteScale
        height: implicitHeight * root.game.carSpriteScale
        source: "qrc:/assets/" + root.prefix + "car_body.png"
        smooth: false
        transform: Rotation {
            origin.x: -body.offset.x
            origin.y: -body.offset.y
            angle: root.game.chassisRotation
        }
    }
}
