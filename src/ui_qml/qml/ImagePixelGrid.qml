pragma ComponentBehavior: Bound

import QtQuick
import "."

PixelGrid {
    required property Image imageItem
    required property Item viewportItem
    // The workspace's pixel-grid switch, passed in explicitly: this component used to
    // read it off the enclosing workspace root.
    required property bool pixelGridEnabled

    // Image origin in the viewport that clips this grid.
    property real imageX: imageItem.x
    property real imageY: imageItem.y
    x: Math.max(0, imageX)
    y: Math.max(0, imageY)
    width: Math.max(0, Math.min(viewportItem.width, imageX + imageItem.width) - x)
    height: Math.max(0, Math.min(viewportItem.height, imageY + imageItem.height) - y)
    originX: imageX - x
    originY: imageY - y
    stepX: imageItem.sourceSize.width > 0 ? imageItem.width / imageItem.sourceSize.width : 0
    stepY: imageItem.sourceSize.height > 0 ? imageItem.height / imageItem.sourceSize.height : 0
    requested: pixelGridEnabled && imageItem.status === Image.Ready
    nearest: !imageItem.smooth
}
