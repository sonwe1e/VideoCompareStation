pragma ComponentBehavior: Bound

import QtQuick
import "."

// The drag-selection rectangle, shared by the slot viewports and the wipe/fade overlays.
Rectangle {
    required property bool active
    required property point start
    required property point current

    z: 25
    visible: active
    x: Math.min(start.x, current.x)
    y: Math.min(start.y, current.y)
    width: Math.abs(current.x - start.x)
    height: Math.abs(current.y - start.y)
    color: Theme.selectionFill
    border.color: Theme.accent
    border.width: 1
}
