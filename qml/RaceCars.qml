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

    visible: race.active

    Repeater {
        model: root.visible ? root.race.remoteCars : []

        Item {
            id: car

            required property var modelData
            readonly property color colour: root.colours[modelData.slot % root.colours.length]
            // The car this player chose in its garage.
            readonly property var look: root.game.carLook(modelData.car || 0, root.game.map)
            readonly property bool blink: modelData.respawning && Math.floor(root.game.survivalTime * 8) % 2 === 0

            visible: modelData.side === 0
            opacity: modelData.opacity * (blink ? 0.4 : 1)

            component Wheel: Image {
                required property real px
                required property real py
                required property real angle
                required property real radius
                required property url sprite
                required property bool inFront

                x: px - radius
                y: py - radius
                width: radius * 2
                height: radius * 2
                rotation: angle
                source: sprite
                z: inFront ? 2 : 0
                smooth: false
            }

            Wheel {
                px: car.modelData.rearX
                py: car.modelData.rearY
                angle: car.modelData.rearRotation
                radius: car.look.wheelRadius
                sprite: car.look.wheel
                inFront: car.look.wheelsInFront
            }
            Wheel {
                px: car.modelData.frontX
                py: car.modelData.frontY
                angle: car.modelData.frontRotation
                radius: car.look.wheelRadius
                sprite: car.look.wheel
                inFront: car.look.wheelsInFront
            }

            Image {
                id: body

                readonly property point offset: Qt.point(car.look.offsetX, car.look.offsetY)

                x: car.modelData.x + offset.x
                y: car.modelData.y + offset.y
                z: 1
                width: implicitWidth * car.look.scale
                height: implicitHeight * car.look.scale
                source: car.look.body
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
