pragma ComponentBehavior: Bound

import QtQuick
import "."

Item {
    id: handleArea

    required property string handleMode
    required property Item targetViewport
    required property var overlayParent

    width: 22
    height: 22
    z: 32

    // Corner L-bracket decoration
    Item {
        anchors.fill: parent
        visible: handleArea.handleMode === "tl" || handleArea.handleMode === "tr" || handleArea.handleMode === "bl" || handleArea.handleMode === "br"

        Rectangle {
            width: 14
            height: 3
            color: Theme.cropHandle
            x: handleArea.handleMode.indexOf("l") !== -1 ? 10 : (parent.width - 10 - width)
            y: handleArea.handleMode.indexOf("t") !== -1 ? 10 : (parent.height - 10 - height)

            Rectangle {
                anchors.fill: parent
                anchors.margins: -1
                z: -1
                color: "transparent"
                border.color: Theme.cropHandleHalo
                border.width: 1
            }
        }
        Rectangle {
            width: 3
            height: 14
            color: Theme.cropHandle
            x: handleArea.handleMode.indexOf("l") !== -1 ? 10 : (parent.width - 10 - width)
            y: handleArea.handleMode.indexOf("t") !== -1 ? 10 : (parent.height - 10 - height)

            Rectangle {
                anchors.fill: parent
                anchors.margins: -1
                z: -1
                color: "transparent"
                border.color: Theme.cropHandleHalo
                border.width: 1
            }
        }
    }

    // Edge horizontal pill (t, b)
    Rectangle {
        visible: handleArea.handleMode === "t" || handleArea.handleMode === "b"
        anchors.centerIn: parent
        width: 18
        height: 4
        radius: Theme.radiusNano
        color: Theme.cropHandle

        Rectangle {
            anchors.fill: parent
            anchors.margins: -1
            radius: Theme.radiusNano
            z: -1
            color: "transparent"
            border.color: Theme.cropHandleHalo
            border.width: 1
        }
    }

    // Edge vertical pill (l, r)
    Rectangle {
        visible: handleArea.handleMode === "l" || handleArea.handleMode === "r"
        anchors.centerIn: parent
        width: 4
        height: 18
        radius: Theme.radiusNano
        color: Theme.cropHandle

        Rectangle {
            anchors.fill: parent
            anchors.margins: -1
            radius: Theme.radiusNano
            z: -1
            color: "transparent"
            border.color: Theme.cropHandleHalo
            border.width: 1
        }
    }
}
