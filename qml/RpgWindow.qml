import QtQuick
import HillClimb

// A pixel-art window like an old role-playing game's menu boxes, on the
// ground's 4 px grid: a dark outline, a two-tone gold border and a dark inner
// line, each with its corner block cut off so the frame reads as rounded,
// around a deep blue fill that fades darker downwards. The whole window is a
// little see-through, so the menu video shows faintly behind it.
Item {
    id: root

    property color outline: Theme.rgb(14, 10, 22)
    property color borderLight: Theme.rgb(248, 226, 160)
    property color borderDark: Theme.rgb(204, 146, 54)
    property color inner: Theme.rgb(18, 16, 34)
    property color fillTop: Theme.rgb(40, 60, 124)
    property color fillBottom: Theme.rgb(14, 20, 54)

    // Children go inside the frame.
    default property alias content: inside.data
    readonly property real frame: 16

    opacity: 0.95
    layer.enabled: true

    component Notched: Item {
        property real inset
        property color color
        Rectangle {
            x: parent.inset + 4
            y: parent.inset
            width: root.width - 2 * x
            height: root.height - 2 * parent.inset
            color: parent.color
        }
        Rectangle {
            x: parent.inset
            y: parent.inset + 4
            width: root.width - 2 * x
            height: root.height - 2 * y
            color: parent.color
        }
    }

    Notched { inset: 0; color: root.outline }
    Notched { inset: 4; color: root.borderLight }
    Notched { inset: 8; color: root.borderDark }
    Rectangle {
        x: 12
        y: 12
        width: root.width - 24
        height: root.height - 24
        color: root.inner
    }
    Rectangle {
        x: root.frame
        y: root.frame
        width: root.width - 2 * root.frame
        height: root.height - 2 * root.frame
        gradient: Gradient {
            GradientStop { position: 0.0; color: root.fillTop }
            GradientStop { position: 1.0; color: root.fillBottom }
        }
    }
    // A lighter line along the top of the fill, like light catching the glass.
    Rectangle {
        x: root.frame
        y: root.frame
        width: root.width - 2 * root.frame
        height: 4
        color: Qt.lighter(root.fillTop, 1.35)
    }

    Item {
        id: inside
        x: root.frame
        y: root.frame
        width: root.width - 2 * root.frame
        height: root.height - 2 * root.frame
    }
}
