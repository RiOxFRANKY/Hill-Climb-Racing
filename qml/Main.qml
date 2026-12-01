import QtQuick
import QtQuick.Window
import HillClimb

Window {
    id: window

    property bool startInGame: false
    property string startMenuPage: "main"
    // Headlights cut through Arctic Elegance's snowstorms. They are bought in
    // the garage (controller.headlights); --headlights fits them for a run.
    property bool headlights: false
    // --rescue: start (with --play) in rescue mode.
    property bool startRescue: false
    property bool inMenu: !startInGame

    Component.onCompleted: {
        menu.openPage(startMenuPage)
        controller.rescue = startRescue
    }
    readonly property bool isAndroid: Qt.platform.os === "android"

    width: 1920
    height: 1080
    minimumWidth: 1920 / 4
    minimumHeight: 1080 / 4
    visible: true
    visibility: isAndroid ? Window.FullScreen : Window.Windowed
    color: "black"
    title: "Just Driving"

    onActiveChanged: {
        if (!active)
            controller.clearKeys()
    }

    function openMenu() {
        // The menu sits over the idle car at the start line. Leaving an
        // online race puts the normal course back.
        inMenu = true
        menu.reset()
        if (race.active)
            race.leaveRace()
        // The menu shows the garage's car again.
        controller.rescue = false
        controller.restart()
    }

    function startGame(map) {
        inMenu = false
        // Switching maps builds the new course; the same map just restarts.
        if (map !== undefined && map !== controller.map)
            controller.selectMap(map)
        else
            controller.restart()
    }

    function toggleFullScreen() {
        if (isAndroid)
            return
        visibility = visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen
        // Keys held across the switch may never see their release event.
        controller.clearKeys()
    }

    function handleKeyPress(event) {
        const key = event.key
        // Android's Back button does what Esc does on a keyboard.
        const escape = key === Qt.Key_Escape || key === Qt.Key_Back
        event.accepted = true

        if (event.isAutoRepeat) {
            // Holding Up/Down in the menu keeps moving the selection.
            if (inMenu && !escape && key !== Qt.Key_Return && key !== Qt.Key_Enter && key !== Qt.Key_Space)
                menu.handleKey(key)
            return
        }

        const altEnter = (key === Qt.Key_Return || key === Qt.Key_Enter) && (event.modifiers & Qt.AltModifier)
        if (key === Qt.Key_F11 || altEnter) {
            toggleFullScreen()
        } else if (escape && !isAndroid && visibility === Window.FullScreen && !(inMenu && !menu.atTop)) {
            // Esc leaves fullscreen first, unless it is stepping back through the menu.
            toggleFullScreen()
        } else if (textEntry.visible) {
            // The text box has the keys; anything it lets through is ignored.
        } else if (inMenu && matchmaking.visible) {
            // Looking for a race: Esc cancels; so does Enter, except for a
            // host picking the race, whose keys go to the choices.
            if (escape)
                matchmaking.cancelRequested()
            else if (matchmaking.picking)
                matchmaking.handleKey(key)
            else if (key === Qt.Key_Return || key === Qt.Key_Enter || key === Qt.Key_Space)
                matchmaking.cancelRequested()
        } else if (inMenu) {
            // Esc goes back a page; on the first page it quits.
            if (escape && menu.atTop)
                Qt.quit()
            else
                menu.handleKey(escape ? Qt.Key_Escape : key)
        } else if (escape) {
            openMenu()
        } else if (race.active) {
            // An online race: no pausing (the others carry on). R goes back
            // to the last checkpoint; Enter leaves the results.
            if (race.status === "results") {
                if (key === Qt.Key_Return || key === Qt.Key_Enter || key === Qt.Key_Space)
                    openMenu()
            } else if (key === Qt.Key_R) {
                if (!race.holding && !controller.finished)
                    controller.restart()
            } else if (key !== Qt.Key_P) {
                controller.pressKey(key)
            }
        } else if (overlay.visible && [Qt.Key_Up, Qt.Key_Down, Qt.Key_W, Qt.Key_S,
                                       Qt.Key_Return, Qt.Key_Enter, Qt.Key_Space].includes(key)) {
            // The pause and game-over box's choices.
            overlay.handleKey(key)
        } else if (key === Qt.Key_R) {
            controller.restart()
        } else if (key === Qt.Key_P) {
            controller.togglePause()
        } else {
            controller.pressKey(key)
        }
    }

    GameController {
        id: controller
    }

    // Online races (see src/net/multiplayer.h).
    Multiplayer {
        id: race
        game: controller
        onRaceStarting: {
            matchmaking.shown = false
            window.inMenu = false
        }
    }

    FrameAnimation {
        running: true
        onTriggered: {
            if (window.inMenu)
                menu.advance(frameTime)
            else if (!race.holding)  // the car waits at the start during a race's countdown
                controller.tick(frameTime)
            race.update(frameTime)
        }
    }

    // The scene is always laid out at 1920x1080 and scaled to fit the window,
    // keeping its 16:9 shape, centred, with black bars filling any spare space.
    Item {
        id: stage
        objectName: "stage"

        readonly property real fit: Math.min(window.width / width, window.height / height)

        width: 1920
        height: 1080
        x: (window.width - width * fit) / 2
        y: (window.height - height * fit) / 2
        scale: fit
        transformOrigin: Item.TopLeft
        clip: true
        focus: true

        Keys.onPressed: event => window.handleKeyPress(event)
        Keys.onReleased: event => {
            if (!event.isAutoRepeat)
                controller.releaseKey(event.key)
            event.accepted = true
        }

        // The game world, which an asteroid hitting nearby shakes (and
        // zooms in a touch, so the shake never shows past its edges).
        Item {
            id: world

            readonly property real zoom: 1 + asteroids.shakeAmount * 2.4 / 1080

            anchors.fill: parent
            transform: [
                Scale {
                    origin.x: 960
                    origin.y: 540
                    xScale: world.zoom
                    yScale: world.zoom
                },
                Translate {
                    x: asteroids.shake.x
                    y: asteroids.shake.y
                }
            ]

            Background {
                anchors.fill: parent
                cameraX: controller.cameraX
                map: controller.map
            }
            // The moon's gravity wells, behind the ground so it cuts them off.
            GravityWells {
                anchors.fill: parent
                game: controller
                part: "field"
            }
            // Rescue mode's goal, behind the ground so its driveway sinks
            // into the road.
            Hospital {
                visible: controller.rescue
                base: controller.finishPos
            }
            TerrainItem {
                game: controller
            }
            Bridges {
                anchors.fill: parent
                game: controller
            }
            FinishLine {
                visible: !controller.rescue && base.x >= -200 && base.x <= 1920 + 200
                base: controller.finishPos
            }
            Pickups {
                anchors.fill: parent
                game: controller
                animationTime: window.inMenu ? menu.time : controller.survivalTime
            }
            GravityWells {
                anchors.fill: parent
                game: controller
                part: "ground"
            }
            // Arctic Elegance's snowstorm, behind the car: the snow that hides
            // the ground, and the far flakes.
            Snowstorm {
                anchors.fill: parent
                game: controller
                time: window.inMenu ? menu.time : controller.survivalTime
                headlights: window.headlights || controller.headlights
            }
            // An online race's checkpoints and the other players' cars,
            // behind the player's own.
            RaceCheckpoints {
                anchors.fill: parent
                game: controller
                race: race
            }
            RaceCars {
                anchors.fill: parent
                game: controller
                race: race
            }
            Car {
                anchors.fill: parent
                game: controller
            }
            // Tyres sunk into sand or mud: a copy of the ground, drawn over the
            // car but only in a band around the tyres (from their centres down),
            // hides the part of each tyre below the surface, so it really sinks
            // into the same sand or mud. Only drawn while a tyre is sunk.
            Item {
                id: tyreGround

                readonly property real fromX: Math.min(controller.rearWheelPos.x, controller.frontWheelPos.x) - 64
                readonly property real toX: Math.max(controller.rearWheelPos.x, controller.frontWheelPos.x) + 64
                readonly property real fromY: Math.min(controller.rearWheelPos.y, controller.frontWheelPos.y)
                readonly property real toY: Math.max(controller.rearWheelPos.y, controller.frontWheelPos.y) + 64

                visible: controller.tyresSunk && !controller.stuck
                x: fromX
                y: fromY
                width: toX - fromX
                height: toY - fromY
                clip: true

                Item {
                    x: -tyreGround.x
                    y: -tyreGround.y
                    width: 1920
                    height: 1080

                    TerrainItem {
                        game: controller
                    }
                }
            }
            // A car caught in quicksand sinks below the ground's surface. A second
            // copy of the ground, drawn over the car while it sinks, hides
            // whatever has gone under, so it disappears into the same sand.
            TerrainItem {
                game: controller
                visible: controller.stuck && !controller.throughIce
            }
            Quicksand {
                anchors.fill: parent
                game: controller
            }
            // A frozen lake's ice broken by a hard landing, and a car that fell
            // through it sinking into the water. The lake (ice, water and bed) is
            // drawn again over the car, a little
            // see-through, so the car shows dimly through the water; IceBreak
            // then opens the hole in the ice and adds the cracks, floating
            // chunks and splash.
            Item {
                id: lakeOver

                readonly property var lake: controller.brokenLake

                visible: controller.iceBroken && lake.x !== undefined
                x: lake.x ?? 0
                y: (lake.y ?? 0) - 8
                width: lake.width ?? 0
                height: Math.max(0, 1080 - y)
                clip: true
                opacity: 0.86

                Item {
                    x: -lakeOver.x
                    y: -lakeOver.y
                    width: 1920
                    height: 1080

                    TerrainItem {
                        game: controller
                    }
                }
            }
            IceBreak {
                anchors.fill: parent
                game: controller
            }
            // The snowstorm's near flakes, over the car; and rain and lightning on
            // Swampy Vibe, over the scene but under the HUD.
            Snowstorm {
                anchors.fill: parent
                game: controller
                time: window.inMenu ? menu.time : controller.survivalTime
                front: true
            }
            Rain {
                anchors.fill: parent
                game: controller
                time: window.inMenu ? menu.time : controller.survivalTime
            }
            Lightning {
                anchors.fill: parent
                game: controller
                time: window.inMenu ? menu.time : controller.survivalTime
            }
            // Asteroids falling on The Real Excursion, over the car.
            Asteroids {
                id: asteroids
                anchors.fill: parent
                game: controller
            }
        }

        Item {
            anchors.fill: parent
            visible: !window.inMenu
            enabled: !window.inMenu

            Pedals {
                anchors.fill: parent
                game: controller
            }
            Speedometer {
                anchors.fill: parent
                game: controller
            }
            GravityWells {
                anchors.fill: parent
                game: controller
                part: "label"
            }
            Hud {
                anchors.fill: parent
                game: controller
                // No pausing an online race: the others carry on.
                onPauseRequested: if (!race.active) controller.togglePause()
                onRestartRequested: controller.restart()
                onMenuRequested: window.openMenu()
            }
            ZoneBanner {
                anchors.fill: parent
                game: controller
            }
            GameOverlay {
                id: overlay
                anchors.fill: parent
                // An online race has its own (RaceHud): crashes respawn.
                visible: !race.active && (controller.paused || controller.gameOver)
                game: controller
                onResumeRequested: controller.togglePause()
                onRestartRequested: controller.restart()
                onMenuRequested: window.openMenu()
            }
            RaceHud {
                anchors.fill: parent
                game: controller
                race: race
                onMenuRequested: window.openMenu()
            }
        }

        StartMenu {
            id: menu
            anchors.fill: parent
            visible: window.inMenu
            enabled: window.inMenu
            mapSummaries: [0, 1, 2, 3, 4].map(i => controller.mapSummary(i))
            onPlayRequested: map => {
                controller.rescue = menu.rescue
                window.startGame(map)
            }
            onQueueRequested: players => {
                matchmaking.shown = true
                race.joinQueue(players)
            }
            playerName: race.playerName
            serverAddress: race.serverAddress
            game: controller
            cars: controller.cars
            car: controller.car
            onCarChosen: car => controller.car = car
            onEditRequested: field => {
                textEntry.field = field
                if (field === "name")
                    textEntry.open("YOUR NAME", "UP TO 16 LETTERS, SHOWN OVER YOUR CAR IN ONLINE RACES",
                                   race.playerName, 16)
                else
                    textEntry.open("RACE SERVER", "AN ADDRESS LIKE 192.168.1.20 OR RACE.EXAMPLE.COM:9001",
                                   race.serverAddress, 128, Qt.ImhUrlCharactersOnly)
            }
            onQuitRequested: Qt.quit()
        }

        // Typing the name or the race server's address.
        TextEntryPanel {
            id: textEntry

            property string field

            anchors.fill: parent
            onSubmitted: text => {
                if (field === "name") {
                    if (text.trim() === "") {
                        error = "THE NAME CANNOT BE EMPTY"
                        return
                    }
                    race.playerName = text
                } else {
                    if (race.normalizeServer(text) === "") {
                        error = "THAT IS NOT A SERVER ADDRESS. TRY ONE LIKE 192.168.1.20 OR HOST:9001"
                        return
                    }
                    race.serverUrl = text
                }
                close()
            }
            // Keys go back to the game once the window closes.
            onClosed: stage.forceActiveFocus()
        }

        // Looking for an online race, over the menu.
        MatchmakingPanel {
            id: matchmaking
            objectName: "matchmaking"

            property bool shown: false

            anchors.fill: parent
            visible: shown && window.inMenu
            race: race
            onCancelRequested: {
                race.cancel()
                shown = false
            }
        }

        // Music and sound effects (Sounds.qml), loaded on their own so the
        // game still runs without Qt Multimedia.
        Loader {
            source: Qt.resolvedUrl("Sounds.qml")
            onLoaded: {
                item.tracks = controller.musicTracks()
                item.coins = Qt.binding(() => controller.coins)
                // The siren sounds while the ambulance is on the road.
                item.siren = Qt.binding(() => controller.rescue && !window.inMenu && !controller.paused
                                              && !controller.gameOver)
            }
        }

        // Hide the mouse pointer while racing.
        MouseArea {
            anchors.fill: parent
            enabled: !window.inMenu
            acceptedButtons: Qt.NoButton
            hoverEnabled: true
            cursorShape: Qt.BlankCursor
        }
    }
}
