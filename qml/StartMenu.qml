import QtQuick
import HillClimb

// Title screen, over a looping video of the car driving across Grazing the
// Grass (MenuVideo.qml), with the car on the left. The title board drops in
// on its chains above the car, and the options slide in down the right-hand
// side in role-playing-game menu windows (RpgWindow.qml): a small tab naming
// the page, the list with a bobbing pointer, and a box describing the
// highlighted choice. Its pages: main (Play, Garage, Controls, Quit), mode
// (Normal, Rescue, Race), map, race (an online race for 3, 4 or 5 players,
// plus the name to race under and the race server's address; see
// Multiplayer and MatchmakingPanel.qml), garage (the cars, bought with the
// coins saved up from runs) and upgrades (beach tyres, headlights). A badge
// by the page's name shows the coins saved. Items marked locked are not
// built yet; choosing one only shows a notice.
Item {
    id: root

    property var mapSummaries: []  // one line per map, shown under the buttons
    // Shown on the race page, and changed through editRequested.
    property string playerName
    property string serverAddress
    // The garage: the cars ({id, name, hint, price, owned}), the one
    // driven, and the game, for drawing them (GameController::carLook) and
    // for the coins and upgrades.
    property var cars: []
    property int car: 0
    property GameController game
    property string page: "main"
    property int selected: 0
    property bool showingControls: false
    property real time: 0
    property real noticeTime: -10  // when a locked item was last chosen
    // A note flashed in the description box in place of the hint, such as
    // a purchase, or how many more coins one needs; good is a success.
    property string notice: ""
    property bool noticeGood: false
    readonly property int wallet: game ? game.wallet : 0

    // 12,345 COINS
    function coinText(n) {
        return String(n).replace(/\B(?=(\d{3})+(?!\d))/g, ",") + " COINS"
    }
    function flashNotice(text, good) {
        notice = text
        noticeGood = good
        noticeTime = time
    }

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
            heading: "MAIN MENU",
            items: [
                { label: "PLAY", action: "mode", hint: "PICK A MODE AND A MAP, THEN CLIMB AS FAR AS YOUR FUEL WILL TAKE YOU" },
                { label: "GARAGE", action: "garage", hint: "CHOOSE THE CAR YOU DRIVE" },
                { label: "CONTROLS", action: "controls", hint: "SEE THE KEYS FOR GAS, BRAKE AND BOOST" },
                { label: "QUIT", action: "quit", hint: "LEAVE THE GAME" },
            ]
        },
        "mode": {
            heading: "CHOOSE A MODE",
            back: "main",
            items: [
                { label: "NORMAL", action: "map", hint: "DRIVE THROUGH EVERY STAGE TO THE FINISH, TOPPING UP FUEL ON THE WAY" },
                { label: "RESCUE", action: "rescue", hint: "DRIVE THE AMBULANCE ALL THE WAY TO THE HOSPITAL AT THE END OF THE MAP" },
                { label: "RACE", action: "race", hint: "RACE OTHER PLAYERS ONLINE TO THE FINISH. CRASH AND YOU GO BACK TO YOUR LAST CHECKPOINT" },
                { label: "BACK", action: "back", hint: "BACK TO THE MAIN MENU" },
            ]
        },
        "garage": {
            heading: "GARAGE",
            back: "main",
            items: root.cars.map(c => ({ label: c.name, action: "car", car: c.id, price: c.price, owned: c.owned,
                                         hint: c.owned ? c.hint : c.hint + "  •  " + root.coinText(c.price),
                                         value: c.id === root.car ? "DRIVING" : c.owned ? "OWNED" : root.coinText(c.price) }))
                       .concat([{ label: "UPGRADES", action: "upgrades", hint: "BEACH TYRES AND HEADLIGHTS, FITTED TO EVERY CAR YOU DRIVE" },
                                { label: "BACK", action: "back", hint: "BACK TO THE MAIN MENU" }])
        },
        "upgrades": {
            heading: "UPGRADES",
            back: "garage",
            items: [
                { label: "BEACH TYRES", action: "upgrade", upgrade: "beachTyres",
                  owned: root.game ? root.game.beachTyres : false,
                  price: root.game ? root.game.beachTyresPrice : 0,
                  value: root.game && root.game.beachTyres ? "FITTED" : root.coinText(root.game ? root.game.beachTyresPrice : 0),
                  hint: "WIDE, SOFT TYRES THAT FLOAT ON BEACHDAY'S SAND INSTEAD OF DIGGING IN, SO IT NO LONGER HOLDS YOU BACK" },
                { label: "HEADLIGHTS", action: "upgrade", upgrade: "headlights",
                  owned: root.game ? root.game.headlights : false,
                  price: root.game ? root.game.headlightsPrice : 0,
                  value: root.game && root.game.headlights ? "FITTED" : root.coinText(root.game ? root.game.headlightsPrice : 0),
                  hint: "LIGHTS THAT CUT A BEAM THROUGH ARCTIC ELEGANCE'S SNOWSTORMS, SO YOU CAN SEE THE GROUND AHEAD" },
                { label: "BACK", action: "back", hint: "BACK TO THE GARAGE" },
            ]
        },
        "race": {
            heading: "RACE ONLINE",
            back: "mode",
            items: [
                { label: "3 PLAYERS", action: "queue", players: 3, hint: "JOIN THE QUEUE FOR A 3-PLAYER RACE. THE FIRST THREE IN LINE RACE; WHOEVER WAITED LONGEST PICKS THE MAP AND LENGTH" },
                { label: "4 PLAYERS", action: "queue", players: 4, hint: "JOIN THE QUEUE FOR A 4-PLAYER RACE. THE FIRST FOUR IN LINE RACE; WHOEVER WAITED LONGEST PICKS THE MAP AND LENGTH" },
                { label: "5 PLAYERS", action: "queue", players: 5, hint: "JOIN THE QUEUE FOR A 5-PLAYER RACE. THE FIRST FIVE IN LINE RACE; WHOEVER WAITED LONGEST PICKS THE MAP AND LENGTH" },
                { label: "NAME", action: "edit", field: "name", value: root.playerName, hint: "THE NAME THE OTHER PLAYERS SEE OVER YOUR CAR" },
                { label: "SERVER", action: "edit", field: "server", value: root.serverAddress, hint: "THE RACE SERVER TO PLAY ON, LIKE 192.168.1.20 FOR ONE ON YOUR NETWORK (PORT 9001 UNLESS GIVEN)" },
                { label: "BACK", action: "back", hint: "BACK TO THE MODES" },
            ]
        },
        "map": {
            heading: root.rescue ? "RESCUE: PICK A MAP" : "CHOOSE A MAP",
            back: "mode",
            items: [
                // Each map is harder than the one above it with bespoke terrain material & parallax.
                { label: "GRAZING THE GRASS", action: "play", map: 0, icon: "qrc:/assets/ui/map_icon_grassland.png", hint: root.mapSummaries[0] },
                { label: "BEACHDAY", action: "play", map: 1, icon: "qrc:/assets/ui/map_icon_beach.png", hint: root.mapSummaries[1] },
                { label: "SWAMPY VIBE", action: "play", map: 2, icon: "qrc:/assets/ui/map_icon_swamp.png", hint: root.mapSummaries[2] },
                { label: "ARCTIC ELEGANCE", action: "play", map: 3, icon: "qrc:/assets/ui/map_icon_snow.png", hint: root.mapSummaries[3] },
                { label: "THE REAL EXCURSION", action: "play", map: 4, icon: "qrc:/assets/ui/map_icon_moon.png", hint: root.mapSummaries[4] },
                { label: "BACK", action: "back", hint: "BACK TO THE MODES" },
            ]
        },
    })
    readonly property var current: pages[page]
    readonly property var items: current.items
    readonly property var selectedItem: items[Math.min(selected, items.length - 1)]
    // Longer lists get slimmer rows so six fit above the footer.
    readonly property bool compact: items.length > 4

    // The list window: rows inside a 16 px frame and 12 px of padding.
    readonly property real rowHeight: items.length > 7 ? 64 : compact ? 72 : 84
    readonly property real listPadding: 28
    readonly property real listY: compact ? 228 : 290
    readonly property real listHeight: 2 * listPadding + items.length * rowHeight

    // Rescue mode was chosen: the maps lead to a rescue run.
    property bool rescue: false

    signal playRequested(int map)
    signal queueRequested(int players)
    signal editRequested(string field)
    signal carChosen(int car)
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
        return Qt.rect(columnX + listPadding, listY + listPadding + index * rowHeight,
                       columnWidth - 2 * listPadding, rowHeight)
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
        case "map":
            rescue = false
            openPage("map")
            break
        case "rescue":
            rescue = true
            openPage("map")
            break
        case "race": openPage("race"); break
        case "garage": openPage("garage"); break
        case "car":
            if (!game)
                break
            if (item.owned) {
                carChosen(item.car)
            } else if (game.buyCar(item.car)) {
                flashNotice("BOUGHT THE " + item.label + "!  NOW DRIVING IT", true)
                carChosen(item.car)
            } else {
                flashNotice("NOT ENOUGH COINS: THE " + item.label + " COSTS " + coinText(item.price)
                            + ". YOU HAVE " + coinText(wallet) + ". COLLECT MORE ON THE ROAD", false)
            }
            break
        case "upgrades": openPage("upgrades"); break
        case "upgrade":
            if (!game || item.owned)
                break
            if (game.buyUpgrade(item.upgrade))
                flashNotice(item.label + " FITTED!", true)
            else
                flashNotice("NOT ENOUGH COINS: " + item.label + " COST " + coinText(item.price)
                            + ". YOU HAVE " + coinText(wallet), false)
            break
        case "queue": queueRequested(item.players); break
        case "edit": editRequested(item.field); break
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

    // The garage's showroom: the highlighted car, large, on a floor, with a
    // tag if it is the one being driven. It covers the video's car.
    RpgWindow {
        id: showroom

        // The car to show: the highlighted one, or (on BACK) the one driven.
        readonly property int shown: root.selectedItem.car !== undefined ? root.selectedItem.car : root.car

        visible: (root.page === "garage" || root.page === "upgrades") && root.game !== null && !root.showingControls
        x: 100 - (1 - root.slide) * 400
        y: 272
        width: 940
        height: 700
        opacity: root.slide

        ShadowText {
            y: 20
            width: parent.width
            height: 56
            text: root.cars.length > showroom.shown ? root.cars[showroom.shown].name : ""
            font: Theme.pixelFont(20)
            color: Theme.rgb(255, 214, 90)
            shadowX: 3
            shadowY: 3
        }

        // The floor, a strip of stepped pixel tiles.
        Repeater {
            model: 26

            Rectangle {
                required property int index
                x: 24 + index * 32
                y: 520
                width: 32
                height: 12
                color: index % 2 ? Theme.rgb(52, 64, 110) : Theme.rgb(64, 78, 132)
            }
        }

        CarPreview {
            look: root.game ? root.game.carLook(showroom.shown, 0) : ({})
            // Wheels resting on the floor, at twice their size in a race.
            x: parent.width / 2
            y: 520 - (look.wheelY + look.wheelRadius) * scale
            scale: 2
            transformOrigin: Item.TopLeft
        }

        ShadowText {
            readonly property var model: root.cars.length > showroom.shown ? root.cars[showroom.shown] : null

            y: 560
            width: parent.width
            height: 48
            text: showroom.shown === root.car ? "DRIVING"
                : model && model.owned ? "OWNED"
                : model ? root.coinText(model.price) : ""
            font: Theme.uiFont(14)
            color: showroom.shown === root.car ? Theme.rgb(120, 220, 90)
                 : model && model.owned ? Theme.rgb(238, 234, 222)
                 : root.wallet >= (model ? model.price : 0) ? Theme.rgb(255, 214, 90) : Theme.rgb(255, 120, 60)
        }
        // The upgrades fitted, for every car.
        ShadowText {
            y: 610
            width: parent.width
            height: 40
            visible: root.game && (root.game.beachTyres || root.game.headlights)
            text: [root.game && root.game.beachTyres ? "BEACH TYRES" : "",
                   root.game && root.game.headlights ? "HEADLIGHTS" : ""].filter(t => t !== "").join("  •  ") + "  FITTED"
            font: Theme.uiFont(12)
            color: Theme.rgb(150, 200, 255)
        }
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

        // 1. A small tab window above the list, naming the page.
        RpgWindow {
            x: root.columnX
            y: root.listY - height - 12
            width: Math.min(root.columnWidth, headingMetrics.width + 2 * frame + 48)
            height: 76

            TextMetrics {
                id: headingMetrics
                font: Theme.pixelFont(14)
                text: root.current.heading
            }

            ShadowText {
                anchors.fill: parent
                text: root.current.heading
                font: Theme.pixelFont(14)
                color: Theme.rgb(255, 214, 90)
                shadowX: 3
                shadowY: 3
            }
        }

        // The coins saved up, at the right of the tab, where there is room
        // for it beside the page's name.
        RpgWindow {
            visible: ["main", "mode", "garage", "upgrades"].includes(root.page)
            x: root.columnX + root.columnWidth - width
            y: root.listY - height - 12
            width: walletMetrics.width + 2 * frame + 96
            height: 76

            TextMetrics {
                id: walletMetrics
                font: Theme.pixelFont(14)
                text: String(root.wallet).replace(/\B(?=(\d{3})+(?!\d))/g, ",")
            }

            // (Inside the window's frame, which the window insets its children by.)
            Image {
                x: 16
                y: (76 - 2 * 16 - height) / 2
                width: 40
                height: 40
                source: "qrc:/assets/ui/coin.png"
                smooth: false
            }
            ShadowText {
                x: 68
                width: walletMetrics.width + 8
                height: 76 - 2 * 16
                horizontalAlignment: Text.AlignLeft
                text: walletMetrics.text
                font: Theme.pixelFont(14)
                color: Theme.rgb(255, 214, 90)
                shadowX: 3
                shadowY: 3
            }
        }

        // 2. The list. The highlighted row gets a soft band and the pointer;
        // locked rows are greyed out and tagged.
        RpgWindow {
            x: root.columnX
            y: root.listY
            width: root.columnWidth
            height: root.listHeight
        }

        Repeater {
            model: root.items

            Item {
                id: row

                required property int index
                required property var modelData
                readonly property bool locked: modelData.locked === true
                readonly property bool hasIcon: modelData.icon !== undefined
                readonly property rect area: root.itemRect(index)
                readonly property bool isSelected: root.selected === index
                readonly property bool isPressed: rowArea.pressed

                x: area.x
                y: area.y
                width: area.width
                height: area.height

                // A dotted rule above BACK, setting it apart from the choices.
                RpgRule {
                    visible: row.modelData.action === "back" && row.index > 0
                    x: 12
                    y: -2
                    width: row.width - 24
                }

                RpgBand {
                    visible: row.isSelected
                    anchors.fill: parent
                    anchors.topMargin: 6
                    anchors.bottomMargin: 6
                }

                Image {
                    visible: row.hasIcon
                    x: 60
                    anchors.verticalCenter: parent.verticalCenter
                    width: 52
                    height: 52
                    source: row.modelData.icon || ""
                    smooth: false
                    opacity: row.isSelected ? 1 : 0.75
                }

                ShadowText {
                    x: row.hasIcon ? 128 : 64
                    y: row.isPressed ? 2 : 0
                    width: row.width - x - (row.locked ? 120 : row.modelData.value !== undefined ? 300 : 12)
                    height: row.height
                    horizontalAlignment: Text.AlignLeft
                    text: row.modelData.label
                    font: Theme.pixelFont(root.compact ? 15 : 18)
                    color: row.locked ? Theme.rgb(118, 122, 142)
                         : row.isSelected ? Theme.rgb(255, 222, 90) : Theme.rgb(238, 234, 222)
                    shadowColor: Theme.rgb(6, 6, 18, 230)
                    shadowX: 3
                    shadowY: 3
                }

                // Tag on items that are not built yet.
                ShadowText {
                    visible: row.locked
                    x: row.width - 116
                    width: 104
                    height: row.height
                    horizontalAlignment: Text.AlignRight
                    text: "SOON"
                    font: Theme.uiFont(12)
                    color: Theme.rgb(204, 146, 54)
                    shadowX: 2
                    shadowY: 2
                }

                // A setting's current value, at the right.
                Text {
                    visible: row.modelData.value !== undefined
                    x: row.width - 316
                    width: 300
                    height: row.height
                    horizontalAlignment: Text.AlignRight
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideLeft
                    textFormat: Text.PlainText
                    text: row.modelData.value || ""
                    font: Theme.uiFont(12)
                    color: row.isSelected ? Theme.rgb(255, 222, 90) : Theme.rgb(160, 175, 210)
                }

                // A click only counts when released over the row it started on.
                MouseArea {
                    id: rowArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onEntered: root.selected = row.index
                    onPositionChanged: root.selected = row.index
                    onPressed: root.selected = row.index
                    onClicked: root.activate(row.index)
                }
            }
        }

        // The pointer at the left of the highlighted row.
        RpgPointer {
            readonly property rect target: root.itemRect(root.selected)
            x: target.x + 44
            y: Math.round((target.y + target.height / 2) / 4) * 4
        }

        // 3. A box describing the highlighted item. Choosing a locked item
        // makes its "coming soon" notice flash.
        RpgWindow {
            x: root.columnX
            y: root.listY + root.listHeight + 12
            width: root.columnWidth
            height: 128

            ShadowText {
                readonly property real since: root.time - root.noticeTime
                readonly property bool flashing: since < 1.2
                readonly property bool noticing: root.notice !== "" && since < 3.5

                x: 16
                width: parent.width - 32
                height: parent.height
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.WordWrap
                text: noticing ? root.notice
                    : root.selectedItem.locked ? root.selectedItem.label + "  •  COMING SOON"
                    : (root.selectedItem.hint || "")
                font: Theme.uiFont(14)
                color: noticing && root.noticeGood ? Theme.rgb(140, 235, 110)
                     : flashing && Math.floor(since * 8) % 2 === 0 ? Theme.rgb(255, 120, 60)
                     : noticing ? Theme.rgb(255, 150, 90)
                     : root.selectedItem.locked ? Theme.rgb(255, 214, 90) : Theme.rgb(238, 234, 222)
                shadowColor: Theme.rgb(6, 6, 18, 230)
                shadowX: 2
                shadowY: 2
            }
        }

        // 4. Footer hint (keyboard only).
        ShadowText {
            visible: !Theme.touchUi
            x: root.columnX
            y: parent.height - 100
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
