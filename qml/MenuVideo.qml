import QtQuick
import QtMultimedia

// The start menu's background: the car driving across Grazing the Grass, a
// silent clip that loops seamlessly (its last second fades into its first).
// StartMenu loads this file on its own, over a still of the clip's first
// frame, so if Qt Multimedia is missing the menu just shows the still.
Item {
    id: root

    // Plays only while the menu is showing.
    property bool playing: true

    onPlayingChanged: playing ? player.play() : player.pause()

    VideoOutput {
        id: output
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectCrop
    }

    MediaPlayer {
        id: player
        source: "qrc:/assets/menu/menu_drive.mp4"
        videoOutput: output
        loops: MediaPlayer.Infinite
    }

    Component.onCompleted: {
        if (playing)
            player.play()
    }
}
