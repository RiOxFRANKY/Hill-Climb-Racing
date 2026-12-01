import QtQuick
import QtMultimedia

// The game's sounds:
//  - the background music: the songs in assets/audio/music/ (kept out of
//    git; see CMakeLists.txt), played one after another and round again,
//    quietly, all the time;
//  - a chime for each coin picked up (assets/audio/coin.wav);
//  - the ambulance's siren, looping while it is on the road in rescue mode
//    (assets/audio/siren.wav).
// The coin and siren are made by tools/make_sounds.py; either can be
// replaced by a WAV file of the same name. Main.qml loads this on its own,
// so without Qt Multimedia the game simply has no sound.
Item {
    id: root

    // The songs, as qrc URLs (GameController::musicTracks).
    property var tracks: []
    // The run's coins: a chime whenever they go up.
    property int coins: 0
    // Whether the siren is sounding.
    property bool siren: false

    property int heardCoins: 0
    property int track: 0

    onCoinsChanged: {
        if (coins > heardCoins)
            coin.play()
        heardCoins = coins
    }
    onSirenChanged: siren ? sirenSound.play() : sirenSound.stop()
    onTracksChanged: {
        track = 0
        playTrack()
    }

    function playTrack() {
        if (tracks.length === 0)
            return
        music.source = tracks[track % tracks.length]
        music.play()
    }

    SoundEffect {
        id: coin
        source: "qrc:/assets/audio/coin.wav"
        volume: 0.5
    }

    SoundEffect {
        id: sirenSound
        source: "qrc:/assets/audio/siren.wav"
        loops: SoundEffect.Infinite
        volume: 0.3
    }

    // Low, under everything else. At the end of a song the next one starts,
    // and after the last, the first again.
    MediaPlayer {
        id: music
        audioOutput: AudioOutput {
            volume: 0.12
        }
        onMediaStatusChanged: {
            if (mediaStatus === MediaPlayer.EndOfMedia) {
                root.track = (root.track + 1) % Math.max(1, root.tracks.length)
                root.playTrack()
            }
        }
    }
}
