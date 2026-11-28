import QtQuick
import HillClimb

// A car caught in one of Beachday's hidden quicksand patches. The patch
// itself looks like the rest of the ground; only once the car is caught does
// the sand give it away: a splash of sand where it broke through, then
// bubbles and rings spreading across the surface as it sinks. (Main.qml draws
// a copy of the ground over the car meanwhile, so whatever sinks disappears.)
// Everything sits on the 4 px pixel grid the ground uses.
Item {
    id: root

    required property GameController game

    readonly property real t: game.stuckTime
    readonly property point at: game.stuckPoint
    readonly property real carX: game.chassisPos.x

    readonly property color grain: Theme.rgb(240, 208, 140)
    readonly property color sand: Theme.rgb(214, 172, 104)
    readonly property color wet: Theme.rgb(170, 124, 64)
    readonly property color rim: Theme.rgb(112, 76, 36)

    function snap(v) { return Math.round(v / 4) * 4 }

    visible: game.stuck && !game.throughIce

    // Splash: clumps of sand flung up where the car broke through, falling back.
    Repeater {
        model: 16

        Rectangle {
            required property int index
            readonly property real vx: ((index * 37) % 15 - 7) * 40
            readonly property real vy: 380 + (index * 53) % 6 * 70
            readonly property real rise: vy * root.t - 900 * root.t * root.t

            visible: root.t < 1.2 && rise > -4
            x: root.snap(root.at.x + vx * root.t) - width / 2
            y: root.snap(root.at.y - rise) - height
            width: index % 3 === 0 ? 12 : 8
            height: width
            color: index % 3 === 1 ? root.wet : index % 2 === 0 ? root.grain : root.sand
            border.color: root.rim
            border.width: index % 3 === 0 ? 2 : 0
        }
    }

    // Wet rings spreading across the sand from the car.
    Repeater {
        model: 2

        Rectangle {
            required property int index
            readonly property real phase: ((root.t + index * 0.6) % 1.2) / 1.2

            visible: root.t > 0.2
            opacity: 1 - phase
            x: root.snap(root.carX - width / 2)
            y: root.snap(root.at.y)
            width: root.snap(60 + 220 * phase)
            height: 4
            color: root.wet
        }
    }

    // Bubbles that swell at the surface and pop.
    Repeater {
        model: 5

        Rectangle {
            required property int index
            readonly property real period: 0.55 + 0.1 * index
            readonly property real phase: ((root.t + index * 0.23) % period) / period
            readonly property real size: root.snap(8 + 12 * phase)

            visible: root.t > 0.35 && phase < 0.9
            x: root.snap(root.carX + (index - 2) * 44 + (index % 2) * 10) - size / 2
            y: root.snap(root.at.y) - size / 2
            width: size
            height: size
            radius: size / 2
            color: "transparent"
            border.color: root.grain
            border.width: 4
        }
    }
}
