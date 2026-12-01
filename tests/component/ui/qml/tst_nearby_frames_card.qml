pragma ComponentBehavior: Bound

import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs

// Component-level contracts for the nearby-frames diagnostic card. The card is a fixed 720 px
// overlay anchored above the transport bar, and its header carries a title, the anchor/interval
// readout, the thumbnail source label, an optional cross-session badge and three action buttons.
// The buttons must stay inside the card in every header state - the cross-session badge (a record
// loaded from an earlier session) and the wider consecutive-strip toggle both grow the fixed
// content - because 折叠/收起 outside the card read as detached from it and are easy to miss.
Item {
    id: root

    width: 960
    height: 640

    Item {
        id: fakeTransport

        width: parent.width
        height: 100
        anchors.bottom: parent.bottom
    }

    QtObject {
        id: reviewStub

        property int sessionEpoch: 9
        property int canonicalSourceIndex: 0
        property string sourceAFilename: "left.mp4"
        property string sourceBFilename: "right.mp4"
        property string sourceCFilename: ""
    }

    QtObject {
        id: thumbnailsStub

        property int generation: 3

        function requestBatch(frames) {
        }
        function cancelBatch() {
        }
        function urlForFrame(frame) {
            return "";
        }
        function thumbnailSourceSize(frame) {
            return Qt.size(0, 0);
        }
    }

    Dvs.NearbyFramesCard {
        id: card

        width: Math.min(root.width - 32, implicitWidth)
        height: implicitHeight
        anchors {
            horizontalCenter: parent.horizontalCenter
            bottom: fakeTransport.top
            bottomMargin: 16
        }
        issueIndex: 0
        issueData: ({
                "summary": "video · frame 123456 · 2 source(s)",
                "note": "artefact",
                "hasInterval": true
            })
        intervalData: ({
                "anchorFrame": 123456,
                "inFrame": 123000,
                "outFrame": 124000,
                "sessionEpoch": 7,
                "loopSeamAtOut": false
            })
        protocolController: null
        reviewController: reviewStub
        previewThumbnails: thumbnailsStub
        sampleExportController: null
        currentFrame: 123456
        totalFrames: 999999
    }

    TestCase {
        id: testCase

        name: "NearbyFramesCard"
        when: windowShown

        // Scene coordinates: the card and its header live in different parents, so local
        // x/y/width comparisons would mix coordinate systems.
        function sceneRect(item) {
            const origin = item.mapToItem(null, 0, 0);
            return {
                "left": origin.x,
                "top": origin.y,
                "right": origin.x + item.width,
                "bottom": origin.y + item.height,
                "width": item.width,
                "height": item.height
            };
        }

        function header() {
            const item = testCase.findChild(card, "nearbyFramesCardHeader");
            verify(item !== null, "the card header is missing");
            return item;
        }

        function actionButton(name) {
            const item = testCase.findChild(card, name);
            verify(item !== null, "missing card action: " + name);
            return item;
        }

        function settle() {
            waitForRendering(card);
            wait(20);
        }

        function verifyHeaderInsideCard(label) {
            const outer = sceneRect(card);
            const headerItem = header();
            const row = sceneRect(headerItem);
            verify(row.right <= outer.right + 0.5, label + ": the header row overflows the card: " + row.right + " > " + outer.right);
            for (const name of ["nearbyFramesStripToggle", "nearbyFramesFoldButton", "nearbyFramesCloseButton"]) {
                const button = actionButton(name);
                verify(button.visible, label + ": " + name + " is not visible");
                const buttonRect = sceneRect(button);
                verify(buttonRect.left >= outer.left - 0.5, label + ": " + name + " starts left of the card");
                verify(buttonRect.right <= outer.right + 0.5, label + ": " + name + " overflows the card's right edge: " + buttonRect.right + " > " + outer.right);
                verify(buttonRect.top >= outer.top - 0.5 && buttonRect.bottom <= outer.bottom + 0.5, label + ": " + name + " is vertically outside the card");
            }
        }

        function useInterval(anchorFrame, inFrame, outFrame, sessionEpoch) {
            card.intervalData = ({
                    "anchorFrame": anchorFrame,
                    "inFrame": inFrame,
                    "outFrame": outFrame,
                    "sessionEpoch": sessionEpoch,
                    "loopSeamAtOut": false
                });
            settle();
        }

        function test_actions_stay_inside_the_card_for_every_header_state() {
            settle();
            // A record from another session shows the cross-session badge on top of an already
            // wide header; that is the state that pushed 收起 outside the card.
            verify(!card.epochMatches, "the cross-session badge must be shown for this fixture");
            verifyHeaderInsideCard("cross-session record");

            useInterval(123456, 123000, 124000, 9);
            verify(card.epochMatches, "the badge must be hidden for a same-session record");
            verifyHeaderInsideCard("same-session record with long frame numbers");

            card.consecutiveStripMode = true;
            settle();
            verifyHeaderInsideCard("consecutive strip mode");

            useInterval(120, 100, 200, 7);
            verifyHeaderInsideCard("cross-session record in consecutive strip mode");
            card.consecutiveStripMode = false;
            settle();
        }

        function test_card_stays_inside_the_minimum_window() {
            settle();
            const outer = sceneRect(card);
            const transportTop = sceneRect(fakeTransport).top;
            verify(outer.left >= 0, "the card starts left of the window: " + outer.left);
            verify(outer.right <= root.width, "the card overflows the window: " + outer.right);
            verify(outer.top >= 0, "the card starts above the window: " + outer.top);
            verify(outer.bottom <= transportTop + 0.5, "the card overlaps the transport bar: " + outer.bottom + " > " + transportTop);
        }

        function test_filmstrip_sits_between_the_header_and_the_footer() {
            settle();
            const filmstrip = testCase.findChild(card, "nearbyFramesFilmstrip");
            verify(filmstrip !== null, "the filmstrip is missing");
            const headerRect = sceneRect(header());
            const stripRect = sceneRect(filmstrip);
            verify(stripRect.top >= headerRect.bottom - 0.5, "the filmstrip overlaps the header");
            verify(stripRect.height > 0, "the expanded filmstrip collapsed to " + stripRect.height);
        }
    }
}
