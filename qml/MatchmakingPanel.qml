import QtQuick
import HillClimb

// Over the start menu while looking for an online race: connecting to the
// race server, then the player's place in the queue and how many are
// waiting out of how many a race needs, one square per seat. If the server
// cannot be reached it says so. Cancel (Esc or Enter) leaves the queue.
Item {
    id: root

    required property Multiplayer race

    signal cancelRequested()

    readonly property string status: race.status
    readonly property bool failed: status === "offline" && race.message !== ""
    property real time: 0

    NumberAnimation on time {
        from: 0
        to: 1000
        duration: 1000000
        loops: Animation.Infinite
        running: root.visible
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.rgb(6, 10, 16, 170)
    }
    // Keeps clicks from reaching the menu underneath.
    MouseArea {
        anchors.fill: parent
    }

    RpgWindow {
        x: (1920 - width) / 2
        y: 280
        width: 860
        height: 470

        ShadowText {
            y: 24
            width: parent.width
            height: 60
            text: "FINDING A " + root.race.mode + "-PLAYER RACE"
            font: Theme.pixelFont(18)
            color: Theme.rgb(255, 214, 90)
            shadowX: 3
            shadowY: 3
        }
        RpgRule {
            x: 32
            y: 100
            width: parent.width - 64
        }

        // One seat per player the race needs, filled as players queue.
        Row {
            visible: root.status === "queued"
            x: (parent.width - width) / 2
            y: 132
            spacing: 24

            Repeater {
                model: root.race.queueNeeded

                Rectangle {
                    required property int index
                    readonly property bool taken: index < root.race.queueWaiting

                    width: 64
                    height: 64
                    color: taken ? Theme.rgb(255, 214, 90) : "transparent"
                    border.width: 4
                    border.color: taken ? Theme.rgb(204, 146, 54) : Theme.rgb(120, 130, 170)
                    // The next free seat pulses.
                    opacity: !taken && index === root.race.queueWaiting
                             ? 0.4 + 0.6 * (Math.floor(root.time * 3) % 2) : 1
                }
            }
        }

        ShadowText {
            x: 32
            y: 224
            width: parent.width - 64
            height: 100
            wrapMode: Text.WordWrap
            text: root.failed ? root.race.message.toUpperCase()
                : root.status === "connecting" ? "CONNECTING TO " + root.race.serverUrl.toUpperCase() + ".".repeat(1 + Math.floor(root.time * 2) % 3)
                : root.status === "queued" ? (root.race.queueWaiting > 0
                    ? root.race.queueWaiting + " OF " + root.race.queueNeeded + " PLAYERS READY  •  YOU ARE #" + root.race.queuePosition + " IN LINE"
                    : "JOINING THE QUEUE...")
                : root.status === "countdown" ? "RACE FOUND!" : ""
            font: Theme.uiFont(14)
            color: root.failed ? Theme.rgb(255, 120, 60) : Theme.rgb(238, 234, 222)
        }

        // Cancel, the only choice.
        Item {
            id: cancel

            x: (parent.width - width) / 2
            y: parent.height - 32 - 76 - 16
            width: 300
            height: 76

            RpgBand {
                anchors.fill: parent
                anchors.topMargin: 6
                anchors.bottomMargin: 6
            }
            RpgPointer {
                x: 56
                y: cancel.height / 2
            }
            ShadowText {
                x: 88
                y: cancelArea.pressed ? 2 : 0
                width: cancel.width - x
                height: cancel.height
                horizontalAlignment: Text.AlignLeft
                text: root.failed ? "BACK" : "CANCEL"
                font: Theme.pixelFont(16)
                color: Theme.rgb(255, 222, 90)
                shadowX: 3
                shadowY: 3
            }
            MouseArea {
                id: cancelArea
                anchors.fill: parent
                onClicked: root.cancelRequested()
            }
        }
    }
}
