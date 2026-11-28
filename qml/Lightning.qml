import QtQuick
import HillClimb

// Swampy Vibe's thunderstorm, in pixel art on the 4 px grid.
//
// Now and then the sky flickers with distant lightning. When a bolt is
// coming for the ground (GameCore::Lightning), the spot is marked for 1.4 s
// first: a faint column of light reaches down to it, the sky darkens and
// flickers, and the ground there crackles, faster as the strike nears. Then
// a jagged bolt cracks down onto the spot, the screen flashes white and
// sparks fly. If it hit the car, the car fizzes with sparks until the run
// ends.
Item {
    id: root

    required property GameController game
    property real time: 0

    readonly property int phase: game.lightningPhase
    readonly property real t: game.lightningTime
    readonly property point at: game.lightningPoint
    readonly property real progress: phase === 1 ? Math.min(1, t / game.lightningWarning) : 0

    visible: game.map === 2

    function snap(v) { return Math.round(v / 4) * 4 }
    function rnd(i, k) {
        const s = Math.sin(i * 127.1 + k * 311.7) * 43758.5453
        return s - Math.floor(s)
    }

    // Distant lightning: every 6-12 s the sky flickers twice.
    readonly property int stormBeat: Math.floor(time / 9)
    readonly property real stormAt: stormBeat * 9 + rnd(stormBeat, 1) * 6
    readonly property real sinceStorm: time - stormAt
    readonly property bool distantFlash: (sinceStorm > 0 && sinceStorm < 0.07) || (sinceStorm > 0.16 && sinceStorm < 0.24)

    Rectangle {
        anchors.fill: parent
        color: Theme.rgb(210, 225, 255)
        opacity: root.distantFlash && root.phase === 0 ? 0.12 : 0
    }

    // A bolt is coming: the sky darkens as it nears and flickers.
    Rectangle {
        anchors.fill: parent
        color: Theme.rgb(8, 10, 20)
        opacity: root.phase === 1 ? 0.22 * root.progress : 0
    }
    Rectangle {
        anchors.fill: parent
        color: Theme.rgb(210, 225, 255)
        opacity: root.phase === 1 && root.progress > 0.45 && Math.sin(root.t * 55) > 0.93 ? 0.16 : 0
    }

    // ...a faint column of light down to the spot...
    Rectangle {
        visible: root.phase === 1
        x: root.snap(root.at.x) - 12
        y: 0
        width: 24
        height: Math.max(0, root.at.y)
        color: Theme.rgb(190, 215, 255)
        opacity: (0.12 + 0.28 * root.progress) * (Math.sin(root.t * 30) > -0.3 ? 1 : 0.4)
    }

    // ...and the ground there crackles: a ring shrinking onto the spot, and
    // sparks jumping about it.
    Item {
        visible: root.phase === 1
        x: root.snap(root.at.x)
        y: root.snap(root.at.y)

        readonly property real ring: root.snap(96 - 64 * root.progress)
        readonly property int beat: Math.floor(root.t * (12 + 18 * root.progress))

        Rectangle { x: -parent.ring; y: -8; width: 2 * parent.ring; height: 8; color: Theme.rgb(170, 210, 255, 190) }
        Rectangle { x: -parent.ring; y: -16; width: 8; height: 16; color: Theme.rgb(240, 246, 255) }
        Rectangle { x: parent.ring - 8; y: -16; width: 8; height: 16; color: Theme.rgb(240, 246, 255) }

        Repeater {
            model: 10

            Rectangle {
                required property int index
                readonly property int beat: parent.beat

                x: root.snap((root.rnd(beat, index) * 2 - 1) * 48) - 2
                y: -root.snap(8 + root.rnd(beat, index + 10) * 36) - 2
                width: index % 2 === 0 ? 8 : 4
                height: width
                color: index % 3 === 0 ? Theme.rgb(255, 255, 255) : Theme.rgb(150, 205, 255)
            }
        }
    }

    // The bolt: a jagged path of pixels from the top of the screen to the
    // spot, with a fork, a blue glow and a white core.
    Canvas {
        id: bolt

        readonly property var key: root.phase === 2 ? [root.at.x, root.at.y, root.game.lightningCount] : null

        anchors.fill: parent
        visible: root.phase === 2
        opacity: root.phase === 2 ? Math.max(0, 1 - root.t / 0.45) * (Math.sin(root.t * 70) > -0.6 ? 1 : 0.35) : 0
        onKeyChanged: requestPaint()

        function path(id, fromX, fromY, toX, toY, steps, swing) {
            const points = [[fromX, fromY]]
            for (let i = 1; i < steps; ++i) {
                const f = i / steps
                points.push([fromX + (toX - fromX) * f + (root.rnd(id, i) * 2 - 1) * swing * (1 - f * 0.7),
                             fromY + (toY - fromY) * f])
            }
            points.push([toX, toY])
            return points
        }
        function stroke(ctx, points, size, colour) {
            ctx.fillStyle = colour
            for (let i = 1; i < points.length; ++i) {
                const ax = points[i - 1][0], ay = points[i - 1][1]
                const bx = points[i][0], by = points[i][1]
                const n = Math.max(1, Math.ceil(Math.hypot(bx - ax, by - ay) / 4))
                for (let k = 0; k <= n; ++k) {
                    const x = root.snap(ax + (bx - ax) * k / n)
                    const y = root.snap(ay + (by - ay) * k / n)
                    ctx.fillRect(x - size / 2, y - size / 2, size, size)
                }
            }
        }

        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            if (!key)
                return
            const id = root.game.lightningCount
            const x = root.at.x, y = root.at.y
            const main = path(id, x + (root.rnd(id, 40) * 2 - 1) * 120, -20, x, y, 12, 70)
            const forkAt = main[4]
            const fork = path(id + 500, forkAt[0], forkAt[1], forkAt[0] + (root.rnd(id, 41) > 0.5 ? 1 : -1) * 160,
                              forkAt[1] + (y - forkAt[1]) * 0.45, 5, 30)
            stroke(ctx, main, 16, "rgba(140, 180, 255, 0.55)")
            stroke(ctx, fork, 12, "rgba(140, 180, 255, 0.45)")
            stroke(ctx, main, 8, "#ffffff")
            stroke(ctx, fork, 4, "#e8f0ff")
        }
    }

    // The flash, and sparks bursting out of the ground where it landed.
    Rectangle {
        anchors.fill: parent
        color: "white"
        opacity: root.phase === 2 ? Math.max(0, 0.6 * (1 - root.t / 0.25)) : 0
    }
    Repeater {
        model: 12

        Rectangle {
            required property int index
            readonly property real angle: Math.PI * (0.1 + 0.8 * index / 11)
            readonly property real speed: 260 + 200 * root.rnd(index, root.game.lightningCount)

            visible: root.phase === 2 && root.t < 0.4
            x: root.snap(root.at.x - Math.cos(angle) * speed * root.t) - width / 2
            y: root.snap(root.at.y - Math.sin(angle) * speed * root.t + 900 * root.t * root.t) - height
            width: index % 3 === 0 ? 8 : 4
            height: width
            color: index % 2 === 0 ? Theme.rgb(255, 250, 200) : Theme.rgb(160, 210, 255)
        }
    }

    // A car that was hit fizzes with sparks.
    Item {
        visible: root.game.struck
        x: root.game.chassisPos.x
        y: root.game.chassisPos.y

        readonly property int beat: Math.floor(root.time * 24)

        Repeater {
            model: 10

            Rectangle {
                required property int index
                readonly property int beat: parent.beat

                x: root.snap((root.rnd(beat, index) * 2 - 1) * 130) - 2
                y: root.snap(-30 - root.rnd(beat, index + 20) * 110) - 2
                width: index % 3 === 0 ? 8 : 4
                height: width
                color: index % 2 === 0 ? Theme.rgb(255, 245, 160) : Theme.rgb(170, 215, 255)
            }
        }
    }
}
