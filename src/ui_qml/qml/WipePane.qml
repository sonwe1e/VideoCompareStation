pragma ComponentBehavior: Bound

import QtQuick
import "."

// One clipped half of the split (wipe) view: the image drawn in the overlay's shared geometry,
// plus the pixel grid. The overlay owns the draw rectangle and the split; the pane only shows
// the side it was created for, so the two halves cannot disagree about the mapping.
Item {
    id: pane

    required property bool secondary
    // The wipe overlay that owns the shared draw geometry and the split. It is typed `var`
    // because the four members this pane reads - drawX/drawY/drawWidth/drawHeight - are the
    // overlay's own readonly properties, not part of Item, so a typed property cannot describe
    // the contract and qmllint reports every read as a missing property.
    required property var overlayItem
    property var imageReview
    property bool pixelGridEnabled
    property var smoothSampling

    readonly property Image imageItem: planeImage
    clip: true

    Item {
        x: -pane.x
        y: -pane.y
        width: pane.overlayItem.width
        height: pane.overlayItem.height

        Image {
            id: planeImage

            objectName: pane.secondary ? "wipeSecondaryImage" : "wipePrimaryImage"
            x: pane.overlayItem.drawX
            y: pane.overlayItem.drawY
            width: pane.overlayItem.drawWidth
            height: pane.overlayItem.drawHeight
            source: pane.imageReview && pane.imageReview.contentGeneration >= 0 && pane.overlayItem.visible ? pane.imageReview.imageUrl(pane.secondary ? 3 : 2) : ""
            fillMode: Image.Stretch
            asynchronous: false
            cache: false
            smooth: pane.smoothSampling ? pane.smoothSampling(planeImage) : true
        }
    }
    ImagePixelGrid {
        objectName: pane.secondary ? "imagePixelGrid-wipeB" : "imagePixelGrid-wipeA"
        pixelGridEnabled: pane.pixelGridEnabled
        imageItem: planeImage
        imageX: planeImage.x - pane.x
        imageY: planeImage.y - pane.y
        viewportItem: pane
    }
}
