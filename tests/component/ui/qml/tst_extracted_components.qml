pragma ComponentBehavior: Bound

import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs

// Component-level contracts for the pieces lifted out of ImageWorkspace. Each instance is
// driven by stubs only, which is the point of the extraction: the component's whole
// dependency is the property surface declared in its own file.
Item {
    id: root

    width: 600
    height: 400

    // --- WipePane: draws the overlay's shared geometry for one side -----------------------
    Item {
        id: overlay

        width: 400
        height: 300
        property real drawX: 10
        property real drawY: 20
        property real drawWidth: 200
        property real drawHeight: 150
    }

    Dvs.WipePane {
        id: primaryPane

        secondary: false
        overlayItem: overlay
        pixelGridEnabled: false
        smoothSampling: null
    }

    Dvs.WipePane {
        id: secondaryPane

        secondary: true
        overlayItem: overlay
        pixelGridEnabled: false
        smoothSampling: null
    }

    // --- OverlayCrosshair: the probe overlay ---------------------------------------------
    // The workspace root that takes the keyboard back after a chip click.
    Item {
        id: focusHome

        objectName: "extractedFocusHome"
        anchors.fill: parent
        activeFocusOnTab: true
    }

    Image {
        id: probeImage

        width: 100
        height: 80
    }

    Dvs.OverlayCrosshair {
        id: crosshair

        imageItem: probeImage
        key: "test"
        hoverPoint: null
        verbose: false
    }

    // --- ImageSourceChip: the A/B identity chip ------------------------------------------
    Dvs.ImageSourceChip {
        id: chip

        sourceSlot: 2
        compactWidthLimit: 200
        hasPair: false
        hasPrimary: true
        hasSecondary: false
        compareMode: 0
        singleViewShowSecondary: false
        compactChrome: false
        editModeActive: false
        closeSideBlockedReason: ""
        isImageFileUrl: function (url) {
            return true;
        }
        focusTarget: focusHome
        chipTitle: "a.png"
        chipPath: "C:/a.png"
    }

    SignalSpy {
        id: lookSpy

        target: chip
        signalName: "directLookRequested"
    }

    TestCase {
        name: "ExtractedComponents"
        when: windowShown

        function test_wipe_pane_draws_the_overlay_geometry() {
            compare(primaryPane.imageItem.objectName, "wipePrimaryImage");
            compare(primaryPane.imageItem.x, overlay.drawX);
            compare(primaryPane.imageItem.y, overlay.drawY);
            compare(primaryPane.imageItem.width, overlay.drawWidth);
            compare(primaryPane.imageItem.height, overlay.drawHeight);
        }

        function test_wipe_pane_secondary_side_is_named_and_typed() {
            compare(secondaryPane.imageItem.objectName, "wipeSecondaryImage");
            compare(secondaryPane.secondary, true);
        }

        function test_wipe_pane_draws_nothing_without_an_image_review() {
            // No imageReview: the source must stay empty rather than reading a stale URL.
            compare(primaryPane.imageItem.source.toString(), "");
        }

        function test_crosshair_is_hidden_without_a_probe_point() {
            compare(crosshair.visible, false);
            verify(findChild(crosshair, "imageCrosshairVertical-test") !== null);
            verify(findChild(crosshair, "imageCrosshairHorizontal-test") !== null);
        }

        function test_crosshair_follows_a_hover_point() {
            crosshair.hoverPoint = {
                "normX": 0.5,
                "normY": 0.25,
                "imgX": 50,
                "imgY": 20,
                "sourceSlot": 2
            };
            verify(crosshair.targetX > 0);
            verify(crosshair.targetY > 0);
            crosshair.hoverPoint = null;
        }

        function test_source_chip_reports_its_side_and_signal() {
            compare(chip.isSecondary, false);
            lookSpy.clear();
            chip.clicked();
            compare(lookSpy.count, 1);
        }

        // The chip inherits ReviewActionButton's after-click focus hand-back. Re-declaring
        // `focusTarget` on the chip shadowed the base property, so the base read its own null
        // value and the chip kept the keyboard: the next Space re-fired the chip instead of
        // toggling A/B. This drives the real click path, not the signal.
        function test_source_chip_hands_the_keyboard_back_after_a_click() {
            focusHome.forceActiveFocus();
            wait(0);
            verify(focusHome.activeFocus, "the harness could not start with focus on the home item");

            mouseClick(chip);

            // The hand-back runs from Qt.callLater, so poll instead of assuming one turn.
            tryCompare(chip, "activeFocus", false);
            tryCompare(focusHome, "activeFocus", true);
        }
    }
}
