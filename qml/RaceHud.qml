import QtQuick
import HillClimb

// The HUD of an online race (Multiplayer.qml's state):
//  - the countdown, with who is racing, then "GO!";
//  - the standings: place, each player's distance and a bar to the finish;
//  - arrows at the screen's edges for players out of sight;
//  - a note on passing a checkpoint;
//  - after a crash, where the car is going back to and how soon;
//  - on finishing, the place and time, then everyone's results.
Item {
    id: root

    required property GameController game
    required property Multiplayer race

    signal menuRequested()

    readonly property var colours: [
        Theme.rgb(255, 150, 50), Theme.rgb(90, 200, 255), Theme.rgb(150, 230, 90),
        Theme.rgb(255, 110, 180), Theme.rgb(255, 220, 70)
    ]
    readonly property string status: race.status

    visible: race.active

    // 1ST, 2ND, 3RD, 4TH...
    function ordinal(n) {
        if (n % 100 >= 11 && n % 100 <= 13)
            return n + "TH"
        switch (n % 10) {
        case 1: return n + "ST"
        case 2: return n + "ND"
        case 3: return n + "RD"
        default: return n + "TH"
        }
    }
    function clock(seconds) {
        const m = Math.floor(seconds / 60)
        const s = seconds - m * 60
        return (m < 10 ? "0" : "") + m + ":" + (s < 10 ? "0" : "") + s.toFixed(1)
    }
    function colourOf(slot) {
        return colours[slot % colours.length]
    }

    // Keeps taps on the results from reaching the pedals.
    MouseArea {
        anchors.fill: parent
        visible: root.status === "results"
    }

    // ---- Countdown ----
    Item {
        visible: root.status === "countdown" || (root.status === "racing" && root.race.raceTime < 1.0)
        anchors.fill: parent

        readonly property int number: Math.ceil(root.race.countdown)
        readonly property real within: root.race.countdown - Math.floor(root.race.countdown)

        ShadowText {
            y: 300
            width: parent.width
            height: 160
            text: root.status === "racing" || parent.number <= 0 ? "GO!" : String(parent.number)
            font: Theme.pixelFont(64)
            color: root.status === "racing" ? Theme.rgb(150, 230, 90) : Theme.rgb(255, 214, 90)
            shadowColor: Theme.rgb(14, 10, 22, 240)
            shadowX: 8
            shadowY: 8
            scale: root.status === "racing" ? 1 + root.race.raceTime : 1 + 0.4 * parent.within
            opacity: root.status === "racing" ? 1 - root.race.raceTime : 1
        }

        // Who is racing.
        RpgWindow {
            visible: root.status === "countdown"
            x: (1920 - width) / 2
            y: 520
            width: 760
            height: 64 + root.race.standings.length * 44

            ShadowText {
                y: 8
                width: parent.width
                height: 36
                text: root.race.mode + "-PLAYER RACE  •  " + (root.race.raceLength / 1000).toFixed(1) + " KM"
                font: Theme.uiFont(13)
                color: Theme.rgb(255, 214, 90)
            }
            Repeater {
                model: root.race.standings

                ShadowText {
                    required property var modelData
                    required property int index
                    y: 48 + index * 44
                    width: parent.width
                    height: 40
                    text: modelData.name + (modelData.me ? "  (YOU)" : "")
                    font: Theme.pixelFont(13)
                    color: root.colourOf(modelData.slot)
                }
            }
        }
    }

    // ---- Standings ----
    RpgWindow {
        visible: root.status !== "countdown" && root.status !== "results"
        x: 44
        y: 220
        width: 420
        height: 84 + root.race.standings.length * 48

        ShadowText {
            x: 16
            y: 8
            width: 160
            height: 40
            horizontalAlignment: Text.AlignLeft
            text: root.ordinal(root.race.place) + " / " + root.race.standings.length
            font: Theme.pixelFont(16)
            color: Theme.rgb(255, 214, 90)
        }
        ShadowText {
            x: parent.width - 196
            y: 8
            width: 180
            height: 40
            horizontalAlignment: Text.AlignRight
            text: root.clock(root.race.raceTime)
            font: Theme.uiFont(13)
            color: Theme.rgb(238, 234, 222)
        }
        RpgRule {
            x: 16
            y: 54
            width: parent.width - 32
        }

        Repeater {
            model: root.race.standings

            Item {
                id: row

                required property var modelData
                required property int index
                readonly property color colour: root.colourOf(modelData.slot)

                x: 8
                y: 64 + index * 48
                width: parent.width - 16
                height: 44
                opacity: modelData.left ? 0.45 : 1

                RpgBand {
                    visible: row.modelData.me
                    anchors.fill: parent
                }
                ShadowText {
                    x: 8
                    width: 40
                    height: 32
                    horizontalAlignment: Text.AlignLeft
                    text: String(row.index + 1)
                    font: Theme.pixelFont(12)
                    color: row.colour
                }
                ShadowText {
                    x: 48
                    width: 220
                    height: 32
                    horizontalAlignment: Text.AlignLeft
                    text: row.modelData.name
                    font: Theme.uiFont(12)
                    color: row.colour
                }
                ShadowText {
                    x: row.width - 128
                    width: 120
                    height: 32
                    horizontalAlignment: Text.AlignRight
                    text: row.modelData.left ? "LEFT" : row.modelData.place > 0 ? "FINISHED"
                                                                                : Math.floor(row.modelData.distance) + " M"
                    font: Theme.uiFont(11)
                    color: Theme.rgb(238, 234, 222)
                }
                // How far along the course.
                Rectangle {
                    x: 48
                    y: 34
                    width: row.width - 56
                    height: 4
                    color: Theme.rgb(14, 10, 22, 160)
                }
                Rectangle {
                    x: 48
                    y: 34
                    width: Math.round((row.width - 56) * Math.min(1, row.modelData.distance / Math.max(1, root.race.raceLength)) / 4) * 4
                    height: 4
                    color: row.colour
                }
            }
        }
    }

    // ---- Players out of sight ----
    Repeater {
        model: root.status === "racing" || root.status === "finished" || root.status === "lost" ? root.race.remoteCars : []

        Item {
            id: arrow

            required property var modelData
            required property int index
            readonly property color colour: root.colourOf(modelData.slot)
            readonly property bool onRight: modelData.side > 0

            visible: modelData.side !== 0
            x: onRight ? 1920 - 40 : 40
            // Below the standings (up to five rows), above the pedals.
            y: 600 + index * 76

            // A pixel arrow pointing off the screen.
            Repeater {
                model: 6
                Rectangle {
                    required property int index
                    readonly property real half: (6 - index) * 4
                    x: arrow.onRight ? index * 4 - 4 : -index * 4
                    y: -half
                    width: 4
                    height: half * 2
                    color: arrow.colour
                }
            }
            ShadowText {
                x: arrow.onRight ? -260 : 24
                y: -30
                width: 236
                height: 28
                horizontalAlignment: arrow.onRight ? Text.AlignRight : Text.AlignLeft
                text: arrow.modelData.name
                font: Theme.uiFont(11)
                color: arrow.colour
            }
            ShadowText {
                x: arrow.onRight ? -260 : 24
                y: 2
                width: 236
                height: 28
                horizontalAlignment: arrow.onRight ? Text.AlignRight : Text.AlignLeft
                text: (arrow.modelData.ahead >= 0 ? "+" : "") + Math.round(arrow.modelData.ahead) + " M"
                font: Theme.uiFont(11)
                color: Theme.rgb(238, 234, 222)
            }
        }
    }

    // ---- Checkpoint passed ----
    ShadowText {
        visible: root.race.sinceCheckpoint < 1.8 && root.status === "racing"
        y: 250
        width: parent.width
        height: 60
        text: "CHECKPOINT " + root.race.checkpoint
        font: Theme.pixelFont(20)
        color: Theme.rgb(120, 220, 90)
        shadowColor: Theme.rgb(14, 10, 22, 240)
        shadowX: 4
        shadowY: 4
        opacity: Math.min(1, (1.8 - root.race.sinceCheckpoint) * 2)
    }

    // ---- Crashed: back to the checkpoint ----
    RpgWindow {
        visible: root.race.crashReason !== ""
        x: (1920 - width) / 2
        y: 330
        width: 760
        height: 200

        ShadowText {
            y: 16
            width: parent.width
            height: 56
            text: root.race.crashReason
            font: Theme.pixelFont(20)
            color: Theme.rgb(255, 96, 70)
            shadowX: 3
            shadowY: 3
        }
        ShadowText {
            y: 80
            width: parent.width
            height: 40
            text: root.race.checkpoint > 0 ? "BACK TO CHECKPOINT " + root.race.checkpoint : "BACK TO THE START"
            font: Theme.uiFont(13)
            color: Theme.rgb(238, 234, 222)
        }
        // How soon.
        Rectangle {
            x: 80
            y: 132
            width: parent.width - 160
            height: 12
            color: Theme.rgb(14, 10, 22, 200)
        }
        Rectangle {
            x: 80
            y: 132
            width: Math.round((parent.width - 160) * (1 - root.race.respawnIn / 1.6) / 4) * 4
            height: 12
            color: Theme.rgb(255, 214, 90)
        }
    }

    // ---- Finished, waiting for the others ----
    RpgWindow {
        visible: root.status === "finished"
        x: (1920 - width) / 2
        y: 330
        width: 760
        height: 200

        ShadowText {
            y: 16
            width: parent.width
            height: 64
            text: root.race.finishPlace > 0 ? root.ordinal(root.race.finishPlace) + " PLACE!" : "FINISHED!"
            font: Theme.pixelFont(24)
            color: root.race.finishPlace === 1 ? Theme.rgb(255, 214, 90) : Theme.rgb(238, 234, 222)
            shadowX: 4
            shadowY: 4
        }
        ShadowText {
            y: 88
            width: parent.width
            height: 36
            text: "TIME " + root.clock(root.race.raceTime)
            font: Theme.uiFont(14)
            color: Theme.rgb(238, 234, 222)
        }
        ShadowText {
            y: 128
            width: parent.width
            height: 36
            text: "WAITING FOR THE OTHERS" + ".".repeat(1 + Math.floor(root.game.survivalTime * 2) % 3)
            font: Theme.uiFont(12)
            color: Theme.rgb(160, 175, 210)
        }
    }

    // ---- Connection lost ----
    ShadowText {
        visible: root.status === "lost"
        y: 180
        width: parent.width
        height: 40
        text: "CONNECTION TO THE RACE SERVER LOST  •  ESC FOR THE MENU"
        font: Theme.uiFont(13)
        color: Theme.rgb(255, 120, 60)
    }

    // ---- Results ----
    Rectangle {
        visible: root.status === "results"
        anchors.fill: parent
        color: Theme.rgb(6, 10, 16, 170)
    }
    RpgWindow {
        visible: root.status === "results"
        x: (1920 - width) / 2
        y: (1080 - height) / 2
        width: 860
        height: 268 + root.race.results.length * 52

        ShadowText {
            y: 20
            width: parent.width
            height: 60
            text: "RACE RESULTS"
            font: Theme.pixelFont(22)
            color: Theme.rgb(255, 214, 90)
            shadowX: 3
            shadowY: 3
        }
        RpgRule {
            x: 32
            y: 96
            width: parent.width - 64
        }
        Repeater {
            model: root.race.results

            Item {
                id: result

                required property var modelData
                required property int index

                x: 24
                y: 112 + index * 52
                width: parent.width - 48
                height: 48

                RpgBand {
                    visible: result.modelData.me
                    anchors.fill: parent
                }
                ShadowText {
                    x: 16
                    width: 100
                    height: 48
                    horizontalAlignment: Text.AlignLeft
                    text: result.modelData.place ? root.ordinal(result.modelData.place) : "-"
                    font: Theme.pixelFont(14)
                    color: result.modelData.place === 1 ? Theme.rgb(255, 214, 90) : Theme.rgb(238, 234, 222)
                }
                ShadowText {
                    x: 140
                    width: 360
                    height: 48
                    horizontalAlignment: Text.AlignLeft
                    text: result.modelData.name + (result.modelData.me ? "  (YOU)" : "")
                    font: Theme.uiFont(13)
                    color: Theme.rgb(238, 234, 222)
                }
                ShadowText {
                    x: result.width - 256
                    width: 240
                    height: 48
                    horizontalAlignment: Text.AlignRight
                    text: result.modelData.time !== null && result.modelData.time !== undefined
                          ? root.clock(result.modelData.time)
                          : result.modelData.left ? "LEFT"
                          : "DNF  " + Math.floor(result.modelData.distance) + " M"
                    font: Theme.uiFont(13)
                    color: Theme.rgb(160, 175, 210)
                }
            }
        }
        // Back to the menu: the only choice.
        Item {
            id: menuChoice

            x: (parent.width - width) / 2
            y: 112 + root.race.results.length * 52 + 24
            width: 340
            height: 76

            RpgBand {
                anchors.fill: parent
                anchors.topMargin: 6
                anchors.bottomMargin: 6
            }
            RpgPointer {
                x: 56
                y: menuChoice.height / 2
            }
            ShadowText {
                x: 88
                y: menuArea.pressed ? 2 : 0
                width: menuChoice.width - x
                height: menuChoice.height
                horizontalAlignment: Text.AlignLeft
                text: "MAIN MENU"
                font: Theme.pixelFont(16)
                color: Theme.rgb(255, 222, 90)
                shadowX: 3
                shadowY: 3
            }
            MouseArea {
                id: menuArea
                anchors.fill: parent
                onClicked: root.menuRequested()
            }
        }
    }
}
