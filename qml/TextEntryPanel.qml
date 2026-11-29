import QtQuick
import HillClimb

// A window for typing a line of text, in the menu's role-playing-game style
// (RpgWindow.qml): a title, the text box with a blinking block cursor, a
// line of help (or what was wrong with the last try) and OK / Cancel.
// Enter is OK and Esc is Cancel. On a phone the on-screen keyboard comes
// up; the window sits high so the keyboard does not cover it.
Item {
    id: root

    property string title
    property string hint
    property string error
    property int maxLength: 64
    property int inputMethodHints: Qt.ImhNone

    // OK was chosen with this text. Call close() to accept it, or set
    // error to say what is wrong and keep the window open.
    signal submitted(string text)
    signal closed()

    function open(title, hint, text, maxLength, hints) {
        root.title = title
        root.hint = hint
        root.error = ""
        root.maxLength = maxLength || 64
        root.inputMethodHints = hints || Qt.ImhNone
        input.text = text
        visible = true
        input.selectAll()
        input.forceActiveFocus()
        Qt.inputMethod.show()
    }

    function close() {
        Qt.inputMethod.hide()
        visible = false
        closed()
    }

    visible: false

    Rectangle {
        anchors.fill: parent
        color: Theme.rgb(6, 10, 16, 180)
    }
    // Keeps clicks from reaching the menu underneath; a click outside the
    // window keeps the keyboard up.
    MouseArea {
        anchors.fill: parent
        onClicked: input.forceActiveFocus()
    }

    RpgWindow {
        x: (1920 - width) / 2
        y: 120
        width: 1000
        height: 400

        ShadowText {
            y: 20
            width: parent.width
            height: 56
            text: root.title
            font: Theme.pixelFont(18)
            color: Theme.rgb(255, 214, 90)
            shadowX: 3
            shadowY: 3
        }

        // The text box: a dark inset with a gold edge.
        Rectangle {
            id: box

            x: 40
            y: 100
            width: parent.width - 80
            height: 76
            color: Theme.rgb(10, 12, 26)
            border.width: 4
            border.color: input.activeFocus ? Theme.rgb(248, 226, 160) : Theme.rgb(204, 146, 54)

            TextInput {
                id: input
                objectName: "textEntryInput"

                x: 20
                width: box.width - 40
                height: box.height
                verticalAlignment: TextInput.AlignVCenter
                font: Theme.pixelFont(14)
                color: Theme.rgb(238, 234, 222)
                selectionColor: Theme.rgb(204, 146, 54)
                selectedTextColor: Theme.rgb(14, 10, 22)
                maximumLength: root.maxLength
                inputMethodHints: root.inputMethodHints | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                clip: true
                onTextEdited: root.error = ""
                onAccepted: root.submitted(text)

                Keys.onEscapePressed: event => {
                    event.accepted = true
                    root.close()
                }
                Keys.onBackPressed: event => {
                    event.accepted = true
                    root.close()
                }

                // A pixel block cursor, blinking.
                cursorDelegate: Rectangle {
                    width: 12
                    color: Theme.rgb(255, 214, 90)
                    visible: input.activeFocus

                    SequentialAnimation on opacity {
                        loops: Animation.Infinite
                        running: input.activeFocus
                        PropertyAction { value: 1 }
                        PauseAnimation { duration: 500 }
                        PropertyAction { value: 0 }
                        PauseAnimation { duration: 500 }
                    }
                }
            }
        }

        ShadowText {
            x: 40
            y: 190
            width: parent.width - 80
            height: 64
            horizontalAlignment: Text.AlignLeft
            wrapMode: Text.WordWrap
            text: root.error !== "" ? root.error : root.hint
            font: Theme.uiFont(12)
            color: root.error !== "" ? Theme.rgb(255, 120, 60) : Theme.rgb(160, 175, 210)
        }

        // OK and Cancel, side by side; OK is the one Enter picks.
        Row {
            x: (parent.width - width) / 2
            y: parent.height - 32 - 76 - 12
            spacing: 40

            Repeater {
                model: [{ label: "OK", ok: true }, { label: "CANCEL", ok: false }]

                Item {
                    id: choice

                    required property var modelData

                    width: 300
                    height: 76

                    RpgBand {
                        visible: choice.modelData.ok
                        anchors.fill: parent
                        anchors.topMargin: 6
                        anchors.bottomMargin: 6
                    }
                    RpgPointer {
                        visible: choice.modelData.ok
                        x: 56
                        y: choice.height / 2
                    }
                    ShadowText {
                        x: 88
                        y: area.pressed ? 2 : 0
                        width: choice.width - x
                        height: choice.height
                        horizontalAlignment: Text.AlignLeft
                        text: choice.modelData.label
                        font: Theme.pixelFont(16)
                        color: choice.modelData.ok ? Theme.rgb(255, 222, 90) : Theme.rgb(238, 234, 222)
                        shadowX: 3
                        shadowY: 3
                    }
                    MouseArea {
                        id: area
                        anchors.fill: parent
                        onClicked: choice.modelData.ok ? root.submitted(input.text) : root.close()
                    }
                }
            }
        }
    }
}
