pragma ComponentBehavior: Bound

import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs

// Component-level contracts for the image source chip. It is the image workspace's counterpart of
// the video source strip: one card per side, named after the file it shows, and - for a screen
// reader, which has no hover and no drag - the only way to learn that the canvas can be taken to
// that source by activating it.
Item {
    id: root

    width: 960
    height: 200

    Dvs.ImageSourceChip {
        id: chipA

        x: 16
        y: 16
        sourceSlot: 2
        compactWidthLimit: 400
        chipTitle: "left_frame_0001.png"
        chipPath: "C:/data/left/left_frame_0001.png"
    }

    Dvs.ImageSourceChip {
        id: chipB

        x: 16
        y: 96
        sourceSlot: 3
        compactWidthLimit: 400
    }

    TestCase {
        name: "ImageSourceChip"
        when: windowShown

        // Qt Quick Test runs the cases alphabetically, so the late-title case would otherwise leave
        // chip B titled before the empty-slot case reads it.
        function init() {
            chipB.chipTitle = "";
            chipB.chipPath = "";
            waitForRendering(chipB);
        }

        // The A/B identity and the file name are the two things a reviewer checks before touching
        // a chip; neither is available to a screen reader unless the chip announces them.
        function test_chip_announces_its_side_and_file() {
            compare(chipA.Accessible.role, Accessible.Button);
            verify(chipA.Accessible.name.indexOf("A") !== -1,
                "the primary chip must name its side: " + chipA.Accessible.name);
            verify(chipA.Accessible.name.indexOf("left_frame_0001.png") !== -1,
                "the chip must name the file it shows: " + chipA.Accessible.name);
            compare(chipA.Accessible.description, "C:/data/left/left_frame_0001.png",
                "the full path is the description a tooltip would show");
        }

        // An empty slot has no file name, and the announcement still has to say something a person
        // can act on instead of an empty label.
        function test_empty_secondary_chip_says_it_is_empty() {
            verify(chipB.Accessible.name.indexOf("B") !== -1,
                "the secondary chip must name its side: " + chipB.Accessible.name);
            verify(chipB.Accessible.name.indexOf("未载入") !== -1,
                "an empty chip must say so: " + chipB.Accessible.name);
            compare(chipB.Accessible.description, "");
        }

        // The announced name follows the state: a title arriving later must reach the announcement,
        // otherwise the chip keeps reading out whatever it showed first.
        function test_announcement_follows_a_late_title() {
            chipB.chipTitle = "right_frame_0002.png";
            chipB.chipPath = "C:/data/right/right_frame_0002.png";
            tryVerify(() => chipB.Accessible.name.indexOf("right_frame_0002.png") !== -1, 2000,
                "the announcement did not follow the new title: " + chipB.Accessible.name);
            compare(chipB.Accessible.description, "C:/data/right/right_frame_0002.png");
        }
    }
}
