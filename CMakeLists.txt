cmake_minimum_required(VERSION 3.21)

project(HillClimbQt VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick Network OPTIONAL_COMPONENTS Multimedia ShaderTools)

qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(HillClimbQt WIN32
    src/main.cpp
    src/physics/physics.cpp
    src/physics/physics.h
    src/terrain/terrain.cpp
    src/terrain/terrain.h
    src/terrain/procedural.cpp
    src/terrain/procedural.h
    src/terrain/bridge.cpp
    src/terrain/bridge.h
    src/vehicle/vehicle.cpp
    src/vehicle/vehicle.h
    src/core/game_core.cpp
    src/core/game_core.h
    src/render/terrain_raster.cpp
    src/render/terrain_raster.h
    src/quick/sprite_provider.cpp
    src/quick/sprite_provider.h
    src/net/websocket_client.cpp
    src/net/websocket_client.h
)

# The themed assets are tens of MB. Compiling them as generated C++ runs the
# compiler out of memory, so embed them as a ready-made object file instead.
set_source_files_properties(resources.qrc PROPERTIES SKIP_AUTORCC ON)
qt_add_big_resources(HILLCLIMB_BIG_RESOURCES resources.qrc)
target_sources(HillClimbQt PRIVATE ${HILLCLIMB_BIG_RESOURCES})

# Background music: whatever MP3 files are in assets/audio/music/ (kept out
# of git), built in as qrc:/assets/audio/music/<name>, played in turn by
# qml/Sounds.qml. Re-run CMake after adding or removing songs.
file(GLOB HILLCLIMB_MUSIC CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/audio/music/*.mp3")
if(HILLCLIMB_MUSIC)
    set(HILLCLIMB_MUSIC_QRC "${CMAKE_CURRENT_BINARY_DIR}/music.qrc")
    set(HILLCLIMB_MUSIC_XML "<RCC>
    <qresource prefix=\"/assets/audio/music\">
")
    foreach(song IN LISTS HILLCLIMB_MUSIC)
        get_filename_component(song_name "${song}" NAME)
        string(APPEND HILLCLIMB_MUSIC_XML "        <file alias=\"${song_name}\">${song}</file>
")
    endforeach()
    string(APPEND HILLCLIMB_MUSIC_XML "    </qresource>
</RCC>
")
    file(WRITE "${HILLCLIMB_MUSIC_QRC}" "${HILLCLIMB_MUSIC_XML}")
    qt_add_big_resources(HILLCLIMB_MUSIC_RESOURCES "${HILLCLIMB_MUSIC_QRC}")
    target_sources(HillClimbQt PRIVATE ${HILLCLIMB_MUSIC_RESOURCES})
endif()

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(HillClimbQt
    URI HillClimb
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/ShadowText.qml
        qml/RpgWindow.qml
        qml/RpgPointer.qml
        qml/RpgBand.qml
        qml/RpgRule.qml
        qml/HudLabel.qml
        qml/Chain.qml
        qml/Background.qml
        qml/FinishLine.qml
        qml/Pickups.qml
        qml/Bridges.qml
        qml/Quicksand.qml
        qml/Rain.qml
        qml/Lightning.qml
        qml/IceBreak.qml
        qml/Snowstorm.qml
        qml/Asteroids.qml
        qml/GravityWells.qml
        qml/Car.qml
        qml/Hud.qml
        qml/Speedometer.qml
        qml/Pedals.qml
        qml/ZoneBanner.qml
        qml/GameOverlay.qml
        qml/StartMenu.qml
        qml/MenuVideo.qml
        qml/ControlsPanel.qml
        qml/RaceCars.qml
        qml/RaceCheckpoints.qml
        qml/RaceHud.qml
        qml/MatchmakingPanel.qml
        qml/TextEntryPanel.qml
        qml/CarPreview.qml
        qml/Hospital.qml
        qml/Sounds.qml
    SOURCES
        src/quick/game_controller.cpp
        src/quick/game_controller.h
        src/quick/terrain_item.cpp
        src/quick/terrain_item.h
        src/net/multiplayer.cpp
        src/net/multiplayer.h
)

target_include_directories(HillClimbQt PRIVATE src src/quick src/net)

# Online races talk to the race server (server/) over a WebSocket, built on
# Qt Network (src/net/websocket_client.cpp).
target_link_libraries(HillClimbQt PRIVATE Qt6::Quick Qt6::Network)

# The start menu plays a looping video behind it (qml/MenuVideo.qml).
# Without Qt Multimedia it shows a still from the video instead.
if(TARGET Qt6::Multimedia)
    target_link_libraries(HillClimbQt PRIVATE Qt6::Multimedia)
endif()

# Arctic Elegance's snowstorm fog (qml/Snowstorm.qml) is a fragment shader,
# compiled with Qt Shader Tools. Without them the storm has only its snow.
if(TARGET Qt6::ShaderTools)
    qt_add_shaders(HillClimbQt "hillclimb_shaders"
        PREFIX "/"
        FILES shaders/snowstorm.frag
    )
endif()

set_target_properties(HillClimbQt PROPERTIES
    QT_ANDROID_PACKAGE_NAME org.hcr.hillclimb
    QT_ANDROID_APP_NAME "Just Driving"
    # The launcher icon: android/res/mipmap-*/ic_launcher.png.
    QT_ANDROID_APP_ICON "@mipmap/ic_launcher"
    # Our manifest locks the screen to landscape from launch.
    QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
)

if(MSVC)
    target_compile_options(HillClimbQt PRIVATE /W4 /permissive-)
else()
    target_compile_options(HillClimbQt PRIVATE -Wall -Wextra -Wpedantic)
endif()

# The executable's icon on Windows (app.rc, assets/icon/icon.ico).
if(WIN32)
    target_sources(HillClimbQt PRIVATE app.rc)
endif()

install(TARGETS HillClimbQt
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}  # on Android the app is a library
)
