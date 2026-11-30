import QtQuick
import HillClimb

// Over the start menu while looking for an online race: connecting to the
// race server, then the player's place in the queue and how many are
// waiting out of how many a race needs, one square per seat. If the server
// cannot be reached it says so. Cancel (Esc) leaves the queue.
//
// Once the race has its players, the one who waited longest (the host)
// picks its map and length here, with the arrows and Enter or by tapping,
// before the time runs out (then the server picks). The others see who is
// picking and who they will race.
Item {
    id: root

    required property Multiplayer race

    signal cancelRequested()

    readonly property string status: race.status
    readonly property bool failed: status === "offline" && race.message !== ""
    readonly property bool choosing: status === "choosing"
    // The host picking: the keys go to the choices, not to Cancel.
    readonly property bool picking: choosing && race.isHost && !race.chosen
    property real time: 0

    readonly property var mapNames: ["GRAZING THE GRASS", "BEACHDAY", "SWAMPY VIBE", "ARCTIC ELEGANCE",
                                     "THE REAL EXCURSION"]
    // The host's choices, as indexes into the lists on offer.
    property int mapIndex: 0
    property int lengthIndex: 0
    // The row the keys move through: 0 map, 1 length, 2 start, 3 cancel.
    property int row: 0
    // Worked out again as the clock (time) runs.
    readonly property int secondsLeft: root.time >= 0 ? Math.ceil(root.race.chooseTimeLeft()) : 0

    onChoosingChanged: {
        mapIndex = 0
        lengthIndex = 0
        row = 0
    }

    NumberAnimation on time {
        from: 0
        to: 1000
        duration: 1000000
        loops: Animation.Infinite
        running: root.visible
    }

    function lengthLabel(metres) {
        if (metres <= 0)
            return "FULL COURSE"
        const km = metres / 1000
        return (Number.isInteger(km) ? km : km.toFixed(1)) + " KM"
    }
    function cycle(index, count, step) {
        return count > 0 ? (index + step + count) % count : 0
    }
    function change(which, step) {
        if (!picking)
            return
        if (which === 0)
            mapIndex = cycle(mapIndex, race.choiceMaps.length, step)
        else
            lengthIndex = cycle(lengthIndex, race.choiceLengths.length, step)
    }
    function start() {
        if (picking)
            race.chooseRace(race.choiceMaps[mapIndex], race.choiceLengths[lengthIndex])
    }

    // Keys while picking (Main.qml sends Esc to Cancel itself).
    function handleKey(key) {
        if (key === Qt.Key_Up || key === Qt.Key_W) {
            row = Math.max(0, row - 1)
        } else if (key === Qt.Key_Down || key === Qt.Key_S) {
            row = Math.min(3, row + 1)
        } else if ((key === Qt.Key_Left || key === Qt.Key_A) && row < 2) {
            change(row, -1)
        } else if ((key === Qt.Key_Right || key === Qt.Key_D) && row < 2) {
            change(row, 1)
        } else if (key === Qt.Key_Return || key === Qt.Key_Enter || key === Qt.Key_Space) {
            if (row < 2)
                row += 1
            else if (row === 2)
                start()
            else
                cancelRequested()
        }
    }

    // The host's choices: a map, a length, and START.
    component Choice: Item {
        id: choice

        required property int which
        required property string label
        required property string value

        readonly property bool focused: root.row === which

        width: 860 - 64  // the window's width inside its margins
        height: 76

        RpgBand {
            visible: choice.focused
            anchors.fill: parent
            anchors.topMargin: 6
            anchors.bottomMargin: 6
        }
        RpgPointer {
            visible: choice.focused
            x: 40
            y: choice.height / 2
        }
        ShadowText {
            x: 60
            width: 180
            height: choice.height
            horizontalAlignment: Text.AlignLeft
            text: choice.label
            font: Theme.pixelFont(13)
            color: Theme.rgb(175, 195, 215)
        }
        ShadowText {
            x: 240
            width: choice.width - 240 - 16
            height: choice.height
            text: "<   " + choice.value + "   >"
            font: Theme.pixelFont(15)
            color: Theme.rgb(255, 222, 90)
            shadowX: 3
            shadowY: 3
        }
        // Tap the left half for the previous one, the right for the next.
        MouseArea {
            x: 240
            width: (choice.width - 240) / 2
            height: choice.height
            onClicked: {
                root.row = choice.which
                root.change(choice.which, -1)
            }
        }
        MouseArea {
            x: 240 + (choice.width - 240) / 2
            width: (choice.width - 240) / 2
            height: choice.height
            onClicked: {
                root.row = choice.which
                root.change(choice.which, 1)
            }
        }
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
        id: box

        x: (1920 - width) / 2
        y: (1080 - height) / 2
        width: 860
        height: root.choosing ? 640 : 470

        ShadowText {
            y: 24
            width: parent.width
            height: 60
            text: !root.choosing ? "FINDING A " + root.race.mode + "-PLAYER RACE"
                : root.race.isHost ? "PICK THE RACE" : "RACE FOUND!"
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
            visible: !root.choosing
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

        // ---- The race has its players ----
        ShadowText {
            visible: root.choosing
            x: 32
            y: 116
            width: parent.width - 64
            height: 48
            text: root.race.chosen ? "STARTING THE RACE..."
                : (root.race.isHost ? "YOU WAITED LONGEST, SO YOU PICK"
                                    : root.race.hostName.toUpperCase() + " IS PICKING THE MAP AND LENGTH")
                  + "  •  " + root.secondsLeft + " S"
            font: Theme.uiFont(14)
            color: Theme.rgb(238, 234, 222)
        }

        Column {
            visible: root.picking
            x: 32
            y: 180

            Choice {
                which: 0
                label: "MAP"
                value: root.mapNames[root.race.choiceMaps[root.mapIndex] ?? 0] ?? ""
            }
            Choice {
                which: 1
                label: "LENGTH"
                value: root.lengthLabel(root.race.choiceLengths[root.lengthIndex] ?? 0)
            }
            // START.
            Item {
                id: startRow

                width: box.width - 64
                height: 76

                RpgBand {
                    visible: root.row === 2
                    anchors.fill: parent
                    anchors.topMargin: 6
                    anchors.bottomMargin: 6
                    color: Theme.rgb(120, 220, 120)
                }
                RpgPointer {
                    visible: root.row === 2
                    x: startRow.width / 2 - 110
                    y: startRow.height / 2
                }
                ShadowText {
                    width: startRow.width
                    height: startRow.height
                    y: startArea.pressed ? 2 : 0
                    text: "START RACE"
                    font: Theme.pixelFont(16)
                    color: Theme.rgb(150, 240, 140)
                    shadowX: 3
                    shadowY: 3
                }
                MouseArea {
                    id: startArea
                    anchors.fill: parent
                    onClicked: {
                        root.row = 2
                        root.start()
                    }
                }
            }
            // A pick the server would not take.
            ShadowText {
                visible: root.race.message !== ""
                width: box.width - 64
                height: 40
                text: root.race.message.toUpperCase()
                font: Theme.uiFont(12)
                color: Theme.rgb(255, 120, 60)
            }
        }

        // Everyone else: who is racing, and who picks.
        Column {
            visible: root.choosing && !root.picking
            x: 32
            y: 184
            spacing: 4

            Repeater {
                model: root.race.setupPlayers

                ShadowText {
                    required property string modelData
                    required property int index

                    width: box.width - 64
                    height: 44
                    text: (index + 1) + ".  " + modelData.toUpperCase()
                          + (modelData === root.race.hostName ? "  (PICKING)" : "")
                    font: Theme.pixelFont(13)
                    color: modelData === root.race.hostName ? Theme.rgb(255, 214, 90) : Theme.rgb(238, 234, 222)
                }
            }
        }

        // Cancel.
        Item {
            id: cancel

            readonly property bool focused: !root.picking || root.row === 3

            x: (parent.width - width) / 2
            y: parent.height - 32 - 76 - 16
            width: 300
            height: 76

            RpgBand {
                visible: cancel.focused
                anchors.fill: parent
                anchors.topMargin: 6
                anchors.bottomMargin: 6
            }
            RpgPointer {
                visible: cancel.focused
                x: 56
                y: cancel.height / 2
            }
            ShadowText {
                x: 88
                y: cancelArea.pressed ? 2 : 0
                width: cancel.width - x
                height: cancel.height
                horizontalAlignment: Text.AlignLeft
                text: root.failed ? "BACK" : root.choosing ? "LEAVE" : "CANCEL"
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
