import QtQuick
import HillClimb

// The checkpoints of an online race (Multiplayer.checkpoints), one every
// checkpointEvery metres: a post with a flag on the ground, white until the
// car has passed it, then green. A car that crashes goes back to the last
// green one.
Item {
    id: root

    required property GameController game
    required property Multiplayer race

    visible: race.active

    Repeater {
        model: root.visible ? root.race.checkpoints : []

        Item {
            id: flag

            required property var modelData
            readonly property color colour: modelData.passed ? Theme.rgb(120, 220, 90) : Theme.rgb(236, 234, 228)
            // The cloth ripples in 4 px steps.
            readonly property real wave: Math.floor((Math.sin(root.game.survivalTime * 5 + modelData.index) + 1) * 1.5) * 4

            x: Math.round(modelData.x / 4) * 4
            y: Math.round(modelData.y / 4) * 4

            Rectangle {
                x: -4
                y: -132
                width: 8
                height: 136
                color: Theme.rgb(40, 36, 44)
            }
            Rectangle {
                x: -2
                y: -132
                width: 4
                height: 132
                color: Theme.rgb(170, 166, 160)
            }
            // The cloth: two rows of squares, the lower one a step behind.
            Repeater {
                model: 2

                Rectangle {
                    required property int index
                    x: 4
                    y: -128 + index * 20
                    width: 56 - (index === 0 ? flag.wave : 4 - flag.wave)
                    height: 20
                    color: index === 0 ? flag.colour : Qt.darker(flag.colour, 1.25)
                    border.width: 4
                    border.color: Theme.rgb(40, 36, 44)
                }
            }
            ShadowText {
                x: 8
                y: -168
                width: 120
                height: 32
                horizontalAlignment: Text.AlignLeft
                text: "CP " + flag.modelData.index
                font: Theme.uiFont(11)
                color: flag.colour
            }
        }
    }
}
