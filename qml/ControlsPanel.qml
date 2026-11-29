import QtQuick
import HillClimb

// The start menu's list of controls, in one of the menu's role-playing-game
// windows (RpgWindow.qml), with Back as its only choice.
Item {
    id: root

    signal backRequested()

    readonly property rect panel: Qt.rect(480, 248, 960, 584)
    // Where the key names end and their actions begin, inside the window.
    readonly property real keyRight: 344

    readonly property var keyboardBindings: [
        ["D / RIGHT", "GAS  •  TILT FORWARD IN THE AIR"],
        ["A / LEFT", "BRAKE  •  REVERSE  •  TILT BACK"],
        ["SPACE", "BOOST  (BURNS MORE FUEL)"],
        ["P", "PAUSE / RESUME"],
        ["R", "RESTART"],
        ["F11", "TOGGLE FULLSCREEN"],
        ["ESC", "BACK TO THIS MENU"],
    ]
    readonly property var touchBindings: [
        ["GAS", "DRIVE  •  TILT FORWARD IN THE AIR"],
        ["BRAKE", "BRAKE  •  REVERSE  •  TILT BACK"],
        ["BOOST", "BOOST  (BURNS MORE FUEL)"],
        ["PAUSE", "TAP  P PAUSE  AT THE TOP"],
        ["RESTART", "TAP  R RESTART  AT THE TOP"],
        ["BACK", "BACK TO THIS MENU"],
    ]

    Rectangle {
        anchors.fill: parent
        color: Theme.rgb(6, 10, 16, 140)
    }

    // Keeps clicks from reaching anything underneath.
    MouseArea {
        anchors.fill: parent
    }

    RpgWindow {
        id: window

        x: root.panel.x
        y: root.panel.y
        width: root.panel.width
        height: root.panel.height

        ShadowText {
            y: 20
            width: parent.width
            height: 60
            text: "CONTROLS"
            font: Theme.pixelFont(22)
            color: Theme.rgb(255, 214, 90)
            shadowColor: Theme.rgb(6, 6, 18, 230)
            shadowX: 3
            shadowY: 3
        }

        RpgRule {
            x: 32
            y: 96
            width: parent.width - 64
        }

        Repeater {
            model: Theme.touchUi ? root.touchBindings : root.keyboardBindings

            Item {
                id: row

                required property int index
                required property var modelData

                y: 120 + index * 40
                width: parent.width
                height: 36

                ShadowText {
                    width: root.keyRight
                    height: row.height
                    text: row.modelData[0]
                    font: Theme.pixelFont(12)
                    color: Theme.rgb(255, 214, 90)
                    shadowColor: Theme.rgb(6, 6, 18, 230)
                    horizontalAlignment: Text.AlignRight
                }

                ShadowText {
                    x: root.keyRight + 40
                    width: row.width - x - 24
                    height: row.height
                    text: row.modelData[1]
                    font: Theme.uiFont(12)
                    color: Theme.rgb(238, 234, 222)
                    shadowColor: Theme.rgb(6, 6, 18, 230)
                    horizontalAlignment: Text.AlignLeft
                }
            }
        }

        RpgRule {
            x: 32
            y: 412
            width: parent.width - 64
        }

        // Back, the only choice, so always highlighted.
        Item {
            id: back

            x: (parent.width - width) / 2
            y: 436
            width: 300
            height: 76

            RpgBand {
                anchors.fill: parent
                anchors.topMargin: 6
                anchors.bottomMargin: 6
            }

            RpgPointer {
                x: 72
                y: back.height / 2
            }

            ShadowText {
                x: 104
                y: backArea.pressed ? 2 : 0
                width: back.width - x
                height: back.height
                horizontalAlignment: Text.AlignLeft
                text: "BACK"
                font: Theme.pixelFont(18)
                color: Theme.rgb(255, 222, 90)
                shadowColor: Theme.rgb(6, 6, 18, 230)
                shadowX: 3
                shadowY: 3
            }

            MouseArea {
                id: backArea
                anchors.fill: parent
                onClicked: root.backRequested()
            }
        }

        ShadowText {
            visible: !Theme.touchUi
            y: 516
            width: parent.width
            height: 32
            text: "ENTER / ESC  BACK"
            font: Theme.uiFont(11)
            color: Theme.rgb(160, 175, 210)
            shadowColor: Theme.rgb(6, 6, 18, 230)
        }
    }
}
