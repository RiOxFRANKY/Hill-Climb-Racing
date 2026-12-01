import QtQuick
import HillClimb

// Rescue mode's goal: the hospital at the end of the course, standing where
// the finish line would be. Its door is just past the finish, so the
// ambulance pulls up at the entrance. Main.qml draws it behind the ground,
// which hides the foot of its driveway.
Item {
    id: root

    // The ground under the finish, on screen.
    property point base

    // In assets/rescue/hospital.png: the bottom of the building, and the
    // middle of its doors.
    readonly property real groundY: 623
    readonly property real doorX: 665
    // How far past the finish the doors are.
    readonly property real doorAhead: 60

    x: base.x
    y: base.y

    Image {
        x: root.doorAhead - root.doorX
        y: -root.groundY
        // Only worth drawing when it is on screen.
        visible: root.base.x > -1200 && root.base.x < 1920 + 800
        source: "qrc:/assets/rescue/hospital.png"
        smooth: false
    }
}
