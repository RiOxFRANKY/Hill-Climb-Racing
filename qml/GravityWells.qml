import QtQuick
import HillClimb

// The Real Excursion's gravity wells (TerrainManager::gravityWellAt), where
// gravity rises to twice the real figure, in pixel art. Main.qml uses three
// parts:
//  - "field", drawn behind the ground so the ground cuts it off: a violet
//    haze rising from the ground, glowing edges with light running down
//    them, rows of chevrons and streaks all falling fast.
//  - "ground", over the ground: a pulsing glow along the surface.
//  - "label", with the HUD: "GRAVITY WELL" while the car is in one.
Item {
    id: root

    required property GameController game
    property string part: "field"

    readonly property real time: game.survivalTime
    readonly property var wells: visible ? game.gravityWells : []

    visible: game.map === 4

    function snap(v) { return Math.round(v / 4) * 4 }
    function rnd(i, k) {
        const s = Math.sin(i * 127.1 + k * 311.7) * 43758.5453
        return s - Math.floor(s)
    }

    // ---- The field ----
    Repeater {
        model: root.part === "field" ? root.wells : []

        Item {
            id: field

            required property var modelData
            required property int index
            readonly property real fromX: modelData.fromX
            readonly property real toX: modelData.toX
            // The part on screen, for the falling pieces.
            readonly property real shownFrom: Math.max(fromX, -40)
            readonly property real shownTo: Math.min(toX, 1960)
            readonly property real seed: Math.floor((fromX + root.game.cameraX) / 80)

            // The haze, thickening towards the ground.
            Rectangle {
                x: field.fromX
                width: field.toX - field.fromX
                height: 1080
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Theme.rgb(120, 60, 230, 0) }
                    GradientStop { position: 0.45; color: Theme.rgb(120, 60, 230, 40) }
                    GradientStop { position: 1.0; color: Theme.rgb(150, 80, 255, 120) }
                }
            }

            // Rows of chevrons pointing down, falling.
            Repeater {
                model: Math.max(0, Math.floor((field.shownTo - field.shownFrom) / 240)) * 8

                Item {
                    id: chevron

                    required property int index
                    readonly property int column: Math.floor(index / 8)
                    readonly property int row: index % 8
                    readonly property real fall: (root.time * 150 + row * 140 + column * 70) % 1120 - 40

                    x: root.snap(field.shownFrom + 120 + column * 240)
                    y: root.snap(fall)
                    opacity: Math.min(1, fall / 500) * 0.65

                    Repeater {
                        model: 5
                        Rectangle {
                            required property int index
                            x: (index - 2) * 8 - 4
                            y: -Math.abs(index - 2) * 8
                            width: 8
                            height: 8
                            color: Theme.rgb(206, 160, 255)
                        }
                    }
                }
            }

            // Streaks falling fast.
            Repeater {
                model: Math.max(0, Math.floor((field.shownTo - field.shownFrom) / 64))

                Rectangle {
                    required property int index
                    readonly property real speed: 500 + 500 * root.rnd(field.seed + index, 1)
                    readonly property real length: root.snap(24 + 40 * root.rnd(field.seed + index, 2))

                    x: root.snap(field.shownFrom + (field.shownTo - field.shownFrom) * root.rnd(field.seed + index, 3))
                    y: root.snap((root.time * speed + 1080 * root.rnd(field.seed + index, 4)) % 1160 - 80)
                    width: 4
                    height: length
                    color: Theme.rgb(230, 200, 255)
                    opacity: 0.45
                }
            }

            // The edges: a glowing post at each side with light running down it.
            Repeater {
                model: 2

                Item {
                    required property int index
                    x: root.snap(index === 0 ? field.fromX : field.toX - 8)

                    Rectangle {
                        x: -4
                        width: 16
                        height: 1080
                        color: Theme.rgb(150, 80, 255, 50)
                    }
                    Rectangle {
                        width: 8
                        height: 1080
                        color: Theme.rgb(170, 110, 255, 110)
                    }
                    Repeater {
                        model: 24
                        Rectangle {
                            required property int index
                            y: root.snap((root.time * 320 + index * 48) % 1152 - 48)
                            width: 8
                            height: 24
                            color: Theme.rgb(236, 214, 255)
                            opacity: 0.8
                        }
                    }
                }
            }
        }
    }

    // ---- The glow along the ground ----
    Repeater {
        model: root.part === "ground" ? root.wells : []

        Item {
            id: glow

            required property var modelData
            readonly property real fromX: Math.max(modelData.fromX, -16)
            readonly property real toX: Math.min(modelData.toX, 1936)
            readonly property real pulse: 0.85 + 0.15 * Math.sin(root.time * 6)

            Repeater {
                model: Math.max(0, Math.ceil((glow.toX - glow.fromX) / 16))

                Item {
                    required property int index
                    readonly property real sx: glow.fromX + index * 16
                    readonly property real gy: (glow.modelData.fromX, root.game.groundScreenY(sx + 8))
                    // Fades in over the first and last 2 m, like the gravity.
                    readonly property real edge: Math.min(1, (sx - glow.modelData.fromX) / 160, (glow.modelData.toX - sx) / 160)

                    x: sx
                    y: root.snap(gy)
                    opacity: Math.max(0, edge) * glow.pulse

                    Rectangle {
                        y: -48
                        width: 16
                        height: 48
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: Theme.rgb(170, 110, 255, 0) }
                            GradientStop { position: 1.0; color: Theme.rgb(170, 110, 255, 140) }
                        }
                    }
                    // A bright line along the surface itself.
                    Rectangle {
                        y: -4
                        width: 16
                        height: 8
                        color: Theme.rgb(226, 196, 255)
                    }
                    Rectangle {
                        y: 4
                        width: 16
                        height: 8
                        color: Theme.rgb(150, 90, 240, 150)
                    }
                }
            }
        }
    }

    // ---- The label ----
    Item {
        id: label

        visible: root.part === "label" && root.game.gravityWell > 0.3 && !root.game.gameOver
        // Below the zone banner (ZoneBanner.qml).
        x: 960
        y: 196

        readonly property color tint: Math.floor(root.time * 4) % 2 === 0 ? Theme.rgb(220, 180, 255) : Theme.rgb(180, 120, 255)

        ShadowText {
            x: -400
            width: 800
            height: 48
            text: "GRAVITY WELL  " + root.game.gravityWellScale + "G"
            font: Theme.pixelFont(16)
            color: label.tint
            shadowColor: Theme.rgb(20, 6, 40, 240)
            shadowX: 3
            shadowY: 3
        }

        // A pixel chevron pointing down at each side, bobbing.
        Repeater {
            model: 2

            Item {
                required property int index
                x: index === 0 ? -300 : 300
                y: 24 + 4 * (Math.floor(root.time * 6) % 2)

                Repeater {
                    model: 5
                    Rectangle {
                        required property int index
                        x: (index - 2) * 8 - 4
                        y: -Math.abs(index - 2) * 8
                        width: 8
                        height: 8
                        color: label.tint
                    }
                }
            }
        }
    }
}
