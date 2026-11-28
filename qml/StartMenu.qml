import QtQuick
import HillClimb

// Title screen, over a looping video of the car driving across Grazing the
// Grass (MenuVideo.qml), with the car on the left. The title board drops in
// on its chains above the car, and the options slide in down the right-hand
// side. It has three pages: main (Play, Garage, Controls, Quit), mode (Normal,
// Rescue, Race) and map. Items marked locked are not built yet; choosing one
// only shows a notice.
Item {
    id: root

    property string courseSummary
    property var mapSummaries: []  // one line per map, shown under the buttons
    property string page: "main"
    property int selected: 0
    property bool showingControls: false
    property real time: 0
    property real noticeTime: -10  // when a locked item was last chosen

    // True on the first page, where Esc quits instead of going back.
    readonly property bool atTop: page === "main" && !showingControls

    // The options column, right of the car.
    readonly property real columnX: 1260
    readonly property real columnWidth: 640
    readonly property real columnCenter: columnX + columnWidth / 2

    // The options slide in just after the menu opens.
    readonly property real slide: easeOut(Math.min(Math.max((time - 0.35) / 0.6, 0), 1))

    readonly property var pages: ({
        "main": {
            heading: root.courseSummary,
            items: [
                { label: "PLAY", action: "mode" },
                { label: "GARAGE", locked: true },
                { label: "CONTROLS", action: "controls" },
                { label: "QUIT", action: "quit" },
            ]
        },
        "mode": {
            heading: "CHOOSE A MODE",
            back: "main",
            items: [
                { label: "NORMAL", action: "map" },
                { label: "RESCUE", locked: true },
                { label: "RACE", locked: true },
                { label: "BACK", action: "back" },
            ]
        },
        "map": {
            heading: "CHOOSE A MAP",
            back: "mode",
            items: [
                // Each map is harder than the one above it with bespoke terrain material & parallax.
                { label: "GRAZING THE GRASS", action: "play", map: 0, icon: "qrc:/assets/ui/map_icon_grassland.png", hint: root.mapSummaries[0] },
                { label: "BEACHDAY", action: "play", map: 1, icon: "qrc:/assets/ui/map_icon_beach.png", hint: root.mapSummaries[1] },
                { label: "SWAMPY VIBE", action: "play", map: 2, icon: "qrc:/assets/ui/map_icon_swamp.png", hint: root.mapSummaries[2] },
                { label: "ARCTIC ELEGANCE", action: "play", map: 3, icon: "qrc:/assets/ui/map_icon_snow.png", hint: root.mapSummaries[3] },
                { label: "THE REAL EXCURSION", action: "play", map: 4, icon: "qrc:/assets/ui/map_icon_moon.png", hint: root.mapSummaries[4] },
                { label: "BACK", action: "back" },
            ]
        },
    })
    readonly property var current: pages[page]
    readonly property var items: current.items
    readonly property var selectedItem: items[Math.min(selected, items.length - 1)]
    // Longer lists get slimmer, wider buttons so six fit above the footer.
    readonly property bool compact: items.length > 4

    signal playRequested(int map)
    signal quitRequested()

    function reset() {
        page = "main"
        selected = 0
        showingControls = false
        time = 0
        noticeTime = -10
    }

    function easeOut(t) {
        return 1 - Math.pow(1 - t, 3)
    }

    function advance(frameTime) {
        time += Math.min(Math.max(frameTime, 0), 0.034)
    }

    function itemRect(index) {
        // dialog_button.png (300x74): 1.2x normally; wider and slimmer when compact.
        return compact ? Qt.rect(columnCenter - 240, 236 + index * 92, 480, 76)
                       : Qt.rect(columnCenter - 180, 316 + index * 112, 360, 88.8)
    }

    function openPage(name) {
        page = name
        selected = 0
        noticeTime = -10
    }

    function goBack() {
        if (current.back !== undefined)
            openPage(current.back)
    }

    function activate(index) {
        const item = items[index]
        if (item.locked) {
            noticeTime = time
            return
        }
        switch (item.action) {
        case "mode": openPage("mode"); break
        case "map": openPage("map"); break
        case "back": goBack(); break
        case "controls": showingControls = true; break
        case "play": playRequested(item.map); break
        case "quit": quitRequested(); break
        }
    }

    function handleKey(key) {
        if (showingControls) {
            if (key === Qt.Key_Escape || key === Qt.Key_Return || key === Qt.Key_Enter
                    || key === Qt.Key_Space || key === Qt.Key_Backspace)
                showingControls = false
            return
        }
        if (key === Qt.Key_Escape || key === Qt.Key_Backspace)
            goBack()
        else if (key === Qt.Key_Up || key === Qt.Key_W)
            selected = (selected + items.length - 1) % items.length
        else if (key === Qt.Key_Down || key === Qt.Key_S)
            selected = (selected + 1) % items.length
        else if (key === Qt.Key_Return || key === Qt.Key_Enter || key === Qt.Key_Space)
            activate(selected)
    }

    // The looping video, covering the idle scene, over a still of its first
    // frame (shown until the video starts, or for good without Qt Multimedia).
    Image {
        anchors.fill: parent
        source: "qrc:/assets/menu/menu_drive_poster.jpg"
        fillMode: Image.PreserveAspectCrop
        smooth: true
    }

    Loader {
        anchors.fill: parent
        source: Qt.resolvedUrl("MenuVideo.qml")
        onLoaded: item.playing = Qt.binding(() => root.visible)
    }

    // Darken the right-hand side so the options read clearly over the clouds.
    Rectangle {
        x: root.columnX - 60
        width: parent.width - x
        height: parent.height
        opacity: root.slide
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Theme.rgb(6, 10, 16, 0) }
            GradientStop { position: 0.3; color: Theme.rgb(6, 10, 16, 150) }
            GradientStop { position: 1.0; color: Theme.rgb(6, 10, 16, 190) }
        }
    }

    // The title board, in the sky above the car: drops in on its chains like
    // the zone banner, then sways gently.
    Item {
        id: title

        readonly property real boardWidth: 760  // wooden_board.png at a uniform 1.06x
        readonly property real boardHeight: 135
        readonly property real centerX: 500
        readonly property real targetCenterY: 150
        readonly property real startCenterY: -200
        readonly property real t: root.time
        readonly property real dropT: Math.min(Math.max(t / 0.6, 0), 1)
        readonly property real centerY: t < 1.4
            ? startCenterY + (targetCenterY - startCenterY) * (1 - Math.pow(1 - dropT, 3))
              + 26 * Math.exp(-3.2 * t) * Math.sin(t * 15)
            : targetCenterY
        readonly property real swing: t < 1.4 ? 4 * Math.exp(-2.4 * t) * Math.sin(t * 9.5)
                                              : 0.4 * Math.sin(t * 2.2)
        readonly property real swingRadians: swing * Math.PI / 180

        function eyelet(side) {
            const ex = side * boardWidth * 0.35
            const ey = -boardHeight / 2 + 5
            const c = Math.cos(swingRadians)
            const s = Math.sin(swingRadians)
            return Qt.point(centerX + ex * c - ey * s, centerY + ex * s + ey * c)
        }

        anchors.fill: parent
        visible: !root.showingControls

        Chain { target: title.eyelet(-1) }
        Chain { target: title.eyelet(1) }

        Item {
            x: title.centerX
            y: title.centerY
            rotation: title.swing
            transformOrigin: Item.TopLeft

            Image {
                x: -title.boardWidth / 2
                y: -title.boardHeight / 2
                width: title.boardWidth
                height: title.boardHeight
                source: "qrc:/assets/ui/wooden_board.png"
                smooth: false
            }

            ShadowText {
                x: -title.boardWidth / 2
                y: -title.boardHeight / 2 + 2
                width: title.boardWidth
                height: title.boardHeight
                text: "HILL CLIMB RACING"
                font: Theme.pixelFont(27)
                color: Theme.rgb(255, 210, 50)
                shadowColor: Theme.rgb(25, 12, 6, 240)
                shadowX: 4
                shadowY: 4
            }
        }
    }

    Item {
        width: parent.width
        height: parent.height
        x: (1 - root.slide) * 720
        opacity: root.slide
        visible: !root.showingControls

        // 1. Page heading above the buttons.
        ShadowText {
            readonly property rect first: root.itemRect(0)

            x: root.columnX
            y: first.y - 120
            width: root.columnWidth
            height: 90
            text: root.current.heading
            font: Theme.uiFont(16)
            wrapMode: Text.WordWrap
            shadowX: 3
            shadowY: 3
        }

        // 2. Buttons. The highlighted one gets a pixel frame and arrow; the others are dimmed.
        Repeater {
            model: root.items

            Item {
                id: button

                required property int index
                required property var modelData
                readonly property bool locked: modelData.locked === true
                readonly property rect area: root.itemRect(index)
                readonly property bool isSelected: root.selected === index
                readonly property bool isPressed: buttonArea.pressed

                x: area.x
                y: area.y
                width: area.width
                height: area.height

                Rectangle {
                    visible: button.isSelected
                    x: -10
                    y: -10
                    width: button.width + 20
                    height: button.height + 20
                    color: Theme.rgb(8, 12, 16)
                }
                Rectangle {
                    visible: button.isSelected
                    x: -6
                    y: -6
                    width: button.width + 12
                    height: button.height + 12
                    color: Theme.rgb(255, 210, 50)
                }
                Image {
                    anchors.fill: parent
                    source: button.isPressed ? "qrc:/assets/ui/dialog_button_pressed.png" : "qrc:/assets/ui/dialog_button.png"
                    smooth: false
                }
                Rectangle {
                    visible: !button.isSelected
                    anchors.fill: parent
                    color: Theme.rgb(8, 12, 16, 80)
                }

                Image {
                    visible: button.modelData.icon !== undefined
                    x: 14
                    anchors.verticalCenter: parent.verticalCenter
                    width: root.compact ? 52 : 60
                    height: root.compact ? 52 : 60
                    source: button.modelData.icon || ""
                    smooth: false
                }

                ShadowText {
                    x: button.modelData.icon !== undefined ? 80 : 0
                    y: button.isPressed ? 2 : 0
                    width: button.modelData.icon !== undefined ? button.width - 90 : button.width
                    height: button.height
                    horizontalAlignment: button.modelData.icon !== undefined ? Text.AlignLeft : Text.AlignHCenter
                    text: button.modelData.label
                    font: Theme.pixelFont(root.compact ? 15 : 18)
                    color: button.locked ? Theme.rgb(150, 154, 162)
                         : button.isSelected ? Theme.rgb(255, 220, 60) : Theme.rgb(225, 228, 235)
                    shadowX: 3
                    shadowY: 3
                }

                // Tag beside items that are not built yet.
                ShadowText {
                    visible: button.locked
                    x: button.width + 18
                    width: 120
                    height: button.height
                    horizontalAlignment: Text.AlignLeft
                    text: "SOON"
                    font: Theme.uiFont(12)
                    color: Theme.rgb(255, 210, 50)
                    shadowX: 2
                    shadowY: 2
                }

                // A click only counts when released over the button it started on.
                MouseArea {
                    id: buttonArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onEntered: root.selected = button.index
                    onPositionChanged: root.selected = button.index
                    onPressed: root.selected = button.index
                    onClicked: root.activate(button.index)
                }
            }
        }

        // Pixel arrow beside the highlighted button, nudging in 4 px steps.
        Item {
            id: arrow

            readonly property rect target: root.itemRect(root.selected)
            readonly property real nudge: Math.floor((Math.sin(root.time * 6) + 1) * 1.5) * 4
            readonly property real tipX: target.x - 22 + nudge
            readonly property real tipY: Math.round((target.y + target.height / 2) / 4) * 4

            Repeater {
                model: 2 * 6

                Rectangle {
                    required property int index
                    readonly property bool outline: index < 6
                    readonly property int column: index % 6
                    readonly property real grow: outline ? 4 : 0
                    readonly property real halfHeight: (6 - column) * 4 + grow

                    x: arrow.tipX - 24 + column * 4 - grow
                    y: arrow.tipY - halfHeight
                    width: 4 + grow * 2
                    height: halfHeight * 2
                    color: outline ? Theme.rgb(8, 12, 16) : Theme.rgb(255, 210, 50)
                }
            }
        }

        // 3. What the highlighted item is. Choosing a locked item makes the
        // "coming soon" notice flash.
        ShadowText {
            readonly property real since: root.time - root.noticeTime
            readonly property bool flashing: since < 1.2
            readonly property rect last: root.itemRect(root.items.length - 1)

            x: root.columnX
            y: last.y + last.height + 26
            width: root.columnWidth
            height: 80
            wrapMode: Text.WordWrap
            text: root.selectedItem.locked ? root.selectedItem.label + "  •  COMING SOON"
                                           : (root.selectedItem.hint || "")
            font: Theme.uiFont(14)
            color: flashing && Math.floor(since * 8) % 2 === 0 ? Theme.rgb(255, 120, 60)
                 : root.selectedItem.locked ? Theme.rgb(255, 210, 50) : Theme.rgb(240, 245, 255)
            shadowX: 3
            shadowY: 3
        }

        // 4. Footer hint (keyboard only).
        ShadowText {
            visible: !Theme.touchUi
            x: root.columnX
            y: parent.height - 110
            width: root.columnWidth
            height: 80
            wrapMode: Text.WordWrap
            text: "UP / DOWN  SELECT   •   ENTER  CONFIRM\n" + (root.atTop ? "F11  FULLSCREEN" : "ESC  BACK")
            font: Theme.uiFont(12)
            color: Theme.rgb(240, 245, 255)
        }
    }

    ControlsPanel {
        anchors.fill: parent
        visible: root.showingControls
        onBackRequested: root.showingControls = false
    }
}
