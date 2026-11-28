import QtQuick
import HillClimb

// Rain over Swampy Vibe, in pixel art on the 4 px grid the ground uses. Each
// drop is a short streak of pixels stepping down and to the left as it falls,
// slanted by the wind. Small, faint drops further away fall slower and drift
// less as the camera moves than the bigger, brighter near ones. Where drops
// land, little two-frame splashes kick up off the ground.
Item {
    id: root

    required property GameController game
    property real time: 0

    readonly property real camX: game.cameraX
    readonly property real wind: 0.28  // sideways pixels per pixel of fall

    visible: game.map === 2

    function snap(v) { return Math.round(v / 4) * 4 }
    // A fixed pseudo-random number in [0, 1) for a drop and a purpose.
    function rnd(i, k) {
        const s = Math.sin(i * 127.1 + k * 311.7) * 43758.5453
        return s - Math.floor(s)
    }
    function wrap(v, span) { return ((v % span) + span) % span }

    // A light grey-blue wash over the scene: the gloom of a downpour.
    Rectangle {
        anchors.fill: parent
        color: Theme.rgb(40, 54, 64, 40)
    }

    // A drop: a streak of `steps` pixels, each 4 wide and `pixel` tall, every
    // one a pixel further left than the one above.
    component Drop: Item {
        id: drop

        required property int index
        property int depthLayer: 0      // 0 far, 1 near
        property int steps: 2
        property real pixel: 6
        property real speed: 900        // px/s down
        property real parallax: 0.6     // drift against the camera
        property color colour: "white"

        readonly property real span: root.height + 80
        readonly property real fall: root.wrap(root.time * speed + root.rnd(index, 1 + depthLayer) * span, span) - 60
        readonly property real across: root.width + 80

        x: root.snap(root.wrap(root.rnd(index, 3 + depthLayer) * across - root.camX * parallax - fall * root.wind, across) - 40)
        y: root.snap(fall)

        Repeater {
            model: drop.steps

            Rectangle {
                required property int index

                x: -index * 4
                y: index * drop.pixel
                width: 4
                height: drop.pixel
                color: drop.colour
            }
        }
    }

    // Far drops: small, faint and slower.
    Repeater {
        model: 130

        Drop {
            depthLayer: 0
            steps: 2
            pixel: 4
            speed: 820 + 160 * root.rnd(index, 7)
            parallax: 0.55
            colour: Theme.rgb(160, 188, 182, 150)
        }
    }

    // Near drops: longer and brighter.
    Repeater {
        model: 150

        Drop {
            depthLayer: 1
            steps: 3
            pixel: 8
            speed: 1350 + 250 * root.rnd(index, 8)
            parallax: 1.0
            colour: Theme.rgb(206, 230, 224, 210)
        }
    }

    // Splashes where drops land: a pixel kicked up on either side, which
    // spreads out on the second frame and is gone.
    Repeater {
        model: 40

        Item {
            id: splash

            required property int index
            readonly property real period: 0.42 + 0.12 * root.rnd(index, 9)
            readonly property real t: root.time + root.rnd(index, 10) * period
            readonly property int round: Math.floor(t / period)
            readonly property real phase: (t - round * period) / period
            readonly property real at: root.snap(root.rnd(index * 131 + round, 11) * root.width)
            readonly property real ground: root.visible ? root.snap(root.game.groundScreenY(at)) : -100
            readonly property bool second: phase > 0.16

            visible: phase < 0.32 && ground > 0 && ground < root.height
            x: at
            y: ground

            Rectangle { x: -4; y: -4; width: 4; height: 4; color: Theme.rgb(196, 222, 214, 180); visible: !splash.second }
            Rectangle { x: splash.second ? -16 : -8; y: splash.second ? -8 : -12; width: 4; height: 4; color: Theme.rgb(196, 222, 214, 160) }
            Rectangle { x: splash.second ? 8 : 0; y: splash.second ? -8 : -12; width: 4; height: 4; color: Theme.rgb(196, 222, 214, 160) }
        }
    }
}
