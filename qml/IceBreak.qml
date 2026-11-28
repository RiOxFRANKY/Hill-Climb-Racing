import QtQuick
import HillClimb

// A frozen lake's ice broken by a hard landing (Arctic Elegance), drawn
// over the lake (see Main.qml) in pixel art on the 4 px grid.
//
// Cracks shoot out across the ice from where it was hit, all the way to the
// shores. Around the impact the ice gives way: a hole of open water opens
// out, and chunks of broken ice are flung up, fall back with a splash, then
// float, tilting and bobbing, drifting apart; some slowly go under. Water
// sprays up, rings ripple out across the hole and bubbles rise from the car
// as it sinks into the water below.
Item {
    id: root

    required property GameController game

    readonly property var lake: game.brokenLake
    readonly property var hole: game.iceHole
    readonly property real t: game.iceBreakTime
    readonly property point at: game.iceBreakPoint
    readonly property real carX: game.chassisPos.x

    readonly property real lakeFrom: lake.x ?? 0
    readonly property real lakeTo: (lake.x ?? 0) + (lake.width ?? 0)
    readonly property real holeFrom: hole.x ?? 0
    readonly property real holeTo: (hole.x ?? 0) + (hole.width ?? 0)
    // The hole opens out from the impact over the first 0.2 s.
    readonly property real opened: 1 - Math.pow(1 - Math.min(1, t / 0.2), 3)
    readonly property real openFrom: snap(at.x - (at.x - holeFrom) * opened)
    readonly property real openTo: snap(at.x + (holeTo - at.x) * opened)
    readonly property real water: snap(at.y) + 4   // the open water's surface
    readonly property real slab: 52                // the ice's thickness (LakeIceRows + 1 rows of 4 px)

    function snap(v) { return Math.round(v / 4) * 4 }
    function rnd(i, k) {
        const s = Math.sin(i * 127.1 + k * 311.7) * 43758.5453
        return s - Math.floor(s)
    }

    visible: game.iceBroken && lake.x !== undefined && hole.x !== undefined

    // Cracks running out across the ice to the shores, zigzagging through
    // the sheet, fast at first. A few branch off.
    Canvas {
        id: cracks

        readonly property real reach: Math.min(1, root.t / 0.35)

        anchors.fill: parent
        onReachChanged: requestPaint()
        Connections {
            target: root
            function onAtChanged() { cracks.requestPaint() }
        }

        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            if (!root.visible)
                return
            const top = root.snap(root.at.y)
            for (let k = 0; k < 6; ++k) {
                const dir = k % 2 === 0 ? -1 : 1
                const end = dir < 0 ? root.lakeFrom + 4 : root.lakeTo - 4
                const length = Math.abs(end - root.at.x) * reach * (k < 2 ? 1 : 0.35 + 0.4 * root.rnd(k, 3))
                let y = top + 8 + 4 * Math.floor(root.rnd(k, 1) * 8)
                for (let d = 0; d < length; d += 4) {
                    if (root.rnd(k * 97 + Math.floor(d / 8), 5) < 0.3)
                        y = Math.min(top + root.slab - 8, Math.max(top + 4, y + (root.rnd(k, d) < 0.5 ? -4 : 4)))
                    const x = root.snap(root.at.x + dir * d)
                    if (x >= root.openFrom && x < root.openTo)
                        continue
                    ctx.fillStyle = d % 24 < 4 ? "rgb(240, 250, 255)" : "rgb(70, 118, 168)"
                    ctx.fillRect(x, y, 4, 4)
                    // Now and then a crack runs down through the slab.
                    if (root.rnd(k * 31 + d, 9) < 0.06) {
                        ctx.fillStyle = "rgb(70, 118, 168)"
                        for (let v = top + 4; v < top + root.slab - 4; v += 4)
                            if (root.rnd(d + v, k) < 0.8)
                                ctx.fillRect(x + (root.rnd(v, d) < 0.3 ? 4 : 0), v, 4, 4)
                    }
                }
            }
        }
    }

    // The hole: open water right through the slab where the ice was, with
    // jagged teeth of broken ice at its edges.
    Item {
        x: root.openFrom
        y: root.water - 8
        width: Math.max(0, root.openTo - root.openFrom)
        height: root.slab + 12

        Rectangle {
            y: 4
            width: parent.width
            height: 24
            color: Theme.rgb(46, 118, 148)
        }
        Rectangle {
            y: 28
            width: parent.width
            height: parent.height - 28
            color: Theme.rgb(40, 108, 138)
        }
        // Broken teeth of ice where the slab snapped off.
        Repeater {
            model: 8

            Item {
                required property int index
                readonly property bool onLeft: index < 4
                readonly property int k: index % 4
                readonly property real tall: root.snap(root.slab * (0.35 + 0.6 * root.rnd(index, 31)))

                x: onLeft ? 4 * k : parent.width - 8 - 4 * k
                y: 4 + (onLeft ? 0 : 0)
                width: 8
                height: k === 0 ? root.slab : tall

                Rectangle { anchors.fill: parent; color: Theme.rgb(176, 218, 242) }
                Rectangle { width: parent.width; height: 4; color: Theme.rgb(240, 250, 255) }
                Rectangle { y: parent.height - 4; width: parent.width; height: 4; color: Theme.rgb(110, 164, 210) }
            }
        }
        // The surface, rippling.
        Repeater {
            model: Math.max(0, Math.ceil(parent.width / 8))

            Rectangle {
                required property int index

                x: index * 8
                y: 4 + (Math.sin(root.t * 6 + index * 0.9) > 0.3 ? -4 : 0)
                width: 8
                height: 4
                color: Theme.rgb(110, 164, 210)
            }
        }
    }

    // Rings spreading out across the open water.
    Repeater {
        model: 2

        Rectangle {
            required property int index
            readonly property real phase: ((root.t + index * 0.5) % 1.0) / 1.0

            visible: root.t > 0.15
            opacity: 1 - phase
            x: root.snap(Math.max(root.openFrom, root.carX - width / 2))
            y: root.water + 4
            width: Math.min(root.snap(40 + 260 * phase), Math.max(0, root.openTo - x))
            height: 4
            color: Theme.rgb(170, 210, 240)
        }
    }

    // Chunks of broken ice: flung up, then floating and tilting, drifting
    // apart; the odd one sinks.
    Repeater {
        model: 9

        Item {
            id: chunk

            required property int index
            readonly property real size: root.snap(20 + 28 * root.rnd(index, 21))
            readonly property real startX: root.holeFrom + (root.holeTo - root.holeFrom) * (0.08 + 0.84 * root.rnd(index, 22))
            readonly property real vx: (startX < root.at.x ? -1 : 1) * (40 + 160 * root.rnd(index, 23))
            readonly property real vy: 160 + 300 * root.rnd(index, 24)
            readonly property real g: 1500
            readonly property real flight: 2 * vy / g
            readonly property bool flying: root.t < flight
            readonly property real tf: Math.min(root.t, flight)
            readonly property bool sinks: index % 3 === 2
            readonly property real afloat: Math.max(0, root.t - flight)
            readonly property real down: sinks ? Math.max(0, afloat - 0.6) * 40 : 0

            visible: root.t > 0.02 && down < 60
            opacity: sinks ? Math.max(0, 1 - down / 60) : 1
            x: root.snap(Math.min(root.holeTo - size, Math.max(root.holeFrom,
                         startX + vx * tf + 0.25 * vx * Math.min(afloat, 2) * (1 - Math.min(afloat, 2) / 4)))) - size / 2
            y: flying ? root.snap(root.water - 12 - (vy * tf - 0.5 * g * tf * tf))
                      : root.snap(root.water - 10 + 4 * Math.sin(afloat * 3 + index) + down)
            rotation: flying ? (index % 2 === 0 ? 1 : -1) * 540 * tf
                             : 14 * Math.sin(afloat * 2.2 + index * 1.3) + (sinks ? down : 0)
            transformOrigin: Item.Center
            width: size
            height: 20

            Rectangle { anchors.fill: parent; color: Theme.rgb(170, 214, 240) }
            Rectangle { y: 4; width: parent.width; height: 8; color: Theme.rgb(204, 234, 250) }
            Rectangle { width: parent.width; height: 4; color: Theme.rgb(246, 252, 255) }
            Rectangle { y: 16; width: parent.width; height: 4; color: Theme.rgb(112, 166, 212) }
            Rectangle { x: chunk.size / 3; y: 4; width: 4; height: 12; color: Theme.rgb(96, 146, 196) }
        }
    }

    // Spray: water and slivers of ice thrown up from the impact.
    Repeater {
        model: 20

        Rectangle {
            required property int index
            readonly property real vx: ((index * 37) % 15 - 7) * 48
            readonly property real vy: 380 + (index * 53) % 6 * 90
            readonly property real rise: vy * root.t - 900 * root.t * root.t

            visible: root.t < 1.3 && rise > -4
            x: root.snap(root.at.x + vx * root.t) - width / 2
            y: root.snap(root.water - rise) - height
            width: index % 5 === 0 ? 8 : 4
            height: index % 5 === 0 ? 4 : width
            color: index % 5 === 0 ? Theme.rgb(236, 248, 255)
                 : index % 2 === 0 ? Theme.rgb(150, 200, 240) : Theme.rgb(96, 152, 206)
        }
    }

    // Bubbles rising off the sinking car.
    Repeater {
        model: 5

        Rectangle {
            required property int index
            readonly property real period: 0.5 + 0.12 * index
            readonly property real phase: ((root.t + index * 0.21) % period) / period
            readonly property real size: root.snap(8 + 8 * phase)

            visible: root.game.throughIce && root.t > 0.4 && phase < 0.9
            x: root.snap(Math.min(root.openTo - 16, Math.max(root.openFrom + 8, root.carX + (index - 2) * 36))) - size / 2
            y: root.snap(root.water + 48 - 52 * phase) - size / 2
            width: size
            height: size
            radius: size / 2
            color: "transparent"
            border.color: Theme.rgb(200, 230, 255)
            border.width: 4
        }
    }
}
