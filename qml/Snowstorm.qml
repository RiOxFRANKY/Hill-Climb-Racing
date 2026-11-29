import QtQuick
import HillClimb

// Snowstorms on Arctic Elegance. Storm fronts come and go: the first about
// 12 s in, each building up over 5 s, raging for 24-36 s, then dying away
// over 6 s, with 20-40 s of light snow between them. In a storm, pixel-art
// snow blows across the screen on the wind, and the snow closes in around
// the car (shaders/snowstorm.frag) until, at its height, none of the ground
// can be seen: only the car, drawn over the snow. What lies ahead, a cliff,
// a lake, is hidden until the car is on it. Only headlights (fitted in the
// garage, once it is built) cut a beam through it and show the ground ahead.
Item {
    id: root

    required property GameController game
    property real time: 0
    property bool headlights: false
    // The storm is drawn in two layers: behind the car the snow that hides
    // the ground and the far flakes, and in front of it the near flakes.
    property bool front: false

    readonly property real camX: game.cameraX
    readonly property bool active: game.map === 3
    // 0.1 between storms (light snow), up to 1 at a storm's height.
    readonly property real level: active ? stormLevel(time) : 0

    visible: active

    function rnd(i, k) {
        const s = Math.sin(i * 127.1 + k * 311.7) * 43758.5453
        return s - Math.floor(s)
    }
    function wrap(v, span) { return ((v % span) + span) % span }
    function snap(v) { return Math.round(v / 4) * 4 }
    function smooth(t) {
        const c = Math.min(Math.max(t, 0), 1)
        return c * c * (3 - 2 * c)
    }

    function stormLevel(t) {
        const calm = 0.1
        let start = 12
        for (let i = 0; i < 1000; ++i) {
            const build = 5
            const length = 24 + 12 * rnd(i, 1)
            const fade = 6
            const end = start + build + length + fade
            if (t < start)
                return calm
            if (t < end) {
                const into = t - start
                const strength = into < build ? smooth(into / build)
                               : into < build + length ? 1
                               : 1 - smooth((into - build - length) / fade)
                // Gusts: the storm swells and slackens a little as it blows.
                const gust = 0.9 + 0.1 * Math.sin(t * 0.9 + i) * Math.sin(t * 0.37 + 2 * i)
                return calm + (1 - calm) * strength * gust
            }
            start = end + 20 + 20 * rnd(i, 2)
        }
        return calm
    }

    // A flake: a pixel of snow and a short trail behind it, blown left and
    // down. Far flakes are smaller, dimmer and slower, and drift less as the
    // camera moves; more of them fly the stronger the storm.
    component Flake: Item {
        id: flake

        required property int index
        property int count: 1
        property int depthLayer: 0
        property real pixel: 4
        property int trail: 2
        property real speedX: 900
        property real speedY: 260
        property real parallax: 0.5
        property real brightness: 0.8

        readonly property real across: root.width + 120
        readonly property real span: root.height + 80
        readonly property real flyX: root.time * speedX * (0.8 + 0.4 * root.rnd(index, 4 + depthLayer))
        readonly property real flyY: root.time * speedY * (0.8 + 0.4 * root.rnd(index, 6 + depthLayer))

        visible: index < count * (0.12 + 0.88 * root.level)
        x: root.snap(root.wrap(root.rnd(index, 1 + depthLayer) * across - flyX - root.camX * parallax, across) - 60)
        y: root.snap(root.wrap(root.rnd(index, 2 + depthLayer) * span + flyY + 14 * Math.sin(root.time * 3 + index), span) - 40)
        opacity: brightness

        Repeater {
            model: flake.trail + 1

            Rectangle {
                required property int index
                x: index * flake.pixel
                y: -index * flake.pixel * 0.25
                width: flake.pixel
                height: flake.pixel
                color: "white"
                opacity: 1 - index / (flake.trail + 1)
            }
        }
    }

    // Far snow, under the closing-in snow.
    Repeater {
        model: root.front ? 0 : 140

        Flake {
            count: 140
            depthLayer: 0
            pixel: 4
            trail: 1
            speedX: 700
            speedY: 180
            parallax: 0.35
            brightness: 0.55
        }
    }

    ShaderEffect {
        anchors.fill: parent
        visible: !root.front && root.level > 0.02

        property size size: Qt.size(width, height)
        property point carPos: root.game.chassisPos
        property real carAngle: root.game.chassisRotation * Math.PI / 180
        property real level: root.level
        property real lights: root.headlights ? 1 : 0
        property real time: root.time
        property color fogColor: Theme.rgb(150, 166, 190)

        fragmentShader: "qrc:/shaders/snowstorm.frag.qsb"
    }

    // Near snow, over the car: bigger, brighter and faster.
    Repeater {
        model: root.front ? 70 : 0

        Flake {
            count: 70
            depthLayer: 1
            pixel: 8
            trail: 2
            speedX: 1400
            speedY: 340
            parallax: 0.8
            brightness: 0.9
        }
    }
}
