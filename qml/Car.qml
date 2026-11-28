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

    // A tyre spinning in a mud patch (Swampy Vibe) flings clods of mud up and
    // back while the engine drives. (The sunk part of the tyre is hidden by
    // the ground drawn over it; see Main.qml.) Tilted with the car, which
    // roughly follows the ground.
    component MudSpray: Item {
        id: spray

        required property point position
        required property real sink

        readonly property real ground: Math.round((40 - sink) / 4) * 4   // tyre radius 40
        readonly property bool active: sink > 4 && root.game.accelerating && !root.game.gameOver
                                       && !root.game.paused

        visible: active
        x: position.x
        y: position.y
        rotation: root.game.chassisRotation

        Repeater {
            model: 8

            Rectangle {
                required property int index
                readonly property real period: 0.34
                readonly property real r: (index * 0.618034) % 1
                readonly property real age: ((root.game.survivalTime + index * period / 8) % period)
                readonly property real rise: (240 + 180 * r) * age - 800 * age * age

                visible: rise > -6
                x: Math.round((-28 - (150 + 170 * r) * age) / 4) * 4
                y: Math.round((spray.ground - rise) / 4) * 4 - height
                width: index % 3 === 0 ? 8 : 4
                height: width
                color: index % 4 === 1 ? Theme.rgb(150, 156, 120)
                                       : index % 2 === 0 ? Theme.rgb(96, 84, 54) : Theme.rgb(70, 60, 38)
            }
        }
    }

    MudSpray {
        position: root.game.rearWheelPos
        sink: root.game.rearWheelMud
    }
    MudSpray {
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
