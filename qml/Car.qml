import QtQuick
import HillClimb

Item {
    id: root

    required property GameController game

    // The car being driven (the garage's, or the ambulance in rescue mode),
    // dressed for this map (GameController::carLook).
    readonly property var look: game.carLook(game.drivenCar, game.map)
    // The siren's clock: it flashes while driving, not while paused.
    property real sirenTime: 0

    NumberAnimation on sirenTime {
        from: 0
        to: 600
        duration: 600000
        loops: Animation.Infinite
        running: root.look.siren.length > 0 && !root.game.paused
    }

    component Wheel: Image {
        required property point position
        required property real angle
        readonly property real radius: root.look.wheelRadius

        x: position.x - radius
        y: position.y - radius
        z: root.look.wheelsInFront ? 2 : 0
        width: radius * 2
        height: radius * 2
        rotation: angle
        source: root.look.wheel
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

        readonly property point offset: Qt.point(root.look.offsetX, root.look.offsetY)

        x: root.game.chassisPos.x + offset.x
        y: root.game.chassisPos.y + offset.y
        z: 1
        width: implicitWidth * root.look.scale
        height: implicitHeight * root.look.scale
        source: root.look.body
        smooth: false
        transform: Rotation {
            origin.x: -body.offset.x
            origin.y: -body.offset.y
            angle: root.game.chassisRotation
        }

        // The siren's lamps, in the body sprite's pixels. Every 0.6 s the
        // red lamps strobe, then the white ones (wig-wag); the beacon on the
        // cab double-flashes in each half. A lit lamp glows past its edges in
        // 4 px steps, like the rest of the pixel art.
        Item {
            scale: root.look.scale
            transformOrigin: Item.TopLeft

            Repeater {
                model: root.look.siren

                Item {
                    id: lamp

                    required property var modelData
                    readonly property string kind: modelData.kind
                    readonly property real phase: (root.sirenTime % 0.6) / 0.6
                    readonly property real half: (phase % 0.5) * 2
                    readonly property bool lit: kind === "beacon"
                        ? half < 0.22 || (half > 0.36 && half < 0.58)
                        : (kind === "red") === (phase < 0.5) && Math.floor(phase * 16) % 2 === 0
                    readonly property color glow: kind === "white" ? Theme.rgb(255, 250, 225) : Theme.rgb(255, 60, 50)

                    x: modelData.x
                    y: modelData.y
                    width: modelData.width
                    height: modelData.height
                    visible: lit

                    // The glow, two steps out...
                    Rectangle {
                        x: -24
                        y: -24
                        width: lamp.width + 48
                        height: lamp.height + 48
                        color: lamp.glow
                        opacity: lamp.kind === "beacon" ? 0.22 : 0.14
                    }
                    Rectangle {
                        x: -12
                        y: -12
                        width: lamp.width + 24
                        height: lamp.height + 24
                        color: lamp.glow
                        opacity: lamp.kind === "beacon" ? 0.4 : 0.28
                    }
                    // ...and the lamp itself, lit, with a hot centre.
                    Rectangle {
                        anchors.fill: parent
                        color: lamp.glow
                        opacity: 0.85
                    }
                    Rectangle {
                        x: 8
                        y: 8
                        width: lamp.width - 16
                        height: lamp.height - 16
                        color: Theme.rgb(255, 255, 240)
                    }
                    // The beacon throws flashes of light out sideways.
                    Repeater {
                        model: lamp.kind === "beacon" ? 2 : 0

                        Rectangle {
                            required property int index
                            x: index === 0 ? -120 : lamp.width + 8
                            y: lamp.height / 2 - 6
                            width: 112
                            height: 12
                            color: lamp.glow
                            opacity: 0.3
                        }
                    }
                }
            }
        }
    }
}
