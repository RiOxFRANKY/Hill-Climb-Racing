import QtQuick
import HillClimb

// The Real Excursion's asteroids (Core::GameCore::updateAsteroids), in pixel
// art on the ground's 4 px grid. Each rock tumbles down out of the sky
// a glowing, smoking trail, while the spot it will hit is marked on the
// ground: a shadow that grows as it comes, and corner brackets that blink
// faster and faster. When it lands there is a fireball, a ring of moon dust,
// puffs of dust and chips of rock thrown high in the low gravity, and a
// dark scorch that fades.
Item {
    id: root

    required property GameController game

    visible: game.map === 4

    function snap(v) { return Math.round(v / 4) * 4 }
    function rnd(i, k) {
        const s = Math.sin(i * 127.1 + k * 311.7) * 43758.5453
        return s - Math.floor(s)
    }

    Repeater {
        model: root.visible ? root.game.asteroids : []

        Item {
            id: rock

            required property var modelData
            required property int index
            readonly property real r: modelData.radius
            readonly property real p: modelData.progress
            readonly property real t: modelData.impact
            readonly property real life: root.game.asteroidImpact
            readonly property bool landed: modelData.landed
            readonly property real seed: modelData.sprite * 13 + Math.floor(modelData.toX / 97)

            // The mark on the ground where it will land.
            Item {
                visible: !rock.landed
                x: rock.modelData.toX
                y: rock.modelData.toY

                // A shadow that grows as the rock comes down.
                Rectangle {
                    readonly property real w: rock.r * (0.8 + 1.4 * rock.p)
                    x: -w
                    y: -w * 0.18
                    width: w * 2
                    height: w * 0.36
                    radius: height / 2
                    color: "black"
                    opacity: 0.12 + 0.35 * rock.p
                }

                // Corner brackets, blinking faster as it nears.
                Repeater {
                    model: 4

                    Item {
                        required property int index
                        readonly property real reach: rock.r * 1.25 + 8
                        readonly property bool onRight: index % 2 === 1
                        readonly property bool onLower: index >= 2
                        readonly property bool on: Math.floor(rock.p * (3 + 14 * rock.p * rock.p) * 2) % 2 === 0

                        visible: on
                        x: root.snap(onRight ? reach : -reach)
                        y: root.snap(onLower ? 12 : -12 - rock.r * 0.5)

                        Rectangle {
                            x: parent.onRight ? -16 : 0
                            width: 16
                            height: 4
                            color: Theme.rgb(255, 120, 40)
                        }
                        Rectangle {
                            x: parent.onRight ? -4 : 0
                            y: parent.onLower ? -12 : 0
                            width: 4
                            height: 16
                            color: Theme.rgb(255, 120, 40)
                        }
                    }
                }
            }

            // Its trail: glowing hot just behind it, then smoke spreading out.
            Repeater {
                model: rock.landed ? 0 : 12

                Rectangle {
                    required property int index
                    readonly property bool hot: index < 3
                    readonly property real back: rock.r * 0.55 + index * (16 + rock.r * 0.2)
                    readonly property real wobble: (root.rnd(rock.seed + index, 3) - 0.5) * rock.r * (0.3 + index * 0.08)
                    readonly property real size: Math.max(4, root.snap(rock.r * (hot ? 0.5 - index * 0.08 : 0.25 + index * 0.03)))

                    x: root.snap(rock.modelData.x - rock.modelData.dirX * back - rock.modelData.dirY * wobble) - size / 2
                    y: root.snap(rock.modelData.y - rock.modelData.dirY * back + rock.modelData.dirX * wobble) - size / 2
                    width: size
                    height: size
                    color: index === 0 ? Theme.rgb(255, 236, 170)
                         : hot ? Theme.rgb(255, 150, 60)
                         : Theme.rgb(150, 146, 142)
                    opacity: hot ? 0.9 : 0.7 * (1 - index / 12)
                }
            }

            // The rock itself, tumbling.
            Image {
                readonly property real size: rock.r * 2 / 0.85

                visible: !rock.landed
                x: rock.modelData.x - size / 2
                y: rock.modelData.y - size / 2
                width: size
                height: size
                source: "qrc:/assets/moon/asteroid_" + (rock.modelData.sprite + 1) + ".png"
                rotation: rock.modelData.angle
                smooth: false
            }

            // The impact.
            Item {
                visible: rock.landed
                x: rock.modelData.toX
                y: rock.modelData.toY

                // A scorched patch on the ground.
                Rectangle {
                    readonly property real w: rock.r * 1.6
                    x: -w
                    y: -w * 0.12
                    width: w * 2
                    height: w * 0.24
                    radius: height / 2
                    color: Theme.rgb(30, 28, 32)
                    opacity: 0.7 * (1 - rock.t / rock.life)
                }

                // The fireball: orange, with a white-hot heart, swelling and fading fast.
                Rectangle {
                    readonly property real w: rock.r * (2.2 + 2.0 * rock.t / 0.3)
                    visible: rock.t < 0.3
                    x: -w / 2
                    y: -w * 0.6
                    width: w
                    height: w
                    radius: w / 2
                    color: Theme.rgb(255, 140, 50)
                    opacity: 0.9 * (1 - rock.t / 0.3)
                }
                Rectangle {
                    readonly property real w: rock.r * (1.4 + rock.t / 0.2)
                    visible: rock.t < 0.2
                    x: -w / 2
                    y: -w * 0.55
                    width: w
                    height: w
                    radius: w / 2
                    color: Theme.rgb(255, 240, 200)
                    opacity: 1 - rock.t / 0.2
                }

                // A ring of dust racing out along the ground.
                Rectangle {
                    readonly property real w: rock.r * (1.2 + 7 * rock.t)
                    x: -w
                    y: -w * 0.2
                    width: w * 2
                    height: w * 0.4
                    radius: height / 2
                    color: "transparent"
                    border.width: 8
                    border.color: Theme.rgb(110, 102, 96)
                    opacity: 0.85 * (1 - rock.t / rock.life)
                }

                // Puffs of dust and chips of rock thrown up, arcing back
                // down slowly in the low gravity.
                Repeater {
                    model: 18

                    Rectangle {
                        required property int index
                        readonly property bool chip: index >= 11
                        readonly property real spread: (root.rnd(rock.seed + index, 1) - 0.5) * 2.4
                        readonly property real speed: (chip ? 560 : 300) * (0.6 + 0.6 * root.rnd(rock.seed + index, 2))
                        readonly property real vx: Math.sin(spread) * speed
                        readonly property real vy: Math.cos(spread) * speed
                        readonly property real size: chip ? root.snap(8 + 6 * root.rnd(rock.seed + index, 4))
                                                          : root.snap(16 + 20 * root.rnd(rock.seed + index, 4))

                        x: root.snap(vx * rock.t) - size / 2
                        y: root.snap(-vy * rock.t + 0.5 * 390 * rock.t * rock.t) - size / 2
                        width: size
                        height: size
                        color: chip ? Theme.rgb(50, 44, 42) : Theme.rgb(126, 116, 106)
                        opacity: (chip ? 1 : 0.8) * Math.max(0, 1 - rock.t / rock.life)
                    }
                }
            }
        }
    }
}
