import QtQuick
import HillClimb

// The Real Excursion's asteroids (Core::GameCore::updateAsteroids), in pixel
// art on the ground's 4 px grid. Each rock tumbles down out of the sky with
// a glowing, smoking trail, while the spot it will hit is marked on the
// ground: a shadow that grows as it comes, and corner brackets that blink
// faster and faster.
//
// When it hits there is a white flash with a starburst, then a fireball of
// puffs that cool from white through yellow, orange and red to smoke and
// drift up. The rock breaks into chunks that arc out slowly in the low
// gravity and come to rest on the ground. Sparks fly. Moon dust rolls out
// along the ground both ways, following its slope. A crater is left,
// glowing at first, that fades. Impacts near the car shake the view
// (shake, used by Main.qml) and light up the screen for a moment.
Item {
    id: root

    required property GameController game

    // The car, on screen: what "near" means for the shake and flash.
    readonly property real carX: (game.rearWheelPos.x + game.frontWheelPos.x) / 2
    readonly property real life: game.asteroidImpact
    readonly property real gravity: 390  // moon gravity, px/s²

    // How hard the view shakes, in px, and the shake itself.
    readonly property real shakeAmount: {
        if (!visible)
            return 0
        let amount = 0
        for (const a of game.asteroids) {
            if (!a.landed || a.impact > 0.55)
                continue
            const near = Math.max(0.3, 1 - Math.abs(a.toX - carX) / 1600)
            const size = a.hitCar ? 24 : 16 * a.radius / 70
            amount = Math.max(amount, size * near * Math.pow(1 - a.impact / 0.55, 2))
        }
        return amount
    }
    readonly property point shake: Qt.point(snap2(shakeAmount * Math.sin(game.survivalTime * 71)),
                                            snap2(shakeAmount * Math.sin(game.survivalTime * 89 + 1.7)))
    // A moment of light over the screen as a rock hits.
    readonly property real flash: {
        if (!visible)
            return 0
        let amount = 0
        for (const a of game.asteroids) {
            if (!a.landed || a.impact > 0.12)
                continue
            const near = Math.max(0.35, 1 - Math.abs(a.toX - carX) / 1600)
            amount = Math.max(amount, 0.3 * near * (1 - a.impact / 0.12))
        }
        return amount
    }

    visible: game.map === 4

    function snap(v) { return Math.round(v / 4) * 4 }
    function snap2(v) { return Math.round(v / 2) * 2 }
    function rnd(i, k) {
        const s = Math.sin(i * 127.1 + k * 311.7) * 43758.5453
        return s - Math.floor(s)
    }
    function easeOut(t) {
        const c = Math.min(Math.max(t, 0), 1)
        return 1 - Math.pow(1 - c, 3)
    }
    // The fireball's palette, stepped like pixel art rather than blended:
    // white-hot, yellow, orange, red, then smoke.
    function fire(p) {
        return p < 0.12 ? Theme.rgb(255, 250, 230)
             : p < 0.3 ? Theme.rgb(255, 222, 100)
             : p < 0.55 ? Theme.rgb(255, 140, 50)
             : p < 0.8 ? Theme.rgb(196, 62, 38)
             : Theme.rgb(78, 72, 76)
    }
    // The same, a step lighter, for the puffs' lit side.
    function fireLight(p) {
        return p < 0.3 ? Theme.rgb(255, 252, 240)
             : p < 0.55 ? Theme.rgb(255, 196, 90)
             : p < 0.8 ? Theme.rgb(238, 108, 56)
             : Theme.rgb(112, 106, 110)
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
            readonly property bool landed: modelData.landed
            readonly property bool onGround: !modelData.hitCar
            readonly property real seed: modelData.sprite * 13 + Math.floor(modelData.toX / 97)
            // Where it hit, on screen: the ground's surface below its centre,
            // or the rock's centre where it hit the car.
            readonly property real cx: modelData.toX
            readonly property real cy: landed && onGround ? (modelData.toY, root.game.groundScreenY(cx)) : modelData.toY
            // The ground's slope there, in degrees, for the crater.
            readonly property real slope: landed && onGround
                ? (modelData.toY, Math.atan2(root.game.groundScreenY(cx + 48) - root.game.groundScreenY(cx - 48), 96) * 180 / Math.PI)
                : 0
            // Fades everything out over the last half second.
            readonly property real fade: Math.min(1, Math.max(0, (root.life - t) / 0.5))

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

            // ---- The impact ----

            // The crater it leaves, tilted with the ground: a pale lip of
            // thrown-up dust around a dark pit that glows at first.
            Item {
                visible: rock.landed && rock.onGround
                x: rock.cx
                y: rock.cy
                rotation: rock.slope
                opacity: rock.fade

                Rectangle {
                    readonly property real w: root.snap(rock.r * 3.0)
                    x: -w / 2
                    y: -rock.r * 0.34
                    width: w
                    height: root.snap(rock.r * 0.56)
                    radius: height / 2
                    color: Theme.rgb(206, 202, 198)
                }
                Rectangle {
                    readonly property real w: root.snap(rock.r * 2.3)
                    x: -w / 2
                    y: -rock.r * 0.2
                    width: w
                    height: root.snap(rock.r * 0.4)
                    radius: height / 2
                    color: Theme.rgb(44, 40, 48)
                }
                Rectangle {
                    readonly property real w: root.snap(rock.r * 1.6)
                    x: -w / 2
                    y: -rock.r * 0.12
                    width: w
                    height: root.snap(rock.r * 0.24)
                    radius: height / 2
                    color: Theme.rgb(255, 120, 40)
                    opacity: Math.max(0, 1 - rock.t / 1.1)
                }
                // Embers flickering in the pit.
                Repeater {
                    model: 6

                    Rectangle {
                        required property int index
                        readonly property real dies: 0.6 + 0.8 * root.rnd(rock.seed + index, 11)

                        visible: rock.t < dies && Math.floor((rock.t + root.rnd(rock.seed + index, 12)) * 14) % 3 !== 0
                        x: root.snap((root.rnd(rock.seed + index, 13) - 0.5) * rock.r * 1.6) - 2
                        y: root.snap(-rock.r * 0.08 - root.rnd(rock.seed + index, 14) * rock.r * 0.1) - 2
                        width: 4
                        height: 4
                        color: index % 2 ? Theme.rgb(255, 214, 90) : Theme.rgb(255, 120, 40)
                    }
                }
            }

            // Moon dust rolling out along the ground both ways, following its
            // slope, and settling. The puffs are drawn solid into one layer
            // that is then faded, so they merge into a single cloud.
            Item {
                id: dust

                visible: rock.landed && rock.onGround
                x: rock.cx - rock.r * 10
                y: rock.cy - rock.r * 6
                width: rock.r * 20
                height: rock.r * 12
                layer.enabled: visible
                opacity: 0.75 * Math.max(0, 1 - rock.t / 1.6)

                Item {
                    x: -dust.x
                    y: -dust.y

                    Repeater {
                        model: dust.visible ? 10 : 0

                        Rectangle {
                            required property int index
                            readonly property int k: index % 5
                            readonly property real side: index < 5 ? -1 : 1
                            readonly property real reach: rock.r * (0.4 + 0.35 * k) + rock.r * (2.6 + 0.9 * k) * (1 - Math.exp(-3.5 * rock.t))
                            readonly property real gx: rock.cx + side * reach
                            readonly property real size: root.snap(rock.r * (0.5 + 0.12 * k) * (0.8 + 1.2 * (1 - Math.exp(-2.5 * rock.t))))

                            x: root.snap(gx) - size / 2
                            y: root.snap((rock.modelData.toY, root.game.groundScreenY(gx)) - size * 0.45 - 14 * rock.t) - size / 2
                            width: size
                            height: size
                            radius: size / 2
                            color: Theme.rgb(158, 152, 148)

                            // Lit from above.
                            Rectangle {
                                x: parent.width * 0.16
                                y: parent.height * 0.08
                                width: root.snap(parent.width * 0.6)
                                height: width
                                radius: width / 2
                                color: Theme.rgb(196, 190, 186)
                            }
                        }
                    }
                }
            }

            // Chunks of the rock, arcing out slowly and coming to rest on the
            // ground. Each is a small copy of one of the rock sprites.
            Repeater {
                model: rock.landed ? 7 : 0

                Image {
                    id: chunk

                    required property int index
                    readonly property real a: (-160 + 140 * root.rnd(rock.seed + index, 21)) * Math.PI / 180
                    readonly property real speed: 200 + 240 * root.rnd(rock.seed + index, 22)
                    readonly property real vx: Math.cos(a) * speed
                    readonly property real up: -Math.sin(a) * speed
                    readonly property real size: root.snap(rock.r * (0.4 + 0.3 * root.rnd(rock.seed + index, 23)))
                    readonly property real startY: rock.cy - rock.r * 0.4
                    // When it lands, as if the ground were level; then the
                    // height is eased to the ground where it really lands.
                    readonly property real landTime: (up + Math.sqrt(up * up + 2 * root.gravity * rock.r * 0.4)) / root.gravity
                    readonly property real flight: Math.min(rock.t, landTime)
                    readonly property real landX: rock.cx + vx * landTime
                    readonly property real restY: rock.onGround ? (rock.modelData.toY, root.game.groundScreenY(landX)) - size * 0.35
                                                                : 1080 + size
                    readonly property real arcY: startY - up * flight + 0.5 * root.gravity * flight * flight
                    readonly property real levelY: rock.cy - size * 0.35

                    visible: rock.t < landTime || rock.onGround
                    x: root.snap(rock.cx + vx * flight) - size / 2
                    y: root.snap(arcY + (restY - levelY) * (flight / landTime)) - size / 2
                    width: size
                    height: size
                    source: "qrc:/assets/moon/asteroid_" + ((rock.modelData.sprite + index) % 4 + 1) + ".png"
                    rotation: (root.rnd(rock.seed + index, 24) - 0.5) * 900 * flight + index * 57
                    smooth: false
                    opacity: rock.fade
                }
            }

            // Sparks: fast, short-lived, each a hot head with a cooler tail.
            Repeater {
                model: rock.landed ? 12 : 0

                Item {
                    required property int index
                    readonly property real a: (-170 + 160 * root.rnd(rock.seed + index, 31)) * Math.PI / 180
                    readonly property real speed: 420 + 420 * root.rnd(rock.seed + index, 32)
                    readonly property real dies: 0.35 + 0.35 * root.rnd(rock.seed + index, 33)

                    function at(time) {
                        return Qt.point(rock.cx + Math.cos(a) * speed * time,
                                        rock.cy - rock.r * 0.3 + Math.sin(a) * speed * time + 0.5 * root.gravity * time * time)
                    }

                    visible: rock.t < dies
                    opacity: 1 - rock.t / dies

                    Rectangle {
                        readonly property point p: parent.at(Math.max(0, rock.t - 0.035))
                        x: root.snap(p.x) - 2
                        y: root.snap(p.y) - 2
                        width: 4
                        height: 4
                        color: Theme.rgb(255, 130, 40)
                    }
                    Rectangle {
                        readonly property point p: parent.at(rock.t)
                        x: root.snap(p.x) - 4
                        y: root.snap(p.y) - 4
                        width: 8
                        height: 8
                        color: Theme.rgb(255, 240, 170)
                    }
                }
            }

            // The fireball: puffs flung out over the hit that cool from
            // white to smoke, then drift up. Each has a lighter top-left for
            // volume. They are drawn solid into one layer that is faded as a
            // whole, so the smoke stays one cloud rather than overlapping discs.
            Item {
                id: fireball

                visible: rock.landed
                x: rock.cx - rock.r * 5
                y: rock.cy - rock.r * 6
                width: rock.r * 10
                height: rock.r * 7.5
                layer.enabled: visible
                opacity: rock.t < 0.7 ? 1 : 0.9 * Math.max(0, 1 - (rock.t - 0.7) / 1.2)

                Item {
                    x: -fireball.x
                    y: -fireball.y

                    Repeater {
                        model: fireball.visible ? 14 : 0

                        Rectangle {
                            id: puff

                            required property int index
                            readonly property real a: (index < 3 ? -90 : -180 + 180 * root.rnd(rock.seed + index, 41)) * Math.PI / 180
                            readonly property real dist: rock.r * (index < 3 ? 0.1 * index : 0.3 + 1.1 * root.rnd(rock.seed + index, 42))
                            readonly property real cools: 0.4 + 0.4 * root.rnd(rock.seed + index, 43)
                            readonly property real age: rock.t / cools
                            readonly property real out: root.easeOut(rock.t / 0.3)
                            readonly property real rise: 50 * Math.max(0, rock.t - 0.2)
                            readonly property real size: root.snap(rock.r * (0.7 + 0.6 * root.rnd(rock.seed + index, 44))
                                                                   * (0.5 + 0.9 * root.easeOut(rock.t / 0.25))
                                                                   * (1 + 0.5 * Math.max(0, rock.t - 0.4)))

                            x: root.snap(rock.cx + Math.cos(a) * dist * out * 1.4) - size / 2
                            y: root.snap(rock.cy - rock.r * 0.4 + Math.sin(a) * dist * out - rise) - size / 2
                            width: size
                            height: size
                            radius: size / 2
                            color: root.fire(age)

                            Rectangle {
                                x: root.snap(puff.width * 0.14)
                                y: root.snap(puff.height * 0.1)
                                width: root.snap(puff.width * 0.58)
                                height: width
                                radius: width / 2
                                color: root.fireLight(puff.age)
                            }
                        }
                    }
                }
            }

            // The first instant: a white-hot core and a starburst of rays.
            Item {
                visible: rock.landed && rock.t < 0.16
                x: rock.cx
                y: rock.cy - rock.r * 0.4
                opacity: 1 - rock.t / 0.16

                Repeater {
                    model: 8

                    Rectangle {
                        required property int index
                        readonly property real length: rock.r * (1.6 + 4 * rock.t / 0.16) * (index % 2 ? 0.6 : 1)
                        x: 0
                        y: -4
                        width: length
                        height: 8
                        color: Theme.rgb(255, 236, 170)
                        transformOrigin: Item.Left
                        rotation: index * 45 + 22.5
                    }
                }
                Rectangle {
                    readonly property real w: root.snap(rock.r * (1.6 + 2 * rock.t / 0.16))
                    x: -w / 2
                    y: -w / 2
                    width: w
                    height: w
                    radius: w / 2
                    color: "white"
                }
            }
        }
    }

    // The flash of light over the whole screen.
    Rectangle {
        anchors.fill: parent
        visible: root.flash > 0
        color: Theme.rgb(255, 236, 200)
        opacity: root.flash
    }
}
