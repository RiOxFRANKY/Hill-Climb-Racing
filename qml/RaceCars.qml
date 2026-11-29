import QtQuick
import HillClimb

// The other players' cars in an online race (Multiplayer.remoteCars), drawn
// like the player's own (Car.qml) with the same map's sprites, each with its
// name over it in the player's colour. A car near the player's own fades to
// a see-through ghost; one being put back at a checkpoint blinks.
Item {
    id: root

    required property GameController game
    required property Multiplayer race

    // One colour per starting slot, used everywhere the player is shown.
    readonly property var colours: [
        Theme.rgb(255, 150, 50), Theme.rgb(90, 200, 255), Theme.rgb(150, 230, 90),
        Theme.rgb(255, 110, 180), Theme.rgb(255, 220, 70)
    ]
    readonly property var themePrefixes: ["", "beach/", "swamp/", "snow/", "moon/"]
    readonly property string prefix: themePrefixes[Math.max(0, Math.min(4, game.map))]

    visible: race.active

    Repeater {
        model: root.visible ? root.race.remoteCars : []

        Item {
            id: car

            required property var modelData
            readonly property color colour: root.colours[modelData.slot % root.colours.length]
            readonly property bool blink: modelData.respawning && Math.floor(root.game.survivalTime * 8) % 2 === 0

            visible: modelData.side === 0
            opacity: modelData.opacity * (blink ? 0.4 : 1)

            component Wheel: Image {
                required property real px
                required property real py
                required property real angle
                readonly property real radius: root.game.wheelSpriteRadius

                x: px - radius
                y: py - radius
                width: radius * 2
                height: radius * 2
                rotation: angle
                source: "qrc:/assets/" + root.prefix + "wheel.png"
                smooth: false
            }

            Wheel { px: car.modelData.rearX; py: car.modelData.rearY; angle: car.modelData.rearRotation }
            Wheel { px: car.modelData.frontX; py: car.modelData.frontY; angle: car.modelData.frontRotation }

            Image {
                id: body

                readonly property point offset: root.game.carSpriteOffset

                x: car.modelData.x + offset.x
                y: car.modelData.y + offset.y
                width: implicitWidth * root.game.carSpriteScale
                height: implicitHeight * root.game.carSpriteScale
                source: "qrc:/assets/" + root.prefix + "car_body.png"
                smooth: false
                transform: Rotation {
                    origin.x: -body.offset.x
                    origin.y: -body.offset.y
                    angle: car.modelData.rotation
                }
            }

            // The name, in a small tag over the car with a pointer down to it.
            Item {
                x: Math.round(car.modelData.x / 4) * 4
                y: Math.round((car.modelData.y - 150) / 4) * 4

                Rectangle {
                    x: -tag.width / 2 - 12
                    y: -4
                    width: tag.width + 24
                    height: 36
                    color: Theme.rgb(14, 10, 22, 220)
                    border.width: 4
                    border.color: car.colour
                }
                Rectangle {
                    x: -4
                    y: 32
                    width: 8
                    height: 8
                    color: car.colour
                }
                Text {
                    id: tag
                    x: -width / 2
                    y: 6
                    text: car.modelData.name + (car.modelData.finished ? "  FIN" : "")
                    textFormat: Text.PlainText
                    font: Theme.uiFont(11)
                    color: car.colour
                }
            }
        }
    }
}
