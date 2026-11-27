pragma ComponentBehavior: Bound

import QtQuick
import "."

PixelGrid {
    required property Image imageItem
    required property Item viewportItem
    // The workspace's pixel-grid switch, passed in explicitly: this component used to
    // read it off the enclosing workspace root.
    required property bool pixelGridEnabled

    x: Math.max(0, imageItem.x)
    y: Math.max(0, imageItem.y)
    width: Math.max(0, Math.min(viewportItem.width, imageItem.x + imageItem.width) - x)
    height: Math.max(0, Math.min(viewportItem.height, imageItem.y + imageItem.height) - y)
    originX: imageItem.x - x
    originY: imageItem.y - y
    stepX: imageItem.sourceSize.width > 0 ? imageItem.width / imageItem.sourceSize.width : 0
    stepY: imageItem.sourceSize.height > 0 ? imageItem.height / imageItem.sourceSize.height : 0
    requested: pixelGridEnabled && imageItem.status === Image.Ready
    nearest: !imageItem.smooth
}
