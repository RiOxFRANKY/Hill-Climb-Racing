import QtQuick
import HillClimb

// Pause and game-over dialog, in one of the menu's role-playing-game windows
// (RpgWindow.qml): the title, the run's distance, coins and points, and two
// choices picked with Up/Down and Enter, the mouse or a tap. P, R and Esc
// still work as shortcuts (Main.qml).
Item {
    id: root

    required property GameController game

    signal resumeRequested()
    signal restartRequested()
    signal menuRequested()

    property int selected: 0

    visible: game.paused || game.gameOver
    onVisibleChanged: selected = 0

    readonly property var choices: [
        { label: !game.gameOver ? "RESUME" : (game.finished ? (game.rescue ? "RESCUE AGAIN" : "RACE AGAIN") : "TRY AGAIN"),
          key: !game.gameOver ? "P" : "R" },
        { label: "MAIN MENU", key: "ESC" },
    ]

    function activate(index) {
        if (index === 1)
            menuRequested()
        else if (game.gameOver)
            restartRequested()
        else
            resumeRequested()
    }

    function handleKey(key) {
        if (key === Qt.Key_Up || key === Qt.Key_W || key === Qt.Key_Down || key === Qt.Key_S)
            selected = 1 - selected
        else if (key === Qt.Key_Return || key === Qt.Key_Enter || key === Qt.Key_Space)
            activate(selected)
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.rgb(6, 10, 16, 175)
    }

    // Keeps taps from reaching the pedals and hotkey bar underneath.
    MouseArea {
        anchors.fill: parent
    }

    RpgWindow {
        x: 600
        y: 296
        width: 720
        height: 488

        ShadowText {
            x: 24
            y: 20
            width: parent.width - 48
            height: 64
            text: root.game.gameOver ? root.game.gameOverReason : "PAUSED"
            font: Theme.pixelFont(20)
            color: root.game.gameOver && !root.game.finished ? Theme.rgb(255, 96, 70) : Theme.rgb(255, 214, 90)
            shadowColor: Theme.rgb(6, 6, 18, 230)
            shadowX: 3
            shadowY: 3
        }

        RpgRule {
            x: 32
            y: 100
            width: parent.width - 64
        }

        // The run so far, in three columns.
        Repeater {
            model: [
                { label: "DISTANCE", value: root.game.distance + " M" },
                { label: "COINS", value: String(root.game.coins) },
                { label: "POINTS", value: String(root.game.score) },
            ]

            Item {
                id: stat

                required property int index
                required property var modelData

                x: 24 + index * (parent.width - 48) / 3
                y: 120
                width: (parent.width - 48) / 3
                height: 92

                ShadowText {
                    width: stat.width
                    height: 36
                    text: stat.modelData.label
                    font: Theme.uiFont(11)
                    color: Theme.rgb(160, 175, 210)
                    shadowColor: Theme.rgb(6, 6, 18, 230)
                }
                ShadowText {
                    y: 38
                    width: stat.width
                    height: 44
                    text: stat.modelData.value
                    font: Theme.pixelFont(16)
                    color: Theme.rgb(238, 234, 222)
                    shadowColor: Theme.rgb(6, 6, 18, 230)
                    shadowX: 3
                    shadowY: 3
                }
            }
        }

        RpgRule {
            x: 32
            y: 228
            width: parent.width - 64
        }

        Repeater {
            model: root.choices

            Item {
                id: row

                required property int index
                required property var modelData
                readonly property bool isSelected: root.selected === index

                x: (parent.width - width) / 2
                y: 248 + index * 76
                width: 440
                height: 76

                RpgBand {
                    visible: row.isSelected
                    anchors.fill: parent
                    anchors.topMargin: 6
                    anchors.bottomMargin: 6
                }

                RpgPointer {
                    visible: row.isSelected
                    x: 52
                    y: row.height / 2
                }

                ShadowText {
                    x: 84
                    y: rowArea.pressed ? 2 : 0
                    width: row.width - x - 76
                    height: row.height
                    horizontalAlignment: Text.AlignLeft
                    text: row.modelData.label
                    font: Theme.pixelFont(16)
                    color: row.isSelected ? Theme.rgb(255, 222, 90) : Theme.rgb(238, 234, 222)
                    shadowColor: Theme.rgb(6, 6, 18, 230)
                    shadowX: 3
                    shadowY: 3
                }

                // Its keyboard shortcut.
                ShadowText {
                    visible: !Theme.touchUi
                    x: row.width - 84
                    width: 68
                    height: row.height
                    horizontalAlignment: Text.AlignRight
                    text: row.modelData.key
                    font: Theme.uiFont(11)
                    color: Theme.rgb(204, 146, 54)
                    shadowColor: Theme.rgb(6, 6, 18, 230)
                }

                MouseArea {
                    id: rowArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onEntered: root.selected = row.index
                    onPressed: root.selected = row.index
                    onClicked: root.activate(row.index)
                }
            }
        }

        ShadowText {
            visible: !Theme.touchUi
            y: 412
            width: parent.width
            height: 32
            text: "UP / DOWN  SELECT   •   ENTER  CONFIRM"
            font: Theme.uiFont(11)
            color: Theme.rgb(160, 175, 210)
            shadowColor: Theme.rgb(6, 6, 18, 230)
        }
    }
}
