import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs
import "../../../../src/ui_qml/qml/VcsTheme.js" as Theme

// Image workspace suite, driven through the REAL services the C++ runner installs
// (ImageWorkspaceQmlTestMain.cpp): a real ImageReviewController fed with small injected
// images, a real ColorClipboardController, and the review image provider. Mouse and
// keyboard events are real throughout. The runner exists because the stock qmltestrunner
// cannot register Dvs.Ui types, and the typed workspace rejects QtObject stand-ins at
// component compile time.
Item {
    id: root

    width: 960
    // 700 keeps the default compactChrome derivation (hosting window <= 680) off: this suite
    // pins the wide two-band command panel and its controls; the compact tier has its own
    // contract (ImageCommandPanelCompactTierCollapsesToBands).
    height: 700

    // A real decoded 1x1 PNG for the edit-controller stand-in's derived URL.
    readonly property string tinyPng: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg=="

    readonly property var imageReview: fixture.controller

    QtObject {
        id: pairModel

        property int pairCount: 0
        // Stand-ins for the QObject model surface the workspace and the sidebar read
        // (paths, error text and the ListView delegate roles). Without them the sidebar
        // bindings assign [undefined] into QString properties and the ListView treats
        // the bare QtObject as a one-row model whose delegate misses its required roles.
        property string errorText: ""
        property string leftFolderPath: ""
        property string rightFolderPath: ""
        property string fileName: ""
        property bool hasLeft: false
        property bool hasRight: false
        property bool hasBoth: false
        property bool caseConflict: false
        property string caseConflictDetail: ""
    }

    // Stand-in for the shell's shared 检查器 switch (workspace redesign §6, P3 second
    // cut): the workspace only reads and writes this boolean, never the wider shell
    // surface, so a two-line mock is the whole contract.
    QtObject {
        id: shellMock

        property bool inspectorVisible: false
    }

    // Minimal edit-controller mock: enough surface for the workspace bindings and the
    // crop-ratio tests (the real behaviour lives in the controller suites). The edit
    // controller is outside this pilot's typed boundary.
    QtObject {
        id: imageEditMock

        property bool active: false
        property bool editingVisible: true
        property int sourceSlot: -1
        property int imageWidth: 64
        property int imageHeight: 48
        property int maximumEdge: 16384
        property int minimumEdge: 1
        property bool strokeActive: false
        property bool canUndo: false
        property bool canRedo: false
        // Call counters so the keyboard chords can be observed without a real history.
        property int undoCalls: 0
        property int redoCalls: 0
        // Last saveCopy() call, so the JPEG quality chooser's wiring is observable.
        property var lastSaveArgs: null
        // Crop commit seam: the action-bar test needs the rectangle the pointer and the
        // keyboard paths hand the controller, not just "something happened".
        property int cropCalls: 0
        property var lastCropRect: null
        property int selectedAnnotation: -1
        property int annotationCount: 0
        property bool smartSegmentAvailable: false
        property string lastStatus: ""
        property string editedImageUrl: root.tinyPng
        // The partner list the workspace declares after each session starts (save protection).
        property var protectedSourcePaths: []

        function beginSession(slot, path, url) {
            sourceSlot = slot;
            active = true;
            editingVisible = true;
            return true;
        }
        function endSession() {
            active = false;
            sourceSlot = -1;
        }
        function setProtectedSourcePaths(paths) {
            protectedSourcePaths = paths;
        }
        function saveCopy(target, flattenAlpha, background, quality) {
            lastSaveArgs = {
                "target": target,
                "flattenAlpha": flattenAlpha,
                "background": background,
                "quality": quality
            };
            return true;
        }
        function undo() {
            undoCalls += 1;
        }
        function redo() {
            redoCalls += 1;
        }
        function cropToImageRect(x, y, w, h) {
            cropCalls += 1;
            lastCropRect = {
                "x": x,
                "y": y,
                "width": w,
                "height": h
            };
            return true;
        }
        function mosaicImageRect(x, y, w, h, block) {
            return true;
        }
        function smartSegmentRect(x, y, w, h, tight) {
            return true;
        }
        // The product requests segmentation asynchronously and only cleans up when the finished
        // signal arrives, so the double has to speak that protocol or the harness silently stops
        // exercising the smart path at all.
        signal smartSegmentFinished(bool applied)
        property bool nextRequestAccepted: true
        function requestSmartSegmentRect(x, y, w, h, tight) {
            if (nextRequestAccepted)
                smartSegmentFinished(true);
            return nextRequestAccepted;
        }
        function deleteSelectedAnnotation() {
        }
        function clearAnnotations() {
        }
        function probeSmartSegment() {
        }
    }

    Dvs.ImageWorkspace {
        id: workspace
        anchors.fill: parent
        controller: fixture.controller
        colorClipboard: fixture.clipboard
        pairModel: pairModel
        sidebarVisible: false
    }

    // The pair sidebar is exercised on its own: the workspace's folder flow needs the real
    // model wired to the controller, which this suite does not own. The fixture loads two
    // temp folders into a real ImageFolderPairModel so the rows are real delegates.
    Dvs.FolderPairSidebar {
        id: pairSidebarTest

        objectName: "pairSidebarTest"
        width: 250
        height: 420
        visible: false
        pairModel: fixture.pairModel
        hasFolders: true
    }

    TestCase {
        name: "ImageWorkspaceManual"
        when: windowShown

        function init() {
            // Every case starts from the same real material and the same stage size: the
            // docked-panel case widens the root, and a failed case must not leave that
            // width behind for the neighbours.
            root.width = 960;
            root.height = 700;
            // Pin the WIDE tier explicitly (PlayerOsc's compact-tier pin, mirrored): the
            // hosting window is OS-clamped on small/high-DPI screens and can settle below
            // the 680 threshold, which would flip the whole suite into the compact tier
            // without any product change. The compact tier has its own contract
            // (ImageCommandPanelCompactTierCollapsesToBands) on a real window.
            workspace.compactChrome = false;
            // Re-opening bumps the content generation, which is exactly what invalidates
            // stale probe samples and stale hover state from the previous case.
            verify(fixture.openStandardPair());
            imageReview.compareMode = 0;
            imageReview.viewMode = 0;
            imageReview.numericFormat = 0;
            imageReview.fadePosition = 0.5;
            imageReview.wipeOrientation = 0;
            imageReview.wipePosition = 0.5;
            imageReview.diffGain = 4;
            imageReview.alphaFilterEnabled = false;
            imageReview.alphaThreshold = 0;
            imageReview.resetView();
            workspace.singleViewShowSecondary = false;
            workspace.trueSize = false;
            workspace.pixelGridEnabled = false;
            workspace.crosshairVerbose = false;
            workspace.cropRatioLock = 0;
            workspace.editTool = "crop";
            workspace.backgroundMode = 1;
            workspace.endPeek();
            workspace.cropSelection = null;
            workspace.imageEdit = null;
            imageEditMock.endSession();
            workspace.marqueeNoticeText = "";
            workspace.clearImageHover();
            // FLOW3: the directory cursor is host-owned state; a leftover flag would make the
            // arrow keys step through a folder in a case that never opened one.
            workspace.folderBrowseActive = false;
            workspace.folderBrowseText = "";
            root.width = 960;
            workspace.forceActiveFocus();
            waitForRendering(workspace);
        }

        // Size is the other half of reachability: a control can be in the Tab chain and still be
        // too small to hit reliably. The constant mirrors Theme.hitAreaMinimum, which this test tree
        // cannot import.
        function test_visible_tool_controls_meet_the_minimum_hit_area() {
            const minimum = 32;
            wait(0);
            const names = ["imageOpenButton", "imageOpenPairButton", "imageSwapSidesButton",
                "imageReplaceSidesButton", "imageEditStartButton", "imageCompareEditButton",
                "imageDiscardEditButton", "imageCloseButton", "imageToggleSidebarButton"];
            const undersized = [];
            let measured = 0;
            for (let i = 0; i < names.length; ++i) {
                const control = findChild(workspace, names[i]);
                if (control === null || !control.visible)
                    continue;
                ++measured;
                if (control.width < minimum || control.height < minimum)
                    undersized.push(names[i] + " " + Math.round(control.width) + "x"
                        + Math.round(control.height));
            }
            verify(measured >= 3, "the audit must measure the controls, measured " + measured);
            compare(undersized.length, 0,
                "below the " + minimum + " px hit area: " + undersized.join(", "));
        }

        // Same audit as the video transport: forceActiveFocus bypasses the Tab chain, so an
        // existing focus test cannot notice a control that lost activeFocusOnTab and became
        // mouse-only. Only visible controls are judged - an invisible one is correctly absent.
        function test_visible_tool_controls_stay_in_the_tab_chain() {
            wait(0);
            const names = ["imageOpenButton", "imageOpenPairButton", "imageSwapSidesButton",
                "imageReplaceSidesButton", "imageEditStartButton", "imageCompareEditButton",
                "imageDiscardEditButton", "imageCloseButton", "imageToggleSidebarButton"];
            const offenders = [];
            let visibleControls = 0;
            for (let i = 0; i < names.length; ++i) {
                const control = findChild(workspace, names[i]);
                if (control === null || !control.visible)
                    continue;
                ++visibleControls;
                if (!control.activeFocusOnTab)
                    offenders.push(names[i]);
            }
            verify(visibleControls >= 3, "the audit must see the workspace controls, saw " + visibleControls);
            compare(offenders.length, 0,
                "these visible tool controls left the Tab chain: " + offenders.join(", "));
        }

        function test_pixelGridRequiresPhysicalMagnificationAndNearest() {
            const image = findChild(workspace, "imageViewport-2");
            const grid = findChild(workspace, "imagePixelGrid-2");
            verify(image !== null && grid !== null);
            tryCompare(image, "status", Image.Ready);
            verify(!grid.requested, "default is off");
            workspace.pixelGridEnabled = true;
            workspace.trueSize = true;
            imageReview.setZoom(7.9);
            wait(0);
            verify(!grid.active, "fit-relative zoom must not bypass 800% physical gate");
            imageReview.setZoom(8);
            tryCompare(grid, "active", true);
            verify(grid.columns + grid.rows < 600, "only visible grid lines are allocated");
            image.smooth = true;
            tryCompare(grid, "active", false);
            image.smooth = Qt.binding(function () { return workspace.imageUsesSmoothSampling(image); });
            tryCompare(grid, "active", true);
            imageReview.setZoom(1);
            tryCompare(grid, "active", false);
        }

        function test_image_sampling_tracks_physical_pixels_on_both_axes() {
            verify(fixture.openPair(64, 64, [255, 0, 0, 255], 32, 160, [0, 0, 255, 255]));
            const image = findChild(workspace, "imageViewport-2");
            tryCompare(image, "status", Image.Ready);
            workspace.trueSize = true;
            imageReview.setZoom(1.99);
            tryCompare(image, "smooth", true);
            imageReview.setZoom(2);
            tryCompare(image, "smooth", false);
            compare(findChild(workspace, "primaryViewport").accessibleDescription, "已载入图像，缩放 200%");
            for (const mode of ["wipe", "fade"]) {
                imageReview.compareMode = mode === "wipe" ? 5 : 7;
                const a = findChild(workspace, mode + "PrimaryImage");
                const b = findChild(workspace, mode + "SecondaryImage");
                tryCompare(a, "status", Image.Ready);
                tryCompare(b, "status", Image.Ready);
                // B is stretched into A's square. At 300%, its X and Y steps are
                // six and 1.2 physical pixels respectively. Only A is magnified on both axes.
                imageReview.setZoom(3);
                tryCompare(a, "smooth", false);
                tryCompare(b, "smooth", true);
                imageReview.setZoom(5.1);
                tryCompare(b, "smooth", false);
            }
        }

        function hoverAt(ratioX, ratioY) {
            const canvas = findChild(workspace, "imageCanvasMouseArea-2");
            verify(canvas !== null);
            const image = findChild(workspace, "imageViewport-2");
            tryVerify(() => image.status === Image.Ready);
            // Park the pointer away from the target first: a move onto the exact spot
            // a previous case left the mouse carries no delta to deliver.
            mouseMove(canvas, 4, 4);
            mouseMove(canvas, canvas.width * ratioX, canvas.height * ratioY);
            tryVerify(() => workspace.hoverPoint !== null, 5000,
                "hover did not establish: canvas " + canvas.width + "x" + canvas.height
                + ", image " + image.width + "x" + image.height
                + " at " + image.x + "," + image.y);
            return canvas;
        }

        // Hover at a ratio of the DRAWN IMAGE rect, not of the canvas: the 64x64 fixture
        // paints as a centred square at fit, so canvas ratios outside that square land in
        // the letterbox where applyHover clears the hover instead of establishing one.
        function hoverImageAt(ratioX) {
            const canvas = findChild(workspace, "imageCanvasMouseArea-2");
            verify(canvas !== null);
            const image = findChild(workspace, "imageViewport-2");
            tryVerify(() => image.status === Image.Ready);
            mouseMove(canvas, 4, 4);
            mouseMove(canvas, image.x + image.width * ratioX, image.y + image.height * 0.5);
            tryVerify(() => workspace.hoverPoint !== null, 5000,
                "hover did not establish: canvas " + canvas.width + "x" + canvas.height
                + ", image " + image.width + "x" + image.height
                + " at " + image.x + "," + image.y);
            return canvas;
        }

        function test_canvas_click_switches_pair_without_timer() {
            const canvas = findChild(workspace, "imageCanvasMouseArea-2");
            verify(canvas !== null);
            compare(workspace.singleViewShowSecondary, false);
            mouseClick(canvas, canvas.width / 2, canvas.height / 2, Qt.LeftButton);
            compare(workspace.singleViewShowSecondary, true);
            mouseClick(canvas, canvas.width / 2, canvas.height / 2, Qt.LeftButton);
            compare(workspace.singleViewShowSecondary, false);
        }

        function test_small_pointer_motion_switches_without_panning() {
            const canvas = findChild(workspace, "imageCanvasMouseArea-2");
            verify(canvas !== null);
            workspace.singleViewShowSecondary = false;
            const zoomBefore = imageReview.zoom;
            const panXBefore = imageReview.panX;
            const panYBefore = imageReview.panY;
            const x = canvas.width / 2;
            const y = canvas.height / 2;
            mousePress(canvas, x, y, Qt.LeftButton);
            mouseMove(canvas, x + 2, y);
            mouseRelease(canvas, x + 2, y, Qt.LeftButton);
            compare(imageReview.zoom, zoomBefore);
            compare(imageReview.panX, panXBefore, "a click must not pan the view");
            compare(imageReview.panY, panYBefore);
            compare(workspace.singleViewShowSecondary, true);
        }

        function test_drag_pans_without_switching() {
            const canvas = findChild(workspace, "imageCanvasMouseArea-2");
            verify(canvas !== null);
            workspace.singleViewShowSecondary = false;
            const panXBefore = imageReview.panX;
            const panYBefore = imageReview.panY;
            const x = canvas.width / 2;
            const y = canvas.height / 2;
            mousePress(canvas, x, y, Qt.LeftButton);
            mouseMove(canvas, x + 10, y);
            let active = null;
            for (let slot = 2; slot <= 4; ++slot) {
                const area = findChild(workspace, "imageCanvasMouseArea-" + slot);
                if (area && area.parent && area.parent.dragActive) {
                    active = area;
                    break;
                }
            }
            verify(active !== null);
            verify(active.parent.dragActive);
            compare(active.cursorShape, Qt.ClosedHandCursor);
            mouseRelease(canvas, x + 10, y, Qt.LeftButton);
            verify(imageReview.panX !== panXBefore || imageReview.panY !== panYBefore,
                   "a real drag must move the view");
            compare(workspace.singleViewShowSecondary, false);
            compare(active.parent.dragActive, false);
            verify(active.cursorShape !== Qt.ClosedHandCursor);
        }

        // The drawn origin must never expose canvas: at fit the image is centred whatever the
        // pan says, and when it is larger than the viewport its edges stay outside or on the
        // viewport edge. Without this a 100% drag slid the picture off-centre.
        function test_image_draw_edge_never_exposes_canvas() {
            compare(workspace.imageDrawEdge(800, 600, 0.0), 100, "fit stays centred at pan 0");
            compare(workspace.imageDrawEdge(800, 600, 1.0), 100, "fit stays centred at pan 1");
            compare(workspace.imageDrawEdge(800, 1600, 0.0), 0,
                    "zoomed: the leading edge stops at the viewport edge");
            compare(workspace.imageDrawEdge(800, 1600, 1.0), -800,
                    "zoomed: the trailing edge still covers the viewport");
            compare(workspace.imageDrawEdge(800, 1600, 1.4), -800,
                    "an out-of-range pan cannot invert the clamp");
        }

        // Clamping the display is only safe while sampling reads the same geometry. A probe
        // computed from the unclamped pan would look right but report the wrong pixel, which
        // is worse than a blank edge for a quality-review tool.
        function test_probe_pixel_matches_the_clamped_drawn_rect() {
            const canvas = findChild(workspace, "imageCanvasMouseArea-2");
            const image = findChild(workspace, "imageViewport-2");
            verify(canvas !== null && image !== null);
            tryVerify(() => image.status === Image.Ready);

            imageReview.restoreObservationPosition(4, 1.0, 1.0);
            tryVerify(() => image.width > canvas.width, 5000);
            verify(image.x <= 0 && image.y <= 0, "a zoomed image must start outside the viewport");
            verify(image.x + image.width >= canvas.width, "no blank column may remain");
            verify(image.y + image.height >= canvas.height, "no blank row may remain");

            mouseMove(canvas, 4, 4);
            mouseMove(canvas, 2, 2);
            tryVerify(() => workspace.hoverPoint !== null, 5000,
                      "the clamped image must still accept a probe at the corner");
            const scale = image.width / image.sourceSize.width;
            verify(Math.abs(workspace.hoverPoint.imgX - Math.floor((2 - image.x) / scale)) <= 1,
                   "probe x must follow the drawn origin, was " + workspace.hoverPoint.imgX);
            verify(Math.abs(workspace.hoverPoint.imgY - Math.floor((2 - image.y) / scale)) <= 1,
                   "probe y must follow the drawn origin, was " + workspace.hoverPoint.imgY);

            imageReview.restoreObservationPosition(1, 0.5, 0.5);
        }

        function test_double_click_zoom_keeps_selected_source() {
            const canvas = findChild(workspace, "imageCanvasMouseArea-2");
            verify(canvas !== null);
            workspace.singleViewShowSecondary = false;
            workspace.trueSize = false;
            mouseDoubleClickSequence(canvas, canvas.width / 2, canvas.height / 2, Qt.LeftButton);
            compare(workspace.trueSize, true);
            compare(workspace.singleViewShowSecondary, false);
        }

        function test_long_pixel_readout_stays_inside_available_status_width() {
            // A real display-converted high-depth pair: the readout carries the unquantized
            // 16-bit details row plus 4-digit coordinates, the same long content the status
            // bar must lay out without overlap at the 960px floor.
            verify(fixture.openHighDepthPair(1200, 1200), "the high-depth fixture must open");
            imageReview.closeSecondary();
            verify(imageReview.hasPrimary);
            verify(!imageReview.hasPair);
            imageReview.updateCursorPixel(2, 1199, 1199);
            verify(imageReview.captureProbeSample(2, 1199, 1199));
            const details = findChild(workspace, "imageStatusDetails");
            const hints = findChild(workspace, "imageStatusHints");
            const pixel = findChild(workspace, "imagePixelReadout");
            verify(details !== null);
            verify(hints !== null);
            verify(pixel !== null);
            tryCompare(pixel, "visible", true);
            wait(100);
            tryVerify(() => details.y >= hints.y + hints.height);
            tryVerify(() => pixel.width <= details.width);
        }

        // ---- Pair sampling: A/B originals and Δ = B−A ----------------------------------

        function test_pair_readout_reports_b_minus_a_from_originals() {
            hoverAt(0.5, 0.5);
            verify(workspace.pairSample !== null);
            verify(workspace.pairSample.a && workspace.pairSample.a.valid);
            verify(workspace.pairSample.b && workspace.pairSample.b.valid);
            compare(workspace.pairSample.a.r, 120);
            compare(workspace.pairSample.b.r, 122);
            const text = workspace.pairReadoutText();
            verify(text.indexOf("Δ(B−A)") >= 0);
            verify(text.indexOf("+2") >= 0);
            verify(text.indexOf("-2") >= 0);
            const readout = findChild(workspace, "imagePairPixelReadout");
            verify(readout !== null);
            compare(readout.visible, true);
            const colBR = findChild(workspace, "imagePairColBR");
            verify(colBR !== null);
            verify(colBR.text.indexOf("122") >= 0);
            workspace.clearImageHover();
        }

        function test_pair_readout_ignores_channel_observation_view() {
            // A derived channel view repaints the observed values; the pair readout must
            // still name the original buffers (it reads samplePixelOriginal).
            imageReview.viewMode = 1;
            hoverAt(0.5, 0.5);
            verify(workspace.pairSample !== null);
            compare(workspace.pairSample.a.r, 120);
            compare(workspace.pairSample.b.g, 128);
            workspace.clearImageHover();
            imageReview.viewMode = 0;
        }

        function test_unequal_sizes_name_unaligned_b() {
            hoverAt(0.5, 0.5);
            verify(workspace.pairSample !== null);
            verify(workspace.pairSample.b && workspace.pairSample.b.valid);
            // Re-open with an unequal pair. The displayed images reload under the pointer
            // (a stationary pointer over reloading material is not a valid sample), so the
            // hover is re-established against the NEW material: a stale aligned sample must
            // not survive the generation change, and the fresh one must name B unaligned.
            verify(fixture.openPair(64, 64, [120, 130, 140, 255], 48, 48, [122, 128, 140, 255]));
            hoverAt(0.5, 0.5);
            verify(workspace.pairSample !== null);
            verify(workspace.pairSample.b && workspace.pairSample.b.unaligned === true);
            const text = workspace.pairReadoutText();
            verify(text.indexOf("未对齐") >= 0);
            verify(text.indexOf("+2") < 0);
            const readout = findChild(workspace, "imagePairPixelReadout");
            verify(readout !== null);
            const colBR = findChild(workspace, "imagePairColBR");
            verify(colBR !== null);
            compare(colBR.visible, false, "unaligned B must not show fabricated columns");
            workspace.clearImageHover();
        }

        function test_pair_columns_keep_their_positions_across_values_and_widths() {
            // Wide injected geometry so hover positions change the coordinate digit count
            // (3 digits near the left of the picture, 4 digits near the right).
            verify(fixture.openPair(2000, 2000, [1, 2, 3, 4], 2000, 2000, [255, 255, 255, 255]));
            const names = ["imagePairCoordA", "imagePairColAR", "imagePairColAG", "imagePairColAB", "imagePairColAAlpha", "imagePairCoordB", "imagePairColBR", "imagePairColBG", "imagePairColBB", "imagePairColBAlpha", "imagePairDeltaLabel", "imagePairColDeltaR", "imagePairColDeltaG", "imagePairColDeltaB", "imagePairColDeltaAlpha"];
            const columns = {};
            const readout = findChild(workspace, "imagePairPixelReadout");
            for (const name of names) {
                columns[name] = findChild(workspace, name);
                verify(columns[name] !== null, name);
            }
            hoverImageAt(0.05);
            // The Flow lays its children out during polish, which can land a frame after the
            // first column becomes visible, and a column that starts a wrapped line sits at
            // x = 0 legitimately. So the capture waits until the arrangement stops changing
            // rather than for a particular value: comparing against a still-settling layout
            // would make every later assertion meaningless.
            let settled = "";
            for (let attempt = 0; attempt < 12; ++attempt) {
                const snapshot = names.map(name => columns[name].mapToItem(readout, 0, 0).x).join(",");
                if (snapshot === settled)
                    break;
                settled = snapshot;
                wait(40);
            }
            const xsBefore = {};
            for (const name of names)
                xsBefore[name] = columns[name].mapToItem(readout, 0, 0).x;
            // Values flip 1 → 3 digits, coordinates keep their width budget.
            verify(fixture.openPair(2000, 2000, [100, 101, 102, 103], 2000, 2000, [255, 255, 255, 255]));
            hoverImageAt(0.05);
            wait(30);
            for (const name of names)
                compare(columns[name].mapToItem(readout, 0, 0).x, xsBefore[name], name + " moved on a value change");
            // Move to a 4-digit coordinate region.
            hoverImageAt(0.95);
            wait(30);
            for (const name of names)
                compare(columns[name].mapToItem(readout, 0, 0).x, xsBefore[name], name + " moved on a coordinate digit change");
            // A wider window can unwrap the fields; every value must still fit its field.
            root.width = 1440;
            wait(60);
            for (const name of names) {
                verify(columns[name].contentWidth <= columns[name].width + 0.5, name + " clips its text");
                verify(columns[name].x + columns[name].width <= columns[name].parent.width + 0.5, name + " overflows the readout");
            }
            root.width = 960;
            workspace.clearImageHover();
        }

        function test_compact_pair_readout_wraps_complete_channel_groups() {
            root.height = 640;
            workspace.compactChrome = true;
            workspace.compactDetailsOpen = true;
            verify(imageReview.captureProbeSample(2, 40, 30));
            const readout = findChild(workspace, "imagePairPixelReadout");
            const groups = [
                ["imagePairCoordA", "imagePairHexA", "imagePairColAR", "imagePairColAG", "imagePairColAB", "imagePairColAAlpha"],
                ["imagePairCoordB", "imagePairHexB", "imagePairColBR", "imagePairColBG", "imagePairColBB", "imagePairColBAlpha"],
                ["imagePairDeltaLabel", "imagePairColDeltaR", "imagePairColDeltaG", "imagePairColDeltaB", "imagePairColDeltaAlpha"]
            ].map(group => group.map(name => findChild(readout, name)));
            tryCompare(readout, "visible", true);
            for (const width of [960, 800]) {
                root.width = width;
                for (const format of [0, 1]) {
                    workspace.setNumericFormat(format);
                    waitForRendering(workspace);
                    for (const group of groups) {
                        const start = group[0].mapToItem(readout, 0, 0);
                        let lastRight = start.x;
                        for (const field of group) {
                            const pos = field.mapToItem(readout, 0, 0);
                            verify(field.visible && field.width > 0, field.objectName);
                            compare(pos.y, start.y, field.objectName + " separated from its label at width " + width);
                            verify(pos.x >= lastRight && pos.x + field.width <= readout.width + 0.5, field.objectName);
                            lastRight = pos.x + field.width;
                        }
                    }
                }
            }
            workspace.compactDetailsOpen = false;
        }

        function test_each_side_card_names_its_own_original() {
            // Side-by-side: each pane's floating card names that side's own value, so the
            // two cards show two different (individually correct) numbers.
            imageReview.compareMode = 1;
            // Pane widths are anchor-driven and settle synchronously; waitForRendering
            // (a TestCase method, like every other helper here) drives one frame before
            // the probe, and the readiness waits below carry the rest.
            waitForRendering(workspace);
            const canvasA = findChild(workspace, "imageCanvasMouseArea-2");
            verify(canvasA !== null);
            const imageA = findChild(workspace, "imageViewport-2");
            tryVerify(() => imageA.status === Image.Ready);
            mouseMove(canvasA, canvasA.width * 0.25, canvasA.height / 2);
            tryVerify(() => workspace.hoverPoint !== null);
            const sampleA = workspace.crosshairSampleForSlot(2);
            const sampleB = workspace.crosshairSampleForSlot(3);
            verify(sampleA !== null && sampleB !== null);
            compare(sampleA.r, 120);
            compare(sampleB.r, 122);
            const crossA = findChild(workspace, "imageCrosshairCoordinates-2");
            const crossB = findChild(workspace, "imageCrosshairCoordinates-3");
            verify(crossA !== null && crossB !== null);
            tryCompare(crossA, "visible", true);
            tryCompare(crossB, "visible", true);
            imageReview.compareMode = 0;
            workspace.clearImageHover();
        }

        function test_detailed_card_labels_the_sample_identity() {
            workspace.crosshairVerbose = true;
            hoverAt(0.5, 0.5);
            const card = findChild(workspace, "imageCrosshairCoordinateText-2");
            verify(card !== null);
            verify(card.text.indexOf("A 原图") >= 0, "pair hover names the side's original");
            // A single image with a derived channel view must not claim original RGBA.
            imageReview.closeSecondary();
            verify(!imageReview.hasPair);
            workspace.clearImageHover();
            hoverAt(0.5, 0.5);
            imageReview.viewMode = 1;
            workspace.clearImageHover();
            hoverAt(0.5, 0.5);
            const sample = workspace.crosshairSampleForSlot(2);
            verify(sample !== null);
            const label = workspace.crosshairCardLabel(2, sample);
            verify(label.indexOf("Alpha 灰度") >= 0, "a converted view is labelled as an observation");
            imageReview.viewMode = 0;
            workspace.crosshairVerbose = false;
            workspace.clearImageHover();
        }

        // ---- Peek -----------------------------------------------------------------------

        function test_compact_toolbar_uses_available_width_without_wrapping() {
            workspace.compactChrome = true;
            root.width = 960;
            const panel = findChild(workspace, "imageCommandPanel");
            const row = findChild(workspace, "imageModeRow");
            const open = findChild(workspace, "imageOpenPairButton");
            const diff = findChild(workspace, "imageDiffModeButton");
            const peek = findChild(workspace, "imagePeekButton");
            verify(panel && row && open && diff && peek);
            waitForPolish(workspace.Window.window);
            tryCompare(open, "visible", true);
            tryCompare(diff, "visible", true);
            verify(panel.height <= 80, "compact commands must remain in one band");

            // The visible difference entry must open the real menu and select its mode.
            const absolute = findChild(workspace, "imageModeAbsDiff");
            verify(absolute);
            mouseClick(diff, diff.width / 2, diff.height / 2);
            tryCompare(absolute.parent, "visible", true);
            absolute.triggered();
            tryCompare(imageReview, "compareMode", 2);
            tryCompare(peek, "visible", true);
            waitForPolish(workspace.Window.window);
            verify(diff.text.indexOf("绝对差异") >= 0, "the current mode remains visible");
            verify(panel.height <= 80, "the peek action must fit on the compact band");

            const before = peek.parent.mapToItem(null, peek.x, peek.y);
            mousePress(peek, peek.width / 2, peek.height / 2, Qt.LeftButton);
            tryCompare(workspace, "peekActive", true);
            wait(80);
            const during = peek.parent.mapToItem(null, peek.x, peek.y);
            compare(Math.round(during.x), Math.round(before.x), "peek must not move under the pointer");
            compare(Math.round(during.y), Math.round(before.y), "peek must stay on the same band");
            verify(diff.text.indexOf("绝对差异") >= 0, "peek retains the comparison label");
            mouseRelease(peek, peek.width / 2, peek.height / 2, Qt.LeftButton);
            tryCompare(imageReview, "compareMode", 2);

            // With less room, optional controls can fold into 更多; the main mode and
            // hold-to-peek controls must remain reachable without creating another band.
            const widths = [700, 760, 820, 960, 1200];
            const modes = [0, 2, 3, 5, 7];
            for (let w = 0; w < widths.length; ++w) {
                root.width = widths[w];
                for (let m = 0; m < modes.length; ++m) {
                    imageReview.compareMode = modes[m];
                    waitForPolish(workspace.Window.window);
                    tryVerify(() => panel.height <= 80, 5000,
                        "compact toolbar wrapped at " + widths[w] + ", mode " + modes[m]);
                    verify(findChild(workspace, "imageCompactMoreButton").visible);
                    verify(!open.visible || open.mapToItem(panel, open.width, 0).x <= panel.width);
                    verify(!diff.visible || diff.mapToItem(panel, diff.width, 0).x <= panel.width);
                }
            }
        }

        function test_compact_status_uses_spare_width_for_readable_color_state() {
            workspace.compactChrome = true;
            root.width = 960;
            waitForPolish(workspace.Window.window);
            const status = findChild(workspace, "imageStatusBar");
            const primary = findChild(workspace, "imagePrimaryColorStatusBadge");
            const secondary = findChild(workspace, "imageSecondaryColorStatusBadge");
            const numeric = findChild(workspace, "imageNumericFormatButton");
            const copy = findChild(workspace, "imageCopyColorButton");
            verify(status && primary && secondary && numeric && copy);
            tryVerify(() => status.height <= 40, 5000, "status must stay on one line");
            verify(primary.labelItem.width >= primary.labelItem.implicitWidth, "A colour state: " + primary.labelItem.width + " / " + primary.labelItem.implicitWidth);
            verify(secondary.labelItem.width >= secondary.labelItem.implicitWidth, "B colour state: " + secondary.labelItem.width + " / " + secondary.labelItem.implicitWidth);
            verify(numeric.contentItem.implicitWidth <= numeric.availableWidth, "numeric-format label must fit");
            verify(copy.contentItem.implicitWidth <= copy.availableWidth, "colour-copy label must fit");
        }

        function test_keyboard_peek_holds_and_restores_snapshot() {
            imageReview.compareMode = 7;
            imageReview.fadePosition = 0.3;
            workspace.forceActiveFocus();
            keyPress(Qt.Key_QuoteLeft);
            compare(workspace.peekActive, true);
            compare(imageReview.compareMode, 0);
            compare(workspace.singleViewShowSecondary, false);
            // Drift during the hold must not enter the snapshot.
            imageReview.fadePosition = 0.9;
            keyRelease(Qt.Key_QuoteLeft);
            compare(workspace.peekActive, false);
            compare(imageReview.compareMode, 7);
            compare(imageReview.fadePosition, 0.3);
            // Shift+backtick peeks at B.
            keyPress(Qt.Key_QuoteLeft, Qt.ShiftModifier);
            compare(workspace.peekActive, true);
            compare(workspace.singleViewShowSecondary, true);
            keyRelease(Qt.Key_QuoteLeft);
            compare(workspace.peekActive, false);
            compare(imageReview.compareMode, 7);
            compare(workspace.singleViewShowSecondary, false);
        }

        function test_peek_button_holds_without_self_cancel() {
            imageReview.compareMode = 2;
            const button = findChild(workspace, "imagePeekButton");
            verify(button !== null);
            tryCompare(button, "visible", true);
            // The button joined the Flow when the diff mode made it visible, and the
            // fuller row can wrap, which grows the toolbar band on polish. Wait for a
            // window-wide polish pass (an Item-scoped wait would not flush the Flow,
            // the column heights and the stage anchors in one go); until those settle,
            // the stage's canvas can still float above the wrapped button row and eat
            // the press. The placement probe then confirms the Flow slot itself.
            waitForPolish(workspace.Window.window);
            tryVerify(() => button.x > 0, 5000, "the peek button must be placed by the Flow");
            // Real press-and-hold: the mode flips away from the availability condition the
            // moment the peek begins, and the button must stay able to hold and release.
            mousePress(button, button.width / 2, button.height / 2, Qt.LeftButton);
            const scenePos = button.mapToItem(null, 0, 0);
            verify(button.pressed, "the peek button must own the press (scene " + scenePos.x
                + "," + scenePos.y + ", size " + button.width + "x" + button.height + ")");
            tryCompare(workspace, "peekActive", true);
            wait(80);
            verify(workspace.peekActive, "the held peek must survive event loops");
            verify(button.enabled, "the peek button must stay enabled while peeking");
            mouseRelease(button, button.width / 2, button.height / 2, Qt.LeftButton);
            tryCompare(workspace, "peekActive", false);
            compare(imageReview.compareMode, 2, "release must restore the difference mode");
        }

        function test_peek_ends_when_the_pair_changes() {
            imageReview.compareMode = 7;
            workspace.forceActiveFocus();
            keyPress(Qt.Key_QuoteLeft);
            verify(workspace.peekActive);
            // A new material generation (here: the same images re-opened) must end the peek.
            verify(fixture.openStandardPair());
            tryCompare(workspace, "peekActive", false);
            if (!workspace.peekActive)
                keyRelease(Qt.Key_QuoteLeft);
        }

        function test_peek_ends_on_focus_loss() {
            imageReview.compareMode = 7;
            workspace.forceActiveFocus();
            keyPress(Qt.Key_QuoteLeft);
            verify(workspace.peekActive);
            // Any other item taking the keyboard ends the peek; a plain TextField keeps the
            // focus path isolated from the edit-mode cleanup.
            const field = createTemporaryQmlObject("import QtQuick.Controls; TextField { }", root);
            field.forceActiveFocus();
            tryCompare(workspace, "peekActive", false);
            if (!workspace.peekActive)
                keyRelease(Qt.Key_QuoteLeft);
            workspace.forceActiveFocus();
        }

        // ---- Space / T in every pair mode, with the edit negative -----------------------

        function test_space_and_t_enter_direct_look_from_every_pair_mode() {
            workspace.forceActiveFocus();
            const modes = [1, 5, 7, 2];
            for (const mode of modes) {
                imageReview.compareMode = mode;
                workspace.singleViewShowSecondary = false;
                keyClick(Qt.Key_Space);
                compare(imageReview.compareMode, 0, "Space enters the direct look from mode " + mode);
                compare(workspace.singleViewShowSecondary, true);
            }
            imageReview.compareMode = 5;
            workspace.singleViewShowSecondary = false;
            keyClick(Qt.Key_T);
            compare(imageReview.compareMode, 0);
            compare(workspace.singleViewShowSecondary, true);
        }

        // IMG-P2-a: activating a mode chip must hand the keyboard back to the workspace. A
        // focused Button maps Space to its own activation, so a chip without focusTarget keeps
        // the focus and Space re-fires the chip instead of reaching the workspace's
        // Keys.onSpacePressed. Without the fix, both the focus assertion and the A/B toggle
        // assertions below fail: compareMode stays 1 and singleViewShowSecondary stays false.
        function test_mode_chip_activation_hands_space_back_to_the_ab_toggle() {
            const chip = findChild(workspace, "imageModeSide");
            verify(chip !== null);
            verify(chip.visible);
            // Keyboard activation is the realistic path: Tab to the chip, Space to press it.
            chip.forceActiveFocus();
            verify(chip.activeFocus, "the case starts on the mode chip");
            keyClick(Qt.Key_Space);
            tryCompare(imageReview, "compareMode", 1);
            // The click handler must restore the workspace root as the focus item.
            tryCompare(workspace, "activeFocus", true);
            // The next Space is the documented A/B toggle, not a second chip activation.
            keyClick(Qt.Key_Space);
            compare(imageReview.compareMode, 0, "Space after a mode chip must toggle A/B");
            compare(workspace.singleViewShowSecondary, true, "Space must flip to the B side");
        }

        // UX-15: the image split line used to be drag-only while the video surface had
        // Alt+arrows since E1. Same chords, same steps, same axis gate as ReviewShortcuts.
        // They are application Shortcuts for the same reason the video side uses them: arrow
        // keys are consumed by whichever child owns the arrow keys for its own navigation, so
        // a branch in the workspace key handler would only fire when nothing else wanted them.
        function test_alt_arrows_move_the_split_line_on_its_own_axis() {
            imageReview.compareMode = 5;
            imageReview.wipeOrientation = 0; // vertical line: it travels left/right
            imageReview.wipePosition = 0.5;
            keyClick(Qt.Key_Right, Qt.AltModifier);
            compare(imageReview.wipePosition, 0.51);
            keyClick(Qt.Key_Left, Qt.AltModifier);
            compare(imageReview.wipePosition, 0.5);
            keyClick(Qt.Key_Right, Qt.ShiftModifier | Qt.AltModifier);
            compare(imageReview.wipePosition, 0.55, "Shift takes the 5 % step");
            // The axis the line cannot travel stays free for the platform binding.
            keyClick(Qt.Key_Up, Qt.AltModifier);
            compare(imageReview.wipePosition, 0.55);

            imageReview.wipeOrientation = 1; // horizontal line: it travels up/down
            keyClick(Qt.Key_Right, Qt.AltModifier);
            compare(imageReview.wipePosition, 0.55, "the wrong axis must not move the line");
            keyClick(Qt.Key_Up, Qt.AltModifier);
            compare(imageReview.wipePosition, 0.54);
            keyClick(Qt.Key_Down, Qt.AltModifier);
            compare(imageReview.wipePosition, 0.55);

            // Both ends clamp instead of running past the frame.
            imageReview.wipePosition = 0.995;
            keyClick(Qt.Key_Down, Qt.AltModifier);
            compare(imageReview.wipePosition, 1);

            // Edit mode is the only place this workspace has text entry, and it turns the
            // chords off wholesale rather than trusting focus to sort it out.
            imageReview.wipePosition = 0.5;
            workspace.imageEdit = imageEditMock;
            imageEditMock.beginSession(2, "mock", "mock");
            keyClick(Qt.Key_Down, Qt.AltModifier);
            compare(imageReview.wipePosition, 0.5, "editing keeps the split still");
            imageEditMock.endSession();
            workspace.imageEdit = null;

            // Outside the wipe comparison the chord is inert - the same gate the W key uses.
            imageReview.compareMode = 0;
            imageReview.wipePosition = 0.5;
            keyClick(Qt.Key_Down, Qt.AltModifier);
            compare(imageReview.wipePosition, 0.5);
        }

        function test_wipe_identity_plates_fit_the_name_and_their_partition() {
            imageReview.compareMode = 5;
            waitForPolish(workspace);
            const stage = findChild(workspace, "wipeOverlay");
            const first = findChild(stage, "wipeIdentityLeft");
            const second = findChild(stage, "wipeIdentityRight");
            verify(first.visible && second.visible);
            compare(first.width, first.implicitWidth, "the short B name needs no empty strip");
            compare(second.width, second.implicitWidth, "the short A name needs no empty strip");

            // Keep a thin but still labelled slice on each side of the vertical divider.
            // Its long-enough name must elide, and the plate must stay on its side.
            imageReview.wipePosition = 60 / stage.width;
            verify(first.visible && first.truncated);
            verify(first.parent.x + first.parent.width <= stage.splitX);
            imageReview.wipePosition = 0;
            verify(!first.parent.visible);
            imageReview.wipePosition = 1 - 60 / stage.width;
            verify(first.visible && !first.truncated);
            verify(second.visible && second.truncated);
            verify(second.parent.x >= stage.splitX);
            imageReview.wipePosition = 1;
            verify(!second.parent.visible);

            imageReview.wipeOrientation = 1;
            imageReview.wipePosition = 0.5;
            verify(first.visible && second.visible);
            compare(first.width, first.implicitWidth);
            compare(second.width, second.implicitWidth);
            compare(second.parent.x, first.parent.x, "top and bottom labels share the left inset");
            verify(first.parent.y + first.parent.height <= stage.splitY);
            verify(second.parent.y >= stage.splitY, "A plate at " + second.parent.y
                   + " must stay below split " + stage.splitY);
            imageReview.wipePosition = 1 - 46 / stage.height;
            verify(second.visible && second.parent.y >= stage.splitY);
            imageReview.wipePosition = 1;
            verify(!second.parent.visible);
            imageReview.wipeOrientation = 0;
            imageReview.wipePosition = 0.5;
            compare(second.parent.y, first.parent.y, "returning to left/right restores the top inset");
        }

        // VP-C: the split position is a number the user is setting, but it lived only in the
        // inspector or the immersive HUD. The handle now shows its own percentage while it is
        // in use and hides it when the interaction ends.
        function test_wipe_handle_shows_its_position_while_in_use() {
            imageReview.compareMode = 5;
            imageReview.wipeOrientation = 0;
            imageReview.wipePosition = 0.5;
            waitForPolish(workspace);
            const handle = findChild(workspace, "wipeHandle");
            verify(handle !== null, "the split handle must be reachable");
            const readout = findChild(handle, "wipePositionReadout");
            const readoutText = findChild(handle, "wipePositionReadoutText");
            verify(readout !== null && readoutText !== null);
            verify(!readout.visible, "no readout while the handle is at rest");

            // Keyboard use: focus is the honest signal (the pointer handlers never take
            // focus), and the nudge must update the live number.
            handle.forceActiveFocus(Qt.TabFocusReason);
            tryVerify(() => handle.activeFocus);
            tryCompare(readout, "visible", true);
            compare(readoutText.text, "50%");
            keyClick(Qt.Key_Right);
            tryCompare(imageReview, "wipePosition", 0.51);
            compare(readoutText.text, "51%");

            // Releasing the interaction takes the readout with it.
            handle.focus = false;
            tryCompare(readout, "visible", false);

            // The horizontal split mirrors the badge beside the grip and reads the same
            // position, so the two axes cannot drift.
            imageReview.wipeOrientation = 1;
            imageReview.wipePosition = 0.25;
            waitForPolish(workspace);
            compare(readoutText.text, "25%");
            handle.forceActiveFocus(Qt.TabFocusReason);
            tryCompare(readout, "visible", true);
            verify(readout.x >= 0 && readout.x + readout.width <= handle.width + 0.5,
                "the readout stays inside the handle");
            handle.focus = false;
            imageReview.compareMode = 0;
        }

        // IMG-P2-e: the canvas used to keep the plain arrow for every drawing tool, so the
        // pointer never said what a press would do. Each tool family now has its cursor, and a
        // magnified picture advertises that it can be dragged.
        function test_canvas_cursor_names_the_armed_tool() {
            workspace.singleViewShowSecondary = false;
            imageReview.compareMode = 0;
            const canvas = findChild(workspace, "imageCanvasMouseArea-2");
            verify(canvas !== null, "the primary canvas must expose its pointer area");
            imageReview.resetView();
            verify(!workspace.imageMagnified);
            compare(canvas.cursorShape, Qt.ArrowCursor);

            // Magnified: the open hand announces the pan before the grab (the closed hand is
            // the pre-existing drag state inside the viewport delegate).
            imageReview.setZoom(4.0);
            tryVerify(() => workspace.imageMagnified);
            compare(canvas.cursorShape, Qt.OpenHandCursor);
            imageReview.resetView();

            workspace.imageEdit = imageEditMock;
            verify(workspace.beginImageEdit());
            tryCompare(workspace, "editModeActive", true);
            // Aiming tools share the crosshair; the text tool takes the I-beam; selection
            // tools stay neutral so clicking a label does not read as drawing.
            workspace.editTool = "crop";
            compare(canvas.cursorShape, Qt.CrossCursor);
            workspace.editTool = "mosaic";
            compare(canvas.cursorShape, Qt.CrossCursor);
            workspace.editTool = "fill";
            compare(canvas.cursorShape, Qt.CrossCursor);
            workspace.editTool = "text";
            compare(canvas.cursorShape, Qt.IBeamCursor);
            workspace.editTool = "select";
            compare(canvas.cursorShape, Qt.ArrowCursor);
            workspace.editTool = "arrow";
            compare(canvas.cursorShape, Qt.ArrowCursor);
            workspace.finishImageEdit();
            workspace.imageEdit = null;
        }

        function test_zoom_readout_measures_displayed_sources_data() {
            return [{tag: "parallel", mode: 1}, {tag: "wipe", mode: 5}, {tag: "fade", mode: 7}];
        }

        function test_zoom_readout_measures_displayed_sources(data) {
            verify(fixture.openPair(64, 64, [255, 0, 0, 255], 32, 48, [0, 0, 255, 255]));
            imageReview.compareMode = data.mode;
            const readout = findChild(workspace, "imageZoomReadout");
            if (data.mode === 1) {
                const a = findChild(workspace, "primaryViewport").image;
                const b = findChild(workspace, "secondaryViewport").image;
                tryCompare(a, "status", Image.Ready);
                tryCompare(b, "status", Image.Ready);
                const dpr = workspace.Window.window.devicePixelRatio;
                const percentA = Math.round(a.width * dpr / 64 * 100);
                const percentB = Math.round(b.width * dpr / 32 * 100);
                verify(percentA !== percentB);
                compare(readout.text, "缩放 A " + percentA + "% · B " + percentB + "%（适应窗口）");
                workspace.trueSize = true;
                compare(readout.text, "缩放 100%（1:1 像素基准）");
                imageReview.zoomBy(2, 0.5, 0.5);
                compare(readout.text, "缩放 200%（1:1 像素基准）");
                return;
            }

            workspace.trueSize = true;
            compare(readout.text, "缩放 A 100% · B 横 200% / 纵 133%（1:1 像素基准）");
            imageReview.zoomBy(2, 0.5, 0.5);
            compare(readout.text, "缩放 A 200% · B 横 400% / 纵 267%（1:1 像素基准）");
            const mixedWidth = readout.width;
            if (data.mode === 5)
                imageReview.wipePosition = 0;
            else
                imageReview.fadePosition = 0;
            compare(readout.text, "缩放 A 200%（1:1 像素基准）");
            compare(readout.width, mixedWidth, "the split or fade knob must not reflow the status bar");
            if (data.mode === 5)
                imageReview.wipePosition = 1;
            else
                imageReview.fadePosition = 1;
            compare(readout.text, "缩放 B 横 400% / 纵 267%（1:1 像素基准）");
            compare(readout.width, mixedWidth);
        }

        function test_zoom_readout_follows_single_source_and_unavailable_difference() {
            verify(fixture.openPair(64, 64, [255, 0, 0, 255], 32, 48, [0, 0, 255, 255]));
            imageReview.compareMode = 0;
            const readout = findChild(workspace, "imageZoomReadout");
            const image = findChild(workspace, "primaryViewport").image;
            const dpr = workspace.Window.window.devicePixelRatio;
            tryCompare(image, "status", Image.Ready);
            compare(readout.text, "缩放 " + Math.round(image.width * dpr / 64 * 100) + "%（适应窗口）");
            workspace.singleViewShowSecondary = true;
            tryCompare(image, "sourceSize", Qt.size(32, 48));
            compare(readout.text, "缩放 " + Math.round(image.width * dpr / 32 * 100) + "%（适应窗口）");
            imageReview.resampleAllowed = false;
            imageReview.compareMode = 2;
            compare(imageReview.hasDiffResult, false);
            compare(readout.text, "缩放 —");
        }

        function test_anisotropic_zoom_leaves_status_actions_reachable() {
            verify(fixture.openPair(64, 64, [255, 0, 0, 255], 32, 48, [0, 0, 255, 255]));
            imageReview.compareMode = 5;
            workspace.trueSize = true;
            workspace.compactChrome = true;
            imageReview.zoomBy(8, 0.5, 0.5);
            verify(imageReview.captureProbeSample(2, 0, 0));
            const hints = findChild(workspace, "imageStatusHints");
            const readout = findChild(hints, "imageZoomReadout");
            const numeric = findChild(hints, "imageNumericFormatButton");
            const copy = findChild(hints, "imageCopyColorButton");
            for (const width of [960, 800, 560]) {
                root.width = width;
                root.height = width === 960 ? 640 : 480;
                waitForPolish(hints);
                verify(readout.text.includes("横 1600% / 纵 1067%"));
                verify(copy.enabled && numeric.enabled);
                compare(numeric.y, readout.y);
                compare(copy.y, readout.y);
                verify(numeric.x >= readout.x + readout.width);
                verify(copy.x >= numeric.x + numeric.width);
                verify(copy.x + copy.width <= hints.width);
                if (fixture.evidenceDirectory.length > 0) {
                    waitForRendering(workspace);
                    grabImage(workspace).save(fixture.evidenceDirectory + "/image-wipe-scale-" + width + ".png");
                }
            }
        }

        // IMG-P2-b: keyboard zoom parity with the wheel - Ctrl+= in, Ctrl+- out, Ctrl+0 fit -
        // and the chords stay out of the way while an edit session owns the canvas.
        function test_keyboard_zoom_steps_and_resets() {
            imageReview.compareMode = 0;
            workspace.singleViewShowSecondary = false;
            imageReview.resetView();
            waitForPolish(workspace);
            const base = imageReview.zoom;
            keyClick(Qt.Key_Equal, Qt.ControlModifier);
            tryVerify(() => imageReview.zoom > base + 0.001, 5000, "Ctrl+= must zoom in");
            keyClick(Qt.Key_Minus, Qt.ControlModifier);
            tryVerify(() => Math.abs(imageReview.zoom - base) < 0.001, 5000, "Ctrl+- must zoom back out");
            keyClick(Qt.Key_Equal, Qt.ControlModifier);
            tryVerify(() => imageReview.zoom > base + 0.001, 5000, "a second Ctrl+= zooms again");
            keyClick(Qt.Key_0, Qt.ControlModifier);
            tryVerify(() => Math.abs(imageReview.zoom - base) < 0.001, 5000, "Ctrl+0 must restore fit");

            // Editing owns the canvas: a chord must not move the picture under a stroke.
            workspace.imageEdit = imageEditMock;
            verify(workspace.beginImageEdit());
            tryCompare(workspace, "editModeActive", true);
            keyClick(Qt.Key_Equal, Qt.ControlModifier);
            compare(imageReview.zoom, base);
            workspace.finishImageEdit();
            workspace.imageEdit = null;
        }

        function test_space_does_not_switch_while_editing_or_in_a_text_field() {
            workspace.imageEdit = imageEditMock;
            imageEditMock.beginSession(2, "mock", "mock");
            imageReview.compareMode = 0;
            workspace.singleViewShowSecondary = false;
            workspace.trueSize = false;
            workspace.crosshairVerbose = false;
            workspace.forceActiveFocus();
            keyClick(Qt.Key_Space);
            compare(workspace.singleViewShowSecondary, false, "editing keeps the single view locked");
            // A focused text field consumes the keys entirely — and actually receives the
            // characters, which proves the workspace never stole them from the editor.
            workspace.editTool = "text";
            const field = findChild(workspace, "imageEditAnnotationTextField");
            verify(field !== null);
            field.forceActiveFocus();
            const before = field.text;
            keyClick(Qt.Key_Space);
            compare(workspace.singleViewShowSecondary, false);
            verify(field.activeFocus);
            compare(field.text, before + " ", "the field received the space");
            keyClick(Qt.Key_T);
            compare(field.text, before + " t", "the field received the t");
            keyClick(Qt.Key_P);
            compare(workspace.crosshairVerbose, false, "P must not toggle behind a text field");
            compare(field.text, before + " tp", "the field received the p");
            keyClick(Qt.Key_Z);
            compare(workspace.trueSize, false, "Z must not flip view state behind a text field");
            compare(field.text, before + " tpz", "the field received the z");
            verify(!workspace.peekActive);
            workspace.editTool = "crop";
            imageEditMock.endSession();
            workspace.imageEdit = null;
        }

        // The channel-view and probe verbs belong to the comparison view; edit mode replaces
        // that view with the working copy and hides the mode row, so A/O/P used to change state
        // the user could not see until 返回查看.
        function test_channel_view_keys_are_inert_while_editing() {
            workspace.imageEdit = imageEditMock;
            imageEditMock.beginSession(2, "mock", "mock");
            workspace.forceActiveFocus();
            tryCompare(workspace, "editModeActive", true);
            const modeBefore = workspace.viewMode;
            const verboseBefore = workspace.crosshairVerbose;
            keyClick(Qt.Key_A);
            compare(workspace.viewMode, modeBefore, "A must not switch the hidden view while editing");
            keyClick(Qt.Key_O);
            compare(workspace.viewMode, modeBefore, "O must not switch the hidden view while editing");
            keyClick(Qt.Key_P);
            compare(workspace.crosshairVerbose, verboseBefore,
                "P must not toggle the probe behind the working copy");

            // Leaving the editor hands the verbs back: the same A press switches the view.
            imageEditMock.endSession();
            workspace.imageEdit = null;
            workspace.forceActiveFocus();
            tryCompare(workspace, "editModeActive", false);
            keyClick(Qt.Key_A);
            compare(workspace.viewMode, modeBefore === 1 ? 0 : 1,
                "A switches the view again after editing");
        }

        // IMG-01: the editor-first chord. The controller has owned undo()/redo() and their
        // step labels since day one; only the keyboard path was missing. Ctrl+Z undoes,
        // Ctrl+Shift+Z and Ctrl+Y redo, plain Z keeps its view-size meaning, and a focused
        // text field keeps its own Ctrl+Z because the field accepts the event first.
        function test_ctrl_z_and_ctrl_y_drive_the_edit_history() {
            workspace.forceActiveFocus();
            imageEditMock.undoCalls = 0;
            imageEditMock.redoCalls = 0;

            // Outside an edit session the chords stay inert - same gate as the W key.
            keyClick(Qt.Key_Z, Qt.ControlModifier);
            keyClick(Qt.Key_Y, Qt.ControlModifier);
            compare(imageEditMock.undoCalls, 0, "no edit session: no undo");
            compare(imageEditMock.redoCalls, 0, "no edit session: no redo");

            workspace.imageEdit = imageEditMock;
            imageEditMock.beginSession(2, "mock", "mock");
            imageEditMock.canUndo = true;
            imageEditMock.canRedo = true;

            // The chords only reach the handler while the workspace owns focus. A full run once lost
            // it - the case then reported "redo did nothing", which reads like a broken handler.
            // Stating the precondition separates "the chord never arrived" from "the handler ignored it".
            verify(workspace.activeFocus, "the workspace must hold focus or the chord is never delivered");
            keyClick(Qt.Key_Z, Qt.ControlModifier);
            compare(imageEditMock.undoCalls, 1, "Ctrl+Z undoes");
            compare(imageEditMock.redoCalls, 0);
            verify(workspace.activeFocus, "focus must survive the first chord, or the next one is lost");
            keyClick(Qt.Key_Z, Qt.ControlModifier | Qt.ShiftModifier);
            // This assertion failed once in a full run and never in isolation. If it fails again the
            // message must say which gate was closed, otherwise the next investigation starts over.
            compare(imageEditMock.redoCalls, 1,
                    "Ctrl+Shift+Z redoes (editModeActive=" + workspace.editModeActive
                    + " anyEditDialogOpen=" + workspace.anyEditDialogOpen
                    + " imageEditSet=" + (workspace.imageEdit !== null) + ")");
            compare(imageEditMock.undoCalls, 1);
            keyClick(Qt.Key_Y, Qt.ControlModifier);
            compare(imageEditMock.redoCalls, 2, "Ctrl+Y redoes");
            compare(imageEditMock.undoCalls, 1);

            // Plain Z keeps the canvas verb, and Ctrl+Alt+Z keeps its platform meaning.
            workspace.trueSize = false;
            keyClick(Qt.Key_Z);
            compare(workspace.trueSize, true, "plain Z still flips the view size");
            keyClick(Qt.Key_Z, Qt.ControlModifier | Qt.AltModifier);
            compare(imageEditMock.undoCalls, 1, "Ctrl+Alt+Z is not an undo chord");

            // A focused text field consumes the chord entirely: the workspace never sees it.
            workspace.editTool = "text";
            const field = findChild(workspace, "imageEditAnnotationTextField");
            verify(field !== null);
            field.forceActiveFocus();
            keyClick(Qt.Key_Z, Qt.ControlModifier);
            compare(imageEditMock.undoCalls, 1, "the field keeps its own Ctrl+Z");
            verify(field.activeFocus);
            workspace.editTool = "crop";

            imageEditMock.canUndo = false;
            imageEditMock.canRedo = false;
            imageEditMock.endSession();
            workspace.imageEdit = null;
        }

        // IMG-02: product §4 - the pointer may leave the canvas with the readout intact,
        // but the crosshair must hide. The wipe and fade overlays used to clear only the
        // cursor pixel and left hoverPoint (what the crosshair binds) frozen at the last
        // position, which reads as a live sample in exactly the two pixel-checking modes.
        function test_overlay_exit_hides_the_crosshair() {
            const button = findChild(workspace, "imageCopyColorButton");
            verify(button !== null);
            for (const mode of [5, 7]) {
                const overlay = findChild(workspace, mode === 5 ? "wipeOverlay" : "fadeOverlay");
                verify(overlay !== null);
                imageReview.compareMode = mode;
                tryCompare(overlay, "visible", true, 5000, "mode " + mode + " must show its overlay");
                // The overlay's hover MouseArea is its only hoverEnabled child.
                var area = null;
                for (var i = 0; i < overlay.children.length; ++i) {
                    if (overlay.children[i].hoverEnabled === true) {
                        area = overlay.children[i];
                        break;
                    }
                }
                verify(area !== null, "mode " + mode + " needs a hover area");
                // Hover a quarter into the DRAWN IMAGE, not the overlay centre: the wipe
                // handle owns the split line (the centre in the default layout) and would
                // eat the synthetic move, and the letterbox around a fit-zoomed image
                // clears the hover instead of establishing one.
                const hoverImage = findChild(overlay, mode === 5 ? "wipePrimaryImage" : "fadePrimaryImage");
                verify(hoverImage !== null);
                tryVerify(() => hoverImage.status === Image.Ready);
                const hoverAt = hoverImage.mapToItem(area, hoverImage.width * 0.25, hoverImage.height * 0.5);
                mouseMove(area, hoverAt.x, hoverAt.y);
                tryVerify(() => workspace.hoverPoint !== null, 5000,
                    "hover must establish in mode " + mode);
                // Leaving to a control outside the canvas hides the crosshair; the frozen
                // probe keeps the last sample, exactly like the slot viewports' exit path.
                mouseMove(button, button.width / 2, button.height / 2);
                tryCompare(workspace, "hoverPoint", null, 5000,
                    "mode " + mode + " must hide the crosshair when the pointer leaves");
            }
            imageReview.compareMode = 0;
        }

        // IMG-03: a JPEG save asks for its quality first and passes it through to the
        // controller. The tool exists to inspect compression, so the save must never pick a
        // quality invisibly (Qt's default of 75 was exactly that).
        function test_jpeg_save_asks_for_quality_and_passes_it_through() {
            workspace.imageEdit = imageEditMock;
            imageEditMock.beginSession(2, "mock", "mock");
            imageEditMock.lastSaveArgs = null;
            workspace.lastJpegQuality = 90;

            const dialog = findChild(workspace, "imageEditJpegQualityDialog");
            verify(dialog !== null);
            dialog.open();
            tryCompare(dialog, "visible", true);
            // The chooser states the white compositing rather than assuming it.
            const body = dialog.contentItem;
            verify(body !== null);
            let compositingStated = false;
            for (var i = 0; i < body.children.length; ++i) {
                if (body.children[i].text !== undefined
                        && body.children[i].text.indexOf("白色") >= 0)
                    compositingStated = true;
            }
            verify(compositingStated, "the dialog must state the white compositing");

            dialog.quality = 42;
            const save = findChild(workspace, "imageEditJpegQualitySaveButton");
            const cancel = findChild(workspace, "imageEditJpegQualityCancelButton");
            verify(save !== null && cancel !== null);
            save.clicked();
            verify(imageEditMock.lastSaveArgs !== null, "the save must have been issued");
            compare(imageEditMock.lastSaveArgs.quality, 42, "the chosen quality reaches the controller");
            compare(imageEditMock.lastSaveArgs.flattenAlpha, true);
            compare(imageEditMock.lastSaveArgs.background, "#ffffff");
            compare(workspace.lastJpegQuality, 42, "the choice is remembered for the next save");
            tryCompare(dialog, "visible", false);

            // Cancel writes nothing and keeps the remembered quality.
            imageEditMock.lastSaveArgs = null;
            workspace.lastJpegQuality = 55;
            dialog.open();
            tryCompare(dialog, "visible", true);
            cancel.clicked();
            tryCompare(dialog, "visible", false);
            verify(imageEditMock.lastSaveArgs === null, "cancel must not save");

            imageEditMock.endSession();
            workspace.imageEdit = null;
        }

        // IMG-05: the floating card's coordinates must come from the grid of the side that
        // was sampled. A hover point is normalised against its own image, so an A-grid card
        // next to a B sample names pixels that do not exist when the pair sizes differ.
        function test_overlay_card_coordinates_use_the_sampled_sides_grid() {
            verify(fixture.openPair(64, 64, [120, 130, 140, 255], 32, 48, [122, 128, 140, 255]));
            imageReview.compareMode = 5;
            const overlay = findChild(workspace, "wipeOverlay");
            verify(overlay !== null);
            tryCompare(overlay, "visible", true);
            var area = null;
            for (var i = 0; i < overlay.children.length; ++i) {
                if (overlay.children[i].hoverEnabled === true) {
                    area = overlay.children[i];
                    break;
                }
            }
            verify(area !== null);
            const secondary = findChild(overlay, "wipeSecondaryImage");
            verify(secondary !== null);
            tryVerify(() => secondary.status === Image.Ready);
            // B fills the square wipe, but its original pixel grid is 32 by 48.
            const at = secondary.mapToItem(area, secondary.width * 0.26, secondary.height * 0.51);
            mouseMove(area, at.x, at.y);
            tryVerify(() => workspace.hoverPoint !== null, 5000);
            compare(workspace.hoverPoint.sourceSlot, 3, "the left half samples B");

            const card = findChild(workspace, "imageCrosshairCoordinateText-wipe");
            verify(card !== null);
            tryVerify(() => card.text.length > 0);
            const parsed = card.text.match(/^\((\d+), (\d+)\)/);
            verify(parsed !== null, "coordinate format: " + card.text);
            compare(Number(parsed[1]), 8);
            compare(Number(parsed[2]), 24);
            workspace.crosshairVerbose = true;
            verify(card.text.includes("B 原图") && card.text.includes("R 122"), card.text);
            const delta = findChild(workspace, "imagePairDeltaLabel");
            verify(delta !== null);
            function verifyReadout() {
                const pair = workspace.readoutPairSample;
                verify(pair.a.unaligned && !pair.a.valid);
                verify(pair.b.valid);
                compare(pair.b.x, 8);
                compare(pair.b.y, 24);
                compare(pair.b.r, 122);
                verify(workspace.pairReadoutText().includes("A: 未对齐"));
                compare(delta.visible, false);
                compare(imageReview.probeColorText(2), "#7A808CFF");
            }
            verifyReadout();
            workspace.clearImageHover();
            verifyReadout();

            verify(fixture.openStandardPair());
            imageReview.compareMode = 0;
        }

        // IMG-06: the transient compact details panel never swallows the canvas - it is
        // capped at half the stage and scrolls inside - and it dismisses on Esc.
        function test_compact_details_panel_caps_height_and_esc_dismisses_it() {
            workspace.compactChrome = true;
            workspace.compactDetailsOpen = true;
            const panel = findChild(workspace, "imageCompactDetailsPanel");
            verify(panel !== null);
            tryCompare(panel, "visible", true);
            // The canvas area fills the stage, so its height is the ceiling the panel's
            // half-stage cap is computed from (ids are component-scoped and unreadable here).
            const canvas = findChild(workspace, "imageCanvasMouseArea-2");
            verify(canvas !== null);
            verify(panel.height <= canvas.height * 0.5 + 0.01,
                   "the panel may not cover more than half the stage: " + panel.height);
            verify(panel.clip, "overflow is cut, not painted over the image");

            workspace.forceActiveFocus();
            keyClick(Qt.Key_Escape);
            compare(workspace.compactDetailsOpen, false, "Esc dismisses the panel");

            workspace.compactChrome = false;
            workspace.compactDetailsOpen = false;
        }

        // ---- FLOW3 single-directory stepping ------------------------------------------

        function test_arrows_step_the_single_directory_only_while_a_cursor_is_active() {
            const steps = [];
            const jumps = [];
            const onStep = delta => steps.push(delta);
            const onJump = toLast => jumps.push(toLast);
            workspace.folderStepRequested.connect(onStep);
            workspace.folderJumpRequested.connect(onJump);
            try {
                workspace.forceActiveFocus();
                keyClick(Qt.Key_Right);
                keyClick(Qt.Key_Left);
                compare(steps.length, 0, "without a directory cursor the arrows must stay quiet");

                workspace.folderBrowseActive = true;
                workspace.folderBrowseText = "2 / 7";
                keyClick(Qt.Key_Right);
                keyClick(Qt.Key_Left);
                keyClick(Qt.Key_Down);
                keyClick(Qt.Key_Up);
                compare(steps.join(","), "1,-1,1,-1", "arrow direction maps to directory direction");
                keyClick(Qt.Key_Home);
                keyClick(Qt.Key_End);
                compare(jumps.join(","), "false,true", "Home/End reach the directory edges");

                const label = findChild(workspace, "imageFolderPositionLabel");
                verify(label !== null);
                compare(label.visible, true);
                compare(label.text, "2 / 7", "the toolbar states the position the keys will move from");
            } finally {
                workspace.folderStepRequested.disconnect(onStep);
                workspace.folderJumpRequested.disconnect(onJump);
                workspace.folderBrowseActive = false;
                workspace.folderBrowseText = "";
            }
        }

        function test_modifier_combos_never_toggle_or_peek() {            // Ctrl/Alt variants keep their platform meanings: no pair flip, no peek.
            imageReview.compareMode = 7;
            workspace.singleViewShowSecondary = false;
            workspace.forceActiveFocus();
            keyClick(Qt.Key_T, Qt.ControlModifier);
            compare(imageReview.compareMode, 7);
            compare(workspace.singleViewShowSecondary, false);
            keyClick(Qt.Key_T, Qt.AltModifier);
            compare(imageReview.compareMode, 7);
            compare(workspace.singleViewShowSecondary, false);
            keyClick(Qt.Key_QuoteLeft, Qt.ControlModifier);
            compare(workspace.peekActive, false);
            compare(imageReview.compareMode, 7);
            keyClick(Qt.Key_QuoteLeft, Qt.AltModifier);
            compare(workspace.peekActive, false);
            compare(imageReview.compareMode, 7);
            // Positive control on the same setup: plain Shift+` still peeks at B.
            keyPress(Qt.Key_QuoteLeft, Qt.ShiftModifier);
            compare(workspace.peekActive, true);
            compare(workspace.singleViewShowSecondary, true);
            keyRelease(Qt.Key_QuoteLeft, Qt.ShiftModifier);
            compare(workspace.peekActive, false);
            imageReview.compareMode = 0;
        }

        // ---- Coordinate card verbosity (P) -----------------------------------------------

        function test_p_toggles_concise_and_detailed_card() {
            hoverAt(0.5, 0.5);
            const card = findChild(workspace, "imageCrosshairCoordinateText-2");
            verify(card !== null);
            verify(/^\d+, \d+$/.test(card.text));
            workspace.forceActiveFocus();
            keyClick(Qt.Key_P);
            compare(workspace.crosshairVerbose, true);
            verify(card.text.indexOf("R 120") >= 0, "detailed card names the original sample");
            verify(card.text.indexOf("G 130") >= 0);
            keyClick(Qt.Key_P);
            compare(workspace.crosshairVerbose, false);
            verify(/^\d+, \d+$/.test(card.text));
            workspace.clearImageHover();
        }

        // ---- Z: fit / 100% ---------------------------------------------------------------

        function test_z_flips_fit_and_true_size() {
            workspace.trueSize = false;
            imageReview.setZoom(2.5);
            workspace.forceActiveFocus();
            keyClick(Qt.Key_Z);
            compare(workspace.trueSize, true);
            compare(imageReview.zoom, 1);
            keyClick(Qt.Key_Z);
            compare(workspace.trueSize, false);
            compare(imageReview.zoom, 1);
        }

        // ---- Marquee feedback --------------------------------------------------------------

        function test_marquee_outside_reports_and_inside_zooms() {
            const canvas = hoverAt(0.5, 0.5);
            const zoomBefore = imageReview.zoom;
            // Far-left letterbox: the whole rectangle misses the image.
            mousePress(canvas, 20, 20, Qt.LeftButton, Qt.ShiftModifier);
            mouseMove(canvas, 60, 60);
            mouseRelease(canvas, 60, 60, Qt.LeftButton);
            compare(imageReview.zoom, zoomBefore, "a marquee that misses the image must not zoom");
            tryVerify(() => workspace.marqueeNoticeText.length > 0);
            verify(workspace.marqueeNoticeText.indexOf("框选") >= 0);
            // Negative control: a marquee on the picture zooms and stays quiet.
            const notice = findChild(workspace, "imageMarqueeNotice");
            verify(notice !== null);
            workspace.marqueeNoticeText = "";
            const cx = canvas.width / 2;
            const cy = canvas.height / 2;
            mousePress(canvas, cx - 30, cy - 30, Qt.LeftButton, Qt.ShiftModifier);
            mouseMove(canvas, cx + 30, cy + 30);
            mouseRelease(canvas, cx + 30, cy + 30, Qt.LeftButton);
            tryVerify(() => imageReview.zoom > zoomBefore);
            compare(workspace.marqueeNoticeText, "");
            workspace.clearImageHover();
        }

        // ---- Observation badge: background cycle + one-step reset --------------------------

        function test_observation_badge_cycles_background_and_resets() {
            const badge = findChild(workspace, "imageAlphaObservationBadge");
            verify(badge !== null);
            workspace.backgroundMode = 2;
            tryCompare(badge, "visible", true);
            mouseClick(badge, 6, badge.height / 2, Qt.LeftButton);
            tryCompare(workspace, "backgroundMode", 3);
            mouseClick(badge, 6, badge.height / 2, Qt.LeftButton);
            tryCompare(workspace, "backgroundMode", 0);
            mouseClick(badge, 6, badge.height / 2, Qt.LeftButton);
            tryCompare(workspace, "backgroundMode", 1);
            tryCompare(badge, "visible", false);
            // The reset button restores both observation axes at once.
            imageReview.viewMode = 1;
            workspace.backgroundMode = 2;
            tryCompare(badge, "visible", true);
            const reset = findChild(workspace, "imageAlphaObservationResetButton");
            verify(reset !== null);
            mouseClick(reset, reset.width / 2, reset.height / 2, Qt.LeftButton);
            tryCompare(workspace, "backgroundMode", 1);
            tryCompare(imageReview, "viewMode", 0);
            tryCompare(badge, "visible", false);
        }

        // ---- A/B chip drop-replace ----------------------------------------------------------

        function test_source_chip_drop_replace_signals_and_filter() {
            verify(workspace.isImageFileUrl("file:///pictures/shot.PNG") === true);
            verify(workspace.isImageFileUrl("file:///videos/clip.mp4") === false);
            const dropAreaA = findChild(workspace, "imageSourceChipDropAreaA");
            const dropAreaB = findChild(workspace, "imageSourceChipDropAreaB");
            verify(dropAreaA !== null);
            verify(dropAreaB !== null);
            const spyA = createTemporaryQmlObject("import QtTest; SignalSpy { target: workspace; signalName: \"replacePrimaryDropped\" }", root);
            const spyB = createTemporaryQmlObject("import QtTest; SignalSpy { target: workspace; signalName: \"replaceSecondaryDropped\" }", root);
            // Qt 6 exposes no on* signal handler for external invocation (verified by
            // guard failure), and DropArea.dropped() coerces a plain JS argument to
            // null, so the C++ DropEvent hop into the chip cannot be driven from a
            // QML harness — that hop stays a recorded coverage gap. Drive the chip's
            // own QML-declared signal instead: it is the contract Main.qml consumes,
            // and it carries the URL the drop handler forwards.
            const chipA = findChild(workspace, "imageSourceChipA");
            const chipB = findChild(workspace, "imageSourceChipB");
            verify(chipA !== null);
            verify(chipB !== null);
            chipA.replaceDropped("file:///pictures/new-a.png");
            compare(spyA.count, 1);
            compare(String(spyA.signalArguments[0][0]), "file:///pictures/new-a.png");
            compare(spyB.count, 0);
            chipB.replaceDropped("file:///pictures/new-b.png");
            compare(spyB.count, 1);
            compare(String(spyB.signalArguments[0][0]), "file:///pictures/new-b.png");
        }

        // ---- IMG-10: brush cursor previews the stroke footprint ------------------------------

        // The slider states a number; the ring shows what that number covers. The ring is
        // armed only for the brush (a rect tool's footprint is defined by the drag, and text
        // places a caret), only while the pointer is over the picture, and only in edit mode -
        // so it can never appear over the review canvas where it would read as a probe.
        function test_brush_cursor_shows_the_stroke_footprint_only_while_armed() {
            workspace.imageEdit = imageEditMock;
            verify(workspace.beginImageEdit());
            tryCompare(workspace, "editModeActive", true);

            const cursor = findChild(workspace, "imageBrushCursor-2");
            verify(cursor !== null);
            workspace.editTool = "brush";
            workspace.brushWidth = 24;

            // No pointer over the picture yet: there is no footprint to preview.
            workspace.hoverPoint = null;
            waitForPolish(cursor);
            verify(!cursor.visible, "the ring must stay hidden without a hover point");

            // Park the pointer over the picture: the ring appears, and its diameter is the
            // stroke width mapped through the same base scale the image is drawn with.
            workspace.hoverPoint = {
                "sourceSlot": 2,
                "normX": 0.5,
                "normY": 0.5,
                "imgX": 8,
                "imgY": 6
            };
            tryVerify(() => cursor.visible);
            const imageItem = findChild(workspace, "imageViewport-2");
            verify(imageItem !== null);
            const expected = 24 * imageItem.effectiveBaseScale * workspace.zoom;
            tryVerify(() => Math.abs(cursor.brushStrokeDiameter - expected) < 0.001);

            // Widening the brush widens the ring: the preview tracks the setting live.
            workspace.brushWidth = 48;
            tryVerify(() => Math.abs(cursor.brushStrokeDiameter - 48 * imageItem.effectiveBaseScale * workspace.zoom) < 0.001);

            // Only the brush has a footprint to preview.
            verify(workspace.isBrushArmedTool("brush"));
            verify(!workspace.isBrushArmedTool("rect"), "a rect tool's footprint is the drag itself");
            verify(!workspace.isBrushArmedTool("text"), "text places a caret, not a stroke");
        }


        // ---- IMG-08: arrow keys pan a magnified picture --------------------------------

        // The arrows step folder pairs while the whole picture is visible (their long-standing
        // meaning), and pan the picture once it is magnified - the only way to reach a zoomed
        // detail without the mouse. A clamped pan says so instead of looking broken (IMG-07's
        // lesson), and PageUp/PageDown carry pair stepping while magnified.
        function test_arrow_keys_pan_a_magnified_picture_and_report_the_edge() {
            // UX-15: the arrow keys are consumed by whichever child owns them for its own
            // navigation, so the workspace handler only fires when the workspace itself holds
            // focus - the same reason the Alt+arrow split-line shortcuts are Shortcuts.
            workspace.forceActiveFocus();
            workspace.imageEdit = imageEditMock;
            verify(workspace.beginImageEdit());
            tryCompare(workspace, "editModeActive", true);
            workspace.editTool = "brush";
            workspace.forceActiveFocus();

            // Not magnified: the arrows keep stepping, and nothing pans.
            verify(!workspace.imageMagnified, "a fit-sized picture is not magnified");
            const panBefore = workspace.imageReview ? workspace.imageReview.panX : 0;
            keyClick(Qt.Key_Right);
            verify(workspace.imageReview === null || Math.abs(workspace.imageReview.panX - panBefore) < 0.0001,
                "an unmagnified picture must not pan on an arrow key");

            // Magnify: the same key now pans, and the pan centre moves right.
            // resetView() first: it restores BOTH zoom and pan, so magnifying before it
            // would be undone a line later.
            workspace.imageReview.resetView();
            workspace.imageReview.setZoom(4.0);
            tryVerify(() => workspace.imageMagnified);
            // The canvas must hold focus for the workspace key handler to see the arrows;
            // the edit ribbon takes focus when the session starts, so re-take it here.
            workspace.forceActiveFocus();
            const start = workspace.imageReview.panX;
            keyClick(Qt.Key_Right);
            // One plain step is 0.1 normalised divided by the zoom (4) = 0.025. The pan is
            // committed synchronously, but the binding that republishes panX into the
            // workspace needs an event-loop turn, so this waits rather than assuming.
            waitForPolish(workspace);
            verify(workspace.imageReview.panX > start,
                "an arrow key must pan a magnified picture (start " + start + ", now " + workspace.imageReview.panX + ")");

            // A clamped pan reports the edge instead of swallowing the key. Drive the pan to
            // the rightmost position first (panBy's delta is a drag delta, so a negative x
            // moves the view right), then one more Right must speak up; a loop that stopped
            // as soon as the edge was reached would stop on the last *moving* press.
            workspace.imageReview.panBy(-4.0, 0);
            tryVerify(() => workspace.imageReview.panX >= 0.999);
            workspace.marqueeNoticeText = "";
            keyClick(Qt.Key_Right);
            verify(workspace.marqueeNoticeText.indexOf("边缘") >= 0,
                "a clamped pan must name the edge: " + workspace.marqueeNoticeText);

            // Left pans back, and the vertical axis is independent.
            const back = workspace.imageReview.panX;
            keyClick(Qt.Key_Left);
            tryVerify(() => workspace.imageReview.panX < back);
            const yBefore = workspace.imageReview.panY;
            keyClick(Qt.Key_Down);
            tryVerify(() => workspace.imageReview.panY > yBefore);

            // Shift doubles the step, so a long traverse costs fewer keypresses. Compare the
            // distance travelled from the centre, not the absolute pan value: both runs start
            // at 0.5, so an absolute comparison (0.55 vs 0.525) answers the wrong question.
            workspace.imageReview.resetView();
            workspace.imageReview.setZoom(4.0);
            keyClick(Qt.Key_Right, Qt.ShiftModifier);
            const shiftedStep = workspace.imageReview.panX - 0.5;
            workspace.imageReview.resetView();
            workspace.imageReview.setZoom(4.0);
            keyClick(Qt.Key_Right);
            const plainStep = workspace.imageReview.panX - 0.5;
            verify(shiftedStep > plainStep * 1.5,
                "Shift must move further than a plain step (" + shiftedStep + " vs " + plainStep + ")");

            // Pair stepping survives on the page keys while magnified: PageDown must never
            // reach the pan path (there is no vertical page-pan), so the view stays put.
            verify(workspace.imageMagnified);
            const pageBeforeY = workspace.imageReview.panY;
            keyClick(Qt.Key_PageDown);
            verify(Math.abs(workspace.imageReview.panY - pageBeforeY) < 0.0001,
                "PageDown steps pairs while magnified; it must not pan");
        }

        // 原大 100 % of a picture larger than the stage is the most common magnified state in
        // pixel-exact review. The arrows must pan it there too: the predicate used to read the
        // zoom multiplier alone (zoom > 1), so 100 % fell through to folder stepping and an
        // arrow press silently opened the neighbouring picture instead of moving the view.
        function test_true_size_picture_pans_before_stepping_the_directory() {
            // 1920 px wide stays past the ~936 px logical stage at 100 % even on a host whose
            // device pixel ratio makes a source pixel smaller than a logical one.
            verify(fixture.openPair(1920, 1080, [120, 130, 140, 255], 1920, 1080, [122, 128, 140, 255]));
            const steps = [];
            const onStep = delta => steps.push(delta);
            workspace.folderStepRequested.connect(onStep);
            try {
                workspace.trueSize = false;
                workspace.toggleTrueSize();
                tryCompare(workspace, "trueSize", true);
                compare(workspace.imageReview.zoom, 1.0, "原大 is exactly the 100 % scale");
                tryVerify(() => workspace.imageMagnified, 5000,
                    "a 1920 px picture inside a 960 px stage is past the viewport at 100 %");

                workspace.folderBrowseActive = true;
                workspace.folderBrowseText = "2 / 7";
                workspace.forceActiveFocus();
                const start = workspace.imageReview.panX;
                const imageItem = findChild(workspace, "imageViewport-2");
                verify(imageItem !== null);
                keyClick(Qt.Key_Right);
                waitForPolish(workspace);
                compare(steps.length, 0,
                    "at 100 % the arrow must pan, not open the neighbouring picture (steps " + steps.join(",") +
                    ", magnified " + workspace.imageMagnified +
                    ", slackX " + workspace.imagePanHasSlack("x") +
                    ", drawW " + imageItem.drawWidth +
                    ", viewportW " + imageItem.parent.width +
                    ", drawH " + imageItem.drawHeight +
                    ", viewportH " + imageItem.parent.height +
                    ", zoom " + workspace.imageReview.zoom +
                    ", trueSize " + workspace.trueSize + ")");
                verify(Math.abs(workspace.imageReview.panX - start) > 0.0001,
                    "the arrow must pan the 100 % view (start " + start + ", now " + workspace.imageReview.panX + ")");
            } finally {
                workspace.folderStepRequested.disconnect(onStep);
                workspace.folderBrowseActive = false;
                workspace.folderBrowseText = "";
                workspace.trueSize = false;
            }
        }

        // ---- Crop ratio chips and direct size entry ------------------------------------------

        function test_crop_ratio_and_direct_size_inputs() {
            workspace.imageEdit = imageEditMock;
            verify(workspace.beginImageEdit());
            tryCompare(workspace, "editModeActive", true);
            workspace.cropSelection = {
                "x": 10,
                "y": 8,
                "width": 40,
                "height": 24,
                "fromX": 10,
                "fromY": 8,
                "toX": 50,
                "toY": 32
            };
            const chip169 = findChild(workspace, "imageCropRatioSixteenNine");
            verify(chip169 !== null);
            // Binding-chain guards: the chip rides the floating action bar, whose
            // visibility follows the selection (cropActionBar -> cropOverlay -> box).
            // The mock selection can extend outside the viewport at high scale.
            verify(chip169.visible, "the 16:9 chip must be visible in the crop bar");
            verify(chip169.enabled, "the 16:9 chip must be enabled in the crop bar");
            waitForPolish(chip169);
            mouseClick(chip169, chip169.width / 2, chip169.height / 2, Qt.LeftButton);
            tryVerify(() => workspace.cropRatioLock > 0);
            verify(workspace.cropSelection !== null);
            compare(workspace.cropSelection.width, 40);
            compare(workspace.cropSelection.height, 23, "16:9 reshapes the height from the width");
            // Direct width entry pushes the height through the ratio lock.
            workspace.applyCropSizeFromField("width", 32);
            compare(workspace.cropSelection.width, 32);
            compare(workspace.cropSelection.height, 18);
            // Entries clamp inside the image bounds (64x48, origin x=10).
            workspace.applyCropSizeFromField("width", 60);
            compare(workspace.cropSelection.width, 54);
            // 自由 releases the lock.
            const chipFree = findChild(workspace, "imageCropRatioFree");
            verify(chipFree !== null);
            // The free chip sits at the bar's left end — the end that lands under the
            // bottom-left view-command HUD whenever a clamped bar shares its floor;
            // the product keeps the bar above the HUD band, and the polish wait keeps
            // the Row's own offsets honest before the click.
            waitForPolish(chipFree);
            mouseClick(chipFree, chipFree.width / 2, chipFree.height / 2, Qt.LeftButton);
            tryCompare(workspace, "cropRatioLock", 0);
            const widthField = findChild(workspace, "imageCropWidthField");
            const heightField = findChild(workspace, "imageCropHeightField");
            verify(widthField !== null);
            verify(heightField !== null);
            workspace.applyCropSizeFromField("width", 20);
            compare(workspace.cropSelection.width, 20);
            // The 60 entry clamped to 54 and re-derived height = round(54·9/16) = 30;
            // with the lock released the width entry keeps that unedited height.
            compare(workspace.cropSelection.height, 30, "free ratio keeps the unedited side");
            workspace.finishImageEdit();
            workspace.imageEdit = null;
        }

        // IMG-P2-b: the zoom chords are application-wide, and the image workspace stays resident
        // after its first activation. Gated only on the controller, Ctrl+0 stayed enabled while
        // the video workspace was on screen, so two enabled shortcuts claimed the same chord and
        // a reset could land in a hidden view.
        function test_zoom_chords_are_disabled_while_the_workspace_is_hidden() {
            const shortcuts = findChild(workspace, "imageWorkspaceShortcuts");
            verify(shortcuts !== null, "the workspace must instantiate its chord set");
            function chordFor(sequence) {
                for (let index = 0; index < shortcuts.data.length; ++index) {
                    const entry = shortcuts.data[index];
                    if (!entry)
                        continue;
                    if (entry.sequence === sequence)
                        return entry;
                    const alternatives = entry.sequences;
                    if (alternatives && alternatives.length !== undefined) {
                        for (let alternative = 0; alternative < alternatives.length; ++alternative) {
                            if (alternatives[alternative] === sequence)
                                return entry;
                        }
                    }
                }
                return null;
            }
            const reset = chordFor("Ctrl+0");
            const zoomIn = chordFor("Ctrl+=");
            verify(reset !== null, "Ctrl+0 must be bound");
            verify(zoomIn !== null, "Ctrl+= must be bound");
            try {
                verify(workspace.visible, "precondition: the workspace is on screen");
                verify(reset.enabled, "the visible workspace owns Ctrl+0");
                verify(zoomIn.enabled, "the visible workspace owns Ctrl+=");
                workspace.visible = false;
                verify(!reset.enabled, "a hidden workspace must not keep Ctrl+0 enabled");
                verify(!zoomIn.enabled, "a hidden workspace must not keep Ctrl+= enabled");
            } finally {
                // A failed assertion must not leave the workspace hidden for the next case.
                workspace.visible = true;
            }
            verify(reset.enabled, "returning to the workspace re-enables the chord");
        }

        // DS-01: both crop size fields are TextFields in one row and must obey the same U12
        // keyboard-only focus contract. The height field was left on raw activeFocus, so a
        // pointer click lit the keyboard ring while the width field beside it stayed neutral.
        function test_crop_size_fields_share_the_keyboard_only_ring() {
            armCropActionBar();
            const widthField = findChild(workspace, "imageCropWidthField");
            const heightField = findChild(workspace, "imageCropHeightField");
            verify(widthField !== null && heightField !== null);
            tryCompare(heightField, "visible", true);
            waitForPolish(heightField);

            // Each field is measured from a neutral focus state: leaving a crop field runs its
            // editingFinished, which commits the size and hands focus back to the workspace, so
            // hopping straight from one field to the other would be stolen mid-flight.
            mouseClick(heightField, heightField.width / 2, heightField.height / 2);
            tryVerify(() => heightField.activeFocus, 5000, "the click must focus the height field");
            compare(heightField.background.border.width, 1,
                "a pointer-focused height field must not draw the keyboard ring");
            workspace.forceActiveFocus();
            tryVerify(() => !heightField.activeFocus, 5000, "leaving the field releases focus");
            heightField.forceActiveFocus(Qt.TabFocusReason);
            tryVerify(() => heightField.activeFocus);
            compare(heightField.background.border.width, 2, "keyboard focus lights the height ring");
            verify(Qt.colorEqual(heightField.background.border.color, Theme.focus));

            workspace.forceActiveFocus();
            tryVerify(() => !heightField.activeFocus);
            mouseClick(widthField, widthField.width / 2, widthField.height / 2);
            tryVerify(() => widthField.activeFocus, 5000, "the click must focus the width field");
            compare(widthField.background.border.width, 1,
                "a pointer-focused width field must not draw the keyboard ring");
            workspace.forceActiveFocus();
            tryVerify(() => !widthField.activeFocus);
            widthField.forceActiveFocus(Qt.TabFocusReason);
            tryVerify(() => widthField.activeFocus);
            compare(widthField.background.border.width, 2, "keyboard focus lights the width ring");
            verify(Qt.colorEqual(widthField.background.border.color, Theme.focus));

            workspace.forceActiveFocus();
        }

        // ---- Crop Apply/Cancel: keyboard reachability and accessible naming ------------------
        //
        // IMG-P2-d: the crop mini-bar's Apply/Cancel were Rectangle+MouseArea plates. The
        // pointer and the global Enter/Esc reached their verbs, but the plates were not tab
        // stops and exposed no Accessible role/name, so a keyboard or screen-reader user had
        // no control to reach. Both now carry the RangeChip contract (TransportBar.qml): a
        // tab stop, role/name/press action, Return/Enter/Space activation, and the 2 px
        // Theme.focus ring. The hover MouseArea never takes focus, so `activeFocus` can only
        // arrive through Tab and a pointer click cannot leave a stale ring behind.

        // A saved copy must not overwrite the partner side of the comparison: the workspace
        // declares the committed partner to the edit controller right after the session starts.
        function test_edit_session_protects_the_partner_source_from_save_copy() {
            verify(fixture.openStandardPair());
            const primary = String(imageReview.primaryPath);
            const secondary = String(imageReview.secondaryPath);
            verify(primary.length > 0 && secondary.length > 0, "precondition: both sides are committed");
            imageEditMock.protectedSourcePaths = [];
            workspace.imageEdit = imageEditMock;

            verify(workspace.beginImageEdit());
            tryCompare(workspace, "editModeActive", true);
            const expectedPartner = workspace.editDisplayedSlot() === 3 ? primary : secondary;
            compare(imageEditMock.protectedSourcePaths.length, 1);
            compare(imageEditMock.protectedSourcePaths[0], expectedPartner);

            workspace.finishImageEdit();
            workspace.imageEdit = null;
        }

        function armCropActionBar() {
            verify(fixture.openStandardPair());
            workspace.imageEdit = imageEditMock;
            imageEditMock.cropCalls = 0;
            imageEditMock.lastCropRect = null;
            verify(workspace.beginImageEdit());
            tryCompare(workspace, "editModeActive", true);
            workspace.editTool = "crop";
            armCropSelection();
        }

        // The bar hides with the selection, so every activation re-arms the same 40x24
        // rectangle at (10,8) and waits for the floating row to lay itself out again.
        function armCropSelection() {
            workspace.cropSelection = {
                "x": 10,
                "y": 8,
                "width": 40,
                "height": 24,
                "fromX": 10,
                "fromY": 8,
                "toX": 50,
                "toY": 32
            };
            const bar = findChild(workspace, "imageCropActionBar-2");
            verify(bar !== null);
            tryCompare(bar, "visible", true);
            waitForPolish(bar);
        }

        function test_crop_toolbar_fits_its_controls_when_the_canvas_narrows() {
            armCropActionBar();
            const pane = findChild(workspace, "primaryViewport");
            const bar = findChild(pane, "imageCropActionBar-2");
            const selector = findChild(bar, "imageCropRatioSelector");
            const free = findChild(bar, "imageCropRatioFree");
            const sixteenNine = findChild(bar, "imageCropRatioSixteenNine");
            const widthField = findChild(bar, "imageCropWidthField");
            const heightField = findChild(bar, "imageCropHeightField");
            const cancel = findChild(bar, "imageCropCancelButton-2");
            const apply = findChild(bar, "imageCropApplyButton-2");
            const editRow = findChild(workspace, "imageEditRow");
            const editPlate = findChild(workspace, "imageCommandPanel");
            const compareButton = findChild(workspace, "imageEditCompareButton");
            const bounds = (item, parent) => item.mapToItem(parent, Qt.rect(0, 0, item.width, item.height));
            const verifyBar = (rightInset, items) => {
                waitForPolish(workspace.Window.window);
                const plate = bounds(bar, pane);
                verify(plate.left >= 8 && plate.right <= pane.width - rightInset - 7.5, "crop plate crosses the canvas side");
                verify(plate.top >= 8 && plate.bottom <= pane.height - 7.5, "crop plate crosses the canvas floor");
                for (const item of items) {
                    verify(item.visible, item.objectName);
                    const rect = bounds(item, bar);
                    verify(rect.left >= 7.5 && rect.right <= bar.width - 7.5, item.objectName + " crosses the plate sides");
                    verify(rect.top >= 3.5 && rect.bottom <= bar.height - 3.5, item.objectName + " crosses the plate height");
                }
            };
            try {
                verifyBar(0, [free, sixteenNine, widthField, heightField, cancel, apply]);
                verify(!selector.visible);
                compare(free.width, sixteenNine.width);
                verify(free.width < 80 && free.height >= Theme.hitAreaMinimum);
                verify(!free.contentItem.truncated && !sixteenNine.contentItem.truncated,
                    "ratio labels must fit with the actual localized font");

                root.width = 780;
                workspace.imagePanelDrawerOpen = true;
                tryVerify(() => !workspace.imagePanelDocked && selector.visible);
                verifyBar(workspace.imagePanelWidthClamped, [selector, widthField, heightField, cancel, apply]);
                workspace.imagePanelDrawerOpen = false;

                root.width = 410;
                tryVerify(() => selector.visible && bar.height >= 2 * Theme.hitAreaMinimum + 2 * Theme.spaceMicro);
                verifyBar(0, [selector, widthField, heightField, cancel, apply]);
                verify(!sixteenNine.visible);
                compare(selector.currentText, "自由");
                mouseClick(selector, selector.width / 2, selector.height / 2);
                tryVerify(() => selector.popup.visible);
                keyClick(Qt.Key_Down);
                keyClick(Qt.Key_Return);
                tryCompare(workspace, "cropRatioLock", 1);
                compare(workspace.cropSelection.width, 40);
                compare(workspace.cropSelection.height, 40);
                compare(selector.currentText, "1:1");

                // The edit Flow is also on two lines at this width and has its own plate.
                verify(compareButton.y > 0);
                for (const item of editRow.children) {
                    if (item.visible && item.width > 0 && item.height > 0)
                        verify(bounds(item, editPlate).bottom <= editPlate.height - 3.5, item.objectName + " crosses the edit plate");
                }

                apply.forceActiveFocus(Qt.TabFocusReason);
                const ring = findChild(apply, "imageCropApplyFocusRing-2");
                verify(ring.visible);
                const focus = bounds(ring, bar);
                verify(focus.left >= 0 && focus.right <= bar.width && focus.top >= 0 && focus.bottom <= bar.height);
                mouseClick(cancel, cancel.width / 2, cancel.height / 2);
                tryCompare(workspace, "cropSelection", null);
            } finally {
                workspace.imagePanelDrawerOpen = false;
                workspace.finishImageEdit();
                root.width = 960;
            }
        }

        function test_crop_apply_button_keys_commit_like_a_click() {
            armCropActionBar();
            const apply = findChild(workspace, "imageCropApplyButton-2");
            const cancel = findChild(workspace, "imageCropCancelButton-2");
            verify(apply !== null && cancel !== null);
            tryCompare(apply, "visible", true);
            waitForPolish(apply);

            // The assertion that bites before the fix: a focused Apply plate must commit the
            // armed rectangle on Space. Without its own Keys handler the key fell through to
            // the workspace root, whose Space verb is gated off while editing, so nothing
            // happened at all.
            apply.forceActiveFocus(Qt.TabFocusReason);
            tryVerify(() => apply.activeFocus, 5000, "Apply must be able to hold focus");
            keyClick(Qt.Key_Space);
            tryVerify(() => imageEditMock.cropCalls === 1, 5000,
                "Space on the focused Apply plate must commit the crop");
            compare(imageEditMock.lastCropRect.x, 10);
            compare(imageEditMock.lastCropRect.y, 8);
            compare(imageEditMock.lastCropRect.width, 40);
            compare(imageEditMock.lastCropRect.height, 24);
            tryCompare(workspace, "cropSelection", null);
            // The activation hands the keyboard back, so the ring cannot linger.
            tryVerify(() => workspace.activeFocus, 5000, "activation must restore workspace focus");

            // The pointer is the equivalence baseline: same rectangle, same commit, same
            // cleared selection.
            const ring = findChild(workspace, "imageCropApplyFocusRing-2");
            verify(ring !== null, "Apply must own a focus ring");
            verify(!ring.visible, "an unfocused plate draws no ring");
            armCropSelection();
            waitForPolish(apply);
            mouseClick(apply, apply.width / 2, apply.height / 2);
            tryVerify(() => imageEditMock.cropCalls === 2, 5000,
                "the click baseline must commit the same crop");
            compare(imageEditMock.lastCropRect.width, 40);
            compare(imageEditMock.lastCropRect.height, 24);
            tryCompare(workspace, "cropSelection", null);
            verify(!ring.visible, "a pointer click must not leave a keyboard ring");

            // A tab stop that the assistive layer can name.
            verify(apply.activeFocusOnTab, "Apply must be a tab stop");
            compare(apply.Accessible.role, Accessible.Button);
            compare(String(apply.Accessible.name), "应用裁剪");

            // 2 px Theme.focus ring, lit by keyboard focus alone.
            armCropSelection();
            apply.forceActiveFocus(Qt.TabFocusReason);
            tryVerify(() => apply.activeFocus);
            tryVerify(() => ring.visible, 5000, "keyboard focus lights the ring");
            compare(ring.border.width, 2);
            verify(Qt.colorEqual(ring.border.color, Theme.focus));

            // Return is a second activation path, not only Space.
            armCropSelection();
            apply.forceActiveFocus(Qt.TabFocusReason);
            keyClick(Qt.Key_Return);
            tryVerify(() => imageEditMock.cropCalls === 3, 5000,
                "Return must commit the crop too");

            // Tab arrival proves the plate really is in the focus chain, not only flagged.
            armCropSelection();
            cancel.forceActiveFocus(Qt.TabFocusReason);
            tryCompare(cancel, "activeFocus", true);
            keyClick(Qt.Key_Tab);
            tryVerify(() => apply.activeFocus, 5000, "Tab from Cancel must reach Apply");

            workspace.finishImageEdit();
            workspace.imageEdit = null;
        }

        function test_crop_cancel_button_keys_drop_the_selection_like_a_click() {
            armCropActionBar();
            const cancel = findChild(workspace, "imageCropCancelButton-2");
            verify(cancel !== null);
            tryCompare(cancel, "visible", true);
            waitForPolish(cancel);

            // The assertion that bites before the fix: Return on the focused Cancel plate
            // must cancel. Without its own Keys handler the key reached the workspace root's
            // Enter branch, which applies the crop - the opposite verb.
            cancel.forceActiveFocus(Qt.TabFocusReason);
            tryVerify(() => cancel.activeFocus, 5000, "Cancel must be able to hold focus");
            keyClick(Qt.Key_Return);
            tryCompare(workspace, "cropSelection", null);
            compare(imageEditMock.cropCalls, 0,
                "Cancel must never commit the crop");
            tryVerify(() => workspace.activeFocus, 5000, "activation must restore workspace focus");

            // The pointer is the equivalence baseline: same cleared selection, no commit.
            const ring = findChild(workspace, "imageCropCancelFocusRing-2");
            verify(ring !== null, "Cancel must own a focus ring");
            verify(!ring.visible, "an unfocused plate draws no ring");
            armCropSelection();
            waitForPolish(cancel);
            mouseClick(cancel, cancel.width / 2, cancel.height / 2);
            tryCompare(workspace, "cropSelection", null);
            compare(imageEditMock.cropCalls, 0, "a click cancels without committing");
            verify(!ring.visible, "a pointer click must not leave a keyboard ring");

            // A tab stop that the assistive layer can name.
            verify(cancel.activeFocusOnTab, "Cancel must be a tab stop");
            compare(cancel.Accessible.role, Accessible.Button);
            compare(String(cancel.Accessible.name), "取消");

            // Space is a second activation path and must not fall through to Apply's verb.
            armCropSelection();
            cancel.forceActiveFocus(Qt.TabFocusReason);
            tryVerify(() => cancel.activeFocus);
            tryVerify(() => ring.visible, 5000, "keyboard focus lights the ring");
            compare(ring.border.width, 2);
            verify(Qt.colorEqual(ring.border.color, Theme.focus));
            keyClick(Qt.Key_Space);
            tryCompare(workspace, "cropSelection", null);
            compare(imageEditMock.cropCalls, 0, "Space on Cancel must never commit the crop");

            workspace.finishImageEdit();
            workspace.imageEdit = null;
        }

        // ---- Fade snap points -------------------------------------------------------------------

        function test_fade_snap_points_park_the_blend() {
            imageReview.compareMode = 7;
            const snap0 = findChild(workspace, "imageFadeSnap0");
            const snap50 = findChild(workspace, "imageFadeSnap50");
            const snap100 = findChild(workspace, "imageFadeSnap100");
            verify(snap0 !== null && snap50 !== null && snap100 !== null);
            tryCompare(snap50, "visible", true);
            mouseClick(snap50, snap50.width / 2, snap50.height / 2, Qt.LeftButton);
            tryCompare(imageReview, "fadePosition", 0.5);
            mouseClick(snap0, snap0.width / 2, snap0.height / 2, Qt.LeftButton);
            tryCompare(imageReview, "fadePosition", 0);
            mouseClick(snap100, snap100.width / 2, snap100.height / 2, Qt.LeftButton);
            tryCompare(imageReview, "fadePosition", 1);
            imageReview.compareMode = 0;
        }

        // Fade (淡化) had no keyboard path at all: the snap chips were bare pointer plates and
        // the slider was outside the Tab chain, so a keyboard user could select the mode but
        // never adjust the blend. The band now carries the same focus contract as the wipe
        // handle: tab stops, Space/Enter activation, accessible roles, a keyboard-only ring.
        function test_fade_controls_are_keyboard_reachable_and_adjust_the_blend() {
            imageReview.compareMode = 7;
            const slider = findChild(workspace, "imageFadeSlider");
            const snap0 = findChild(workspace, "imageFadeSnap0");
            const snap50 = findChild(workspace, "imageFadeSnap50");
            const snap100 = findChild(workspace, "imageFadeSnap100");
            verify(slider !== null && snap0 !== null && snap50 !== null && snap100 !== null);
            tryCompare(slider, "visible", true);
            waitForPolish(slider);

            verify(slider.activeFocusOnTab, "the blend slider must be a Tab stop");
            compare(slider.Accessible.role, Accessible.Slider);
            verify(String(slider.Accessible.name).length > 0, "the slider must have a name");
            verify(snap0.activeFocusOnTab && snap50.activeFocusOnTab && snap100.activeFocusOnTab,
                "every snap point must be a Tab stop");
            compare(snap0.Accessible.role, Accessible.Button);
            verify(String(snap100.Accessible.name).length > 0, "the snap chip must have a name");

            // Keyboard on the slider: one arrow step is the same 5 % the wheel uses.
            imageReview.fadePosition = 0.5;
            slider.forceActiveFocus(Qt.TabFocusReason);
            tryVerify(() => slider.activeFocus);
            keyClick(Qt.Key_Right);
            tryVerify(() => Math.abs(imageReview.fadePosition - 0.55) < 0.001, 5000,
                "the arrow key must move the blend by 5 % (now " + imageReview.fadePosition + ")");

            // Snap chips activate from the keyboard and light the keyboard-only ring.
            snap0.forceActiveFocus(Qt.TabFocusReason);
            tryVerify(() => snap0.activeFocus);
            compare(snap0.border.width, 2, "keyboard focus lights the snap chip ring");
            verify(Qt.colorEqual(snap0.border.color, Theme.focus));
            keyClick(Qt.Key_Space);
            compare(imageReview.fadePosition, 0, "Space parks the blend on A");
            snap100.forceActiveFocus(Qt.TabFocusReason);
            keyClick(Qt.Key_Return);
            compare(imageReview.fadePosition, 1, "Return parks the blend on B");
            snap50.forceActiveFocus(Qt.TabFocusReason);
            keyClick(Qt.Key_Enter);
            compare(imageReview.fadePosition, 0.5, "keypad Enter parks the blend at 50 %");

            // The chips draw their ring only for the keyboard.
            workspace.forceActiveFocus();
            tryVerify(() => !snap50.activeFocus);
            compare(snap50.border.width, 1, "an unfocused chip keeps the neutral border");
            imageReview.compareMode = 0;
        }

        // The folder-pair sidebar was pointer-only: rows had no focus target, no Enter path
        // and no accessible identity, so a folder walk could not be completed from the
        // keyboard. The list is now a Tab stop with its own cursor, Enter/Space activation
        // and per-row ListItem roles.
        function test_folder_pair_sidebar_is_keyboard_reachable_and_opens_rows() {
            verify(fixture.loadPairFolders());
            pairSidebarTest.visible = true;
            // finally: a failed assertion must not leave the sidebar covering the stage, or
            // every later pointer case in this suite would click the sidebar instead.
            try {
                const list = findChild(pairSidebarTest, "folderPairList");
                verify(list !== null);
                tryCompare(list, "count", 4);
                compare(list.activeFocusOnTab, true, "the pair list must be a Tab stop");
                compare(list.Accessible.role, Accessible.List);
                let selected = 0;
                pairSidebarTest.pairSelected.connect(() => selected++);

                list.forceActiveFocus(Qt.TabFocusReason);
                tryVerify(() => list.activeFocus);
                compare(pairSidebarTest.navigationRow, 0, "focus starts the cursor on the first row");

                tryVerify(() => findChild(pairSidebarTest, "folderPairRowFocus-0") !== null, 5000,
                    "the list must materialize its row delegates");
                const ring0 = findChild(pairSidebarTest, "folderPairRowFocus-0");
                const ring1 = findChild(pairSidebarTest, "folderPairRowFocus-1");
                verify(ring0 !== null && ring1 !== null);
                tryVerify(() => ring0.border.width === 2, 5000, "the cursor ring lights row 0");

                keyClick(Qt.Key_Down);
                compare(pairSidebarTest.navigationRow, 1);
                tryVerify(() => ring1.border.width === 2 && ring0.border.width === 0, 5000,
                    "the ring follows the cursor");
                keyClick(Qt.Key_End);
                compare(pairSidebarTest.navigationRow, 3);
                keyClick(Qt.Key_Home);
                compare(pairSidebarTest.navigationRow, 0);

                // Return opens a complete row through the model's committed-selection protocol.
                keyClick(Qt.Key_Return);
                compare(fixture.lastOpenedPair(), 0);
                tryCompare(pairSidebarTest, "currentRow", 0);
                compare(selected, 1);

                // A one-sided row opens the side that exists (async protocol, then terminal).
                keyClick(Qt.Key_End);
                compare(pairSidebarTest.navigationRow, 3);
                keyClick(Qt.Key_Space);
                compare(fixture.lastSingleSideRow(), 3);
                compare(fixture.pairModel.pendingPair, 3);
                compare(selected, 2);
                fixture.finishSingleSideOpen();
                tryCompare(pairSidebarTest, "currentRow", 3);

                // Escape clears the cursor without touching the committed selection.
                keyClick(Qt.Key_Escape);
                compare(pairSidebarTest.navigationRow, -1);
                compare(pairSidebarTest.currentRow, 3);

                // The delegate carries the accessible row identity the list role promises.
                const row3 = findChild(pairSidebarTest, "folderPairRow-3");
                verify(row3 !== null);
                compare(row3.Accessible.role, Accessible.ListItem);
                verify(String(row3.Accessible.name).length > 0);
                compare(row3.Accessible.selected, true);
            } finally {
                pairSidebarTest.visible = false;
                fixture.clearPairModel();
            }
        }

        // ---- Gain: inline chips on a wide strip, dropdown fallback below ------------------------

        function test_gain_chips_write_gain_and_narrow_uses_dropdown() {
            imageReview.compareMode = 2;
            const dropdown = findChild(workspace, "imageDiffGainButton");
            verify(dropdown !== null);
            tryCompare(dropdown, "visible", true);
            const chipRow = findChild(workspace, "imageDiffGainChipRow");
            verify(chipRow !== null);
            compare(chipRow.visible, false, "960px uses the dropdown fallback");
            root.width = 1280;
            tryCompare(chipRow, "visible", true);
            // The chip row only joins the Flow's layout once it becomes visible. The
            // placement probe below is the effective guard — it drives the event loop
            // until the Flow has given the row a real slot, where earlier-declared
            // siblings no longer overlap it and eat the click; the polish wait
            // documents the same intent through the real TestCase API.
            waitForPolish(chipRow);
            tryVerify(() => chipRow.x > 0, 5000, "the gain chip row must be placed by the Flow");
            const chip8 = findChild(workspace, "imageDiffGainChip8");
            verify(chip8 !== null);
            mouseClick(chip8, chip8.width / 2, chip8.height / 2, Qt.LeftButton);
            tryCompare(imageReview, "diffGain", 8);
            root.width = 960;
            tryCompare(chipRow, "visible", false);
            imageReview.compareMode = 0;
        }

        // ---- View-command bar under the canvas ----------------------------------------------------

        function test_hud_holds_fit_truesize_and_reset() {
            const hud = findChild(workspace, "imageViewCommandHud");
            verify(hud !== null);
            tryCompare(hud, "visible", true);
            const fit = findChild(workspace, "imageFitButton");
            const trueSize = findChild(workspace, "imageTrueSizeButton");
            const reset = findChild(workspace, "imageResetViewButton");
            verify(fit !== null && trueSize !== null && reset !== null);
            verify(fit.visible && trueSize.visible && reset.visible);
            workspace.trueSize = true;
            imageReview.setZoom(3);
            compare(trueSize.checked, false, "a custom zoom is no longer the 100% preset");
            mouseClick(fit, fit.width / 2, fit.height / 2, Qt.LeftButton);
            tryCompare(workspace, "trueSize", false);
            compare(imageReview.zoom, 1);
            compare(fit.checked, true);
            imageReview.setZoom(2);
            compare(fit.checked, false, "zooming from fit no longer shows the full fitted picture");
            verify(findChild(workspace, "imageZoomReadout").text.includes("适配基准"));
            mouseClick(trueSize, trueSize.width / 2, trueSize.height / 2, Qt.LeftButton);
            tryCompare(workspace, "trueSize", true);
            compare(trueSize.checked, true);
            mouseClick(reset, reset.width / 2, reset.height / 2, Qt.LeftButton);
            tryCompare(workspace, "trueSize", false);
            // A HUD click hands the keyboard back to the workspace root (Space keeps
            // working). The hand-back rides Qt.callLater, so it lands one event-loop
            // pass after the click — tryVerify still fails if it never arrives.
            tryVerify(() => workspace.activeFocus, 5000, "HUD buttons must hand focus back to the workspace");
        }

        // ---- In-canvas A/B badge: indicator plus its own switch --------------------------------
        //
        // The badge is the compact current-source indicator that replaced the standalone
        // "切至 A / 切至 B" toolbar button. It must name the side on screen and let the
        // user reach the other one with a real click, so the flicker stays observable
        // without a second permanent button.

        function test_in_canvas_ab_badge_indicates_and_switches() {
            imageReview.compareMode = 0;
            workspace.singleViewShowSecondary = false;
            const badge = findChild(workspace, "imageInPlaceBadge");
            const selectA = findChild(workspace, "imageInPlaceSelectA");
            const selectB = findChild(workspace, "imageInPlaceSelectB");
            verify(badge !== null && selectA !== null && selectB !== null);
            tryCompare(badge, "visible", true);
            // Both segments carry a real hit area (an implicitWidth alone does not), and
            // the plate never runs past its host so it cannot overlap a sibling badge.
            verify(selectA.width > 0 && selectB.width > 0, "both badge segments need a hit area");
            verify(badge.x + badge.width <= badge.parent.width + 0.5,
                   "the badge plate must stay inside its host");

            // Clicking the B segment selects B; clicking the A segment returns to A.
            mouseClick(selectB, selectB.width / 2, selectB.height / 2, Qt.LeftButton);
            tryCompare(workspace, "singleViewShowSecondary", true);
            mouseClick(selectA, selectA.width / 2, selectA.height / 2, Qt.LeftButton);
            tryCompare(workspace, "singleViewShowSecondary", false);

            // The removed duplicate must not come back: no toolbar button may still
            // offer the A/B switch that the chips, Space/T and this badge already cover.
            verify(findChild(workspace, "imageToggleSourceButton") === null,
                   "the standalone 切至 A / 切至 B button must stay removed");

            // While peeking (a difference or fade view suppressed by a held key) the badge
            // hides, so the user is never told "you are on A" while the canvas shows the
            // peeked original.
            const peekBadge = findChild(workspace, "imagePeekBadge");
            verify(peekBadge !== null);
            imageReview.compareMode = 2;
            tryCompare(badge, "visible", false);
            workspace.beginPeek(false);
            tryCompare(peekBadge, "visible", true);
            workspace.endPeek();
            tryCompare(peekBadge, "visible", false);
            compare(imageReview.compareMode, 2, "releasing restores the difference mode");
            imageReview.compareMode = 0;
        }

        // ---- Numeric format selector ---------------------------------------------------------
        //
        // One compact selector for the whole readout family. It only changes what is printed
        // and copied: the image, a sampling value, the difference field and every statistic
        // stay as they were, and Hex stays hexadecimal in both forms.

        function test_numeric_format_selector_switches_only_the_printed_text() {
            const button = findChild(workspace, "imageNumericFormatButton");
            verify(button !== null);
            tryCompare(button, "visible", true);
            verify(button.text.indexOf("整数码值") >= 0, "the integer form is the default");

            workspace.setNumericFormat(0);
            compare(workspace.channelText(12), "12");
            compare(imageReview.hexText(12, 34, 56, 200), "#0C2238C8");

            workspace.setNumericFormat(1);
            tryCompare(imageReview, "numericFormat", 1);
            const pairReadout = findChild(workspace, "imagePairPixelReadout");
            verify(!pairReadout.deltaExceeds(1));
            verify(pairReadout.deltaExceeds(2));
            tryCompare(button, "text", "数值：归一化浮点 ▾");
            // 8-bit display buffer: channel / 255, six decimals.
            compare(workspace.channelText(12), "0.047059");
            compare(workspace.channelText(255), "1.000000");
            compare(imageReview.rgbText(12, 34, 56),
                    "rgb(0.047059, 0.133333, 0.219608)");
            // Hex stays hexadecimal: the switch never changes what it means.
            compare(imageReview.hexText(12, 34, 56, 200), "#0C2238C8");
            // A signed delta keeps its sign, and a zero delta never reads "-0.000000".
            compare(workspace.fmtSigned(12, 34), "+0.086275");
            compare(workspace.fmtSigned(34, 12), "-0.086275");
            compare(workspace.fmtSigned(12, 12), "0.000000");

            workspace.setNumericFormat(0);
            tryCompare(imageReview, "numericFormat", 0);
            compare(workspace.channelText(12), "12");
            compare(workspace.fmtSigned(12, 34), "+22");
        }

        // ---- Probe colour copy -----------------------------------------------------------------
        //
        // The pointer leaves the pixel long before the user reaches the button, so the sample
        // that gets copied is the last valid one of the current material generation. It is not
        // re-sampled at click time and it is not the screen colour under the button.

        function test_canvas_probe_copies_the_clicked_gradient_pixel() {
            verify(imageReview.openPrimary(Qt.resolvedUrl("../../../fixtures/images/formats/png_rgb8_16x16.png")));
            const image = findChild(workspace, "imageViewport-2");
            const canvas = findChild(workspace, "imageCanvasMouseArea-2");
            const menu = findChild(workspace, "imageProbeCopyMenu");
            const hex = findChild(workspace, "imageCopyHexAction");
            const label = findChild(workspace, "imageCopyColorSample");
            verify(menu && hex && canvas && image && label);
            tryCompare(image, "status", Image.Ready);
            const x = image.x + image.width * 4.5 / 16;
            const y = image.y + image.height * 5.5 / 16;
            const otherY = image.y + image.height * 11.5 / 16;
            mouseMove(canvas, x, otherY);
            tryVerify(() => workspace.probeSample.y === 11);
            compare(imageReview.probeColorText(2), "#61CFFFFF");
            // Establish that the successful path really writes to the system clipboard.
            let writable = false;
            for (let attempt = 0; attempt < 5 && !writable; ++attempt) {
                writable = fixture.setClipboardText("before-pixel-context-copy");
                if (!writable)
                    wait(20);
            }
            verify(writable, "the real system clipboard must accept the sentinel");
            mouseClick(canvas, x, y, Qt.RightButton);
            tryCompare(menu, "opened", true);
            verify(label.text.indexOf("像素 (4, 5)") >= 0, label.text);
            mouseMove(canvas, x, otherY);
            verify(label.text.indexOf("像素 (4, 5)") >= 0, label.text);
            compare(menu.opened, true, "moving across the canvas must keep the menu open");
            verify(hex.enabled && hex.visible && hex.width > 0 && hex.height > 0);
            for (let i = 0; i < menu.count && menu.currentIndex !== menu.count - 1; ++i)
                keyClick(Qt.Key_Down);
            compare(menu.itemAt(menu.currentIndex), hex);
            keyClick(Qt.Key_Return);
            tryCompare(menu, "opened", false);
            verify(workspace.marqueeNoticeText.indexOf("已复制") >= 0, workspace.marqueeNoticeText);
            compare(fixture.clipboardText(), "#4F6911FF");

            // The empty margin cannot reopen the previous sample.
            mouseClick(canvas, 2, canvas.height / 2, Qt.RightButton);
            compare(menu.visible, false);
            mouseClick(canvas, x, y, Qt.RightButton);
            tryCompare(menu, "opened", true);
            verify(fixture.openStandardPair());
            tryCompare(menu, "visible", false);
        }

        function test_canvas_right_drag_pans_without_opening_the_probe_menu() {
            imageReview.restoreObservationPosition(3, 0.5, 0.5);
            const canvas = findChild(workspace, "imageCanvasMouseArea-2");
            const menu = findChild(workspace, "imageProbeCopyMenu");
            const x = canvas.width / 2;
            const y = canvas.height / 2;
            const panBefore = imageReview.panX;
            mousePress(canvas, x, y, Qt.RightButton);
            mouseMove(canvas, x + 30, y, 20, Qt.RightButton);
            verify(imageReview.panX !== panBefore);
            // Returning to the starting point cannot turn a completed drag into a tap.
            mouseMove(canvas, x, y, 20, Qt.RightButton);
            mouseRelease(canvas, x, y, Qt.RightButton);
            compare(menu.visible, false);
        }

        function test_stationary_overlay_probe_tracks_the_picture_data() {
            return [{tag: "wipe", mode: 5}, {tag: "fade", mode: 7}];
        }

        function test_stationary_overlay_probe_tracks_the_picture(data) {
            verify(fixture.openPair(16, 16, [0, 0, 0, 255], 16, 16, [122, 128, 140, 255]));
            verify(imageReview.openPrimary(Qt.resolvedUrl("../../../fixtures/images/formats/png_rgb8_16x16.png")));
            imageReview.compareMode = data.mode;
            imageReview.wipePosition = 0.2;
            const wipe = data.mode === 5;
            const stage = findChild(workspace, wipe ? "wipeOverlay" : "fadeOverlay");
            const image = findChild(stage, wipe ? "wipePrimaryImage" : "fadePrimaryImage");
            tryCompare(image, "status", Image.Ready);
            const x = Math.round(image.x + image.width * 10.5 / 16);
            const y = Math.round(image.y + image.height * 5.5 / 16);
            mouseMove(stage, x, y);
            tryVerify(() => workspace.probeSample.side === "A" && workspace.probeSample.y === 5);
            function verifyOriginalAtPointer() {
                const px = Math.floor((x - image.x) * 16 / image.width);
                const py = Math.floor((y - image.y) * 16 / image.height);
                const pixel = imageReview.samplePixelOriginal(2, px, py);
                verify(pixel.valid);
                tryVerify(() => workspace.hoverPoint && workspace.hoverPoint.sourceSlot === 2
                                && workspace.hoverPoint.imgX === px && workspace.hoverPoint.imgY === py
                                && workspace.probeSample.side === "A"
                                && workspace.probeSample.x === px && workspace.probeSample.y === py);
                compare(imageReview.probeColorText(0), imageReview.rgbText(pixel.r, pixel.g, pixel.b));
            }
            imageReview.zoomBy(3, 0.5, 0.5);
            verifyOriginalAtPointer();
            const previousY = workspace.probeSample.y;
            imageReview.panBy(0, -0.5);
            verifyOriginalAtPointer();
            verify(workspace.probeSample.y !== previousY);
            if (wipe) {
                // The visible source changes without another mouse event.
                imageReview.wipePosition = 0.9;
                tryVerify(() => workspace.hoverPoint && workspace.hoverPoint.sourceSlot === 3
                                && workspace.probeSample.side === "B");
                compare(imageReview.probeColorText(2), "#7A808CFF");
            }
        }

        function test_overlay_probe_uses_the_visible_original() {
            const menu = findChild(workspace, "imageProbeCopyMenu");
            for (const mode of [5, 7]) {
                imageReview.compareMode = mode;
                const stage = findChild(workspace, mode === 5 ? "wipeOverlay" : "fadeOverlay");
                const image = findChild(stage, mode === 5 ? "wipePrimaryImage" : "fadePrimaryImage");
                tryCompare(image, "status", Image.Ready);
                for (const orientation of mode === 5 ? [0, 1] : [0]) {
                    imageReview.wipeOrientation = orientation;
                    for (const fraction of [0.25, 0.75]) {
                        const x = image.x + image.width * fraction;
                        const y = image.y + image.height * (1 - fraction);
                        mouseClick(stage, x, y, Qt.RightButton);
                        tryCompare(menu, "opened", true);
                        const isB = mode === 5 && (orientation === 0 ? fraction < 0.5 : fraction > 0.5);
                        compare(workspace.probeSample.side, isB ? "B" : "A");
                        menu.close();
                        tryCompare(menu, "visible", false);
                    }
                }
            }
        }

        function test_fade_endpoint_probes_and_grids_follow_the_visible_original() {
            verify(fixture.openPair(32, 32, [120, 130, 140, 255], 16, 48, [122, 128, 140, 64]));
            imageReview.compareMode = 7;
            workspace.pixelGridEnabled = true;
            workspace.crosshairVerbose = true;
            imageReview.zoomBy(3, 0.5, 0.5);
            const stage = findChild(workspace, "fadeOverlay");
            const a = findChild(stage, "fadePrimaryImage");
            const b = findChild(stage, "fadeSecondaryImage");
            const grid = findChild(stage, "imagePixelGrid-fade");
            const card = findChild(stage, "imageCrosshairCoordinateText-fade");
            const ratio = findChild(workspace, "imageFadeRatioText");
            const snapA = findChild(workspace, "imageFadeSnap0");
            const snapB = findChild(workspace, "imageFadeSnap100");
            tryCompare(a, "status", Image.Ready);
            tryCompare(b, "status", Image.Ready);
            const x = Math.round(stage.width * 0.48);
            const y = Math.round(stage.height * 0.37);
            mouseMove(stage, x, y);
            const states = [[0, "A 100% / B 0%"], [0.001, "A >99% / B <1%"], [0.5, "A 50% / B 50%"],
                            [0.999, "A <1% / B >99%"], [1, "A 0% / B 100%"], [0.5, "A 50% / B 50%"], [1, "A 0% / B 100%"]];
            for (const [amount, caption] of states) {
                imageReview.fadePosition = amount;
                const side = amount === 1 ? "B" : "A";
                const image = amount === 1 ? b : a;
                // A pending layout can move the image after the pointer event. Match
                // its sample against the rectangle actually drawn when the result arrives.
                const pixelX = () => Math.floor((x - image.x) * image.sourceSize.width / image.width);
                const pixelY = () => Math.floor((y - image.y) * image.sourceSize.height / image.height);
                tryVerify(() => workspace.probeSample.side === side && workspace.probeSample.x === pixelX()
                                && workspace.probeSample.y === pixelY(), 1000, "stationary probe at fade " + amount);
                verify(card.text.includes(side + " 原图") && card.text.includes("(" + pixelX() + ", " + pixelY() + ")"), card.text);
                verify(ratio.text.endsWith(caption), ratio.text);
                compare(Qt.colorEqual(snapA.color, Theme.controlChecked), amount === 0);
                compare(Qt.colorEqual(snapB.color, Theme.controlChecked), amount === 1);
                verify(grid.active);
                fuzzyCompare(grid.stepX, image.width / image.sourceSize.width, 0.001);
                fuzzyCompare(grid.stepY, image.height / image.sourceSize.height, 0.001);
            }
            // A new tap at B also captures B's original alpha and coordinate.
            const tapY = Math.round(stage.height * 0.76);
            mouseClick(stage, x, tapY, Qt.RightButton);
            const menu = findChild(workspace, "imageProbeCopyMenu");
            tryCompare(menu, "opened", true);
            compare(workspace.probeSample.side, "B");
            compare(workspace.probeSample.y, Math.floor((tapY - b.y) * b.sourceSize.height / b.height));
            compare(imageReview.probeColorText(2), "#7A808C40");
            menu.close();
            tryCompare(menu, "visible", false);
            imageReview.fadePosition = 0.5;
            imageReview.fadePosition = 1 - 1e-13;
            verify(imageReview.fadePosition < 1);
            mouseClick(snapB, snapB.width / 2, snapB.height / 2);
            verify(imageReview.fadePosition === 1, "the snap must reach the exact B endpoint");
        }

        function test_copy_colour_button_names_the_frozen_sample_and_its_side() {
            // Establish a hover so a real sample is frozen, then move the pointer away.
            const canvas = hoverImageAt(0.5);
            verify(canvas !== null);
            const button = findChild(workspace, "imageCopyColorButton");
            verify(button !== null);
            mouseMove(button, button.width / 2, button.height / 2);
            tryCompare(workspace, "hoverPoint", null);
            verify(workspace.readoutPairSample !== null);
            compare(workspace.readoutPairSample.a.r, 120);
            const rgb = findChild(workspace, "imageCopyRgbAction");
            const rgba = findChild(workspace, "imageCopyRgbaAction");
            const hex = findChild(workspace, "imageCopyHexAction");
            const label = findChild(workspace, "imageCopyColorSample");
            verify(rgb !== null && rgba !== null && hex !== null && label !== null);
            // The sample survived the pointer leaving the pixel.
            tryCompare(button, "enabled", true);
            verify(label.text.indexOf("A 原图") >= 0, "the menu names the side it will copy");
            verify(label.text.indexOf("像素 (") >= 0, "the menu names the coordinate");
            verify(label.text.indexOf("rgb(") >= 0, "the menu names the value");

            // Each format is offered through the menu instead of a row of permanent buttons,
            // and the payload is the frozen sample, not a fresh guess.
            compare(imageReview.probeColorText(0), "rgb(120, 130, 140)");
            compare(imageReview.probeColorText(1), "rgba(120, 130, 140, 255)");
            compare(imageReview.probeColorText(2), "#78828CFF");

            // The normalized form is offered as its own labelled entry, never silently
            // mixed with the integer one.
            workspace.setNumericFormat(1);
            compare(imageReview.probeColorText(0), "rgb(0.470588, 0.509804, 0.549020)");
            const red = findChild(workspace, "imagePairColAR");
            compare(red.text.trim(), "0.470588");
            compare(imageReview.probeColorText(2), "#78828CFF");
            workspace.setNumericFormat(0);

            // The real adapter writes through the system clipboard and verifies the write.
            // The success path is a mandatory acceptance condition. First confirm the session
            // has a usable clipboard by writing a distinct sentinel DIRECTLY to the clipboard
            // (retried against transient OLE contention, and independent of the copy
            // controller); a clipboard that cannot be written at all skips this case - never
            // counted as a pass. Then drive the real menu action and require the success notice
            // plus the exact payload on the clipboard: a copy that only ever reports failure
            // fails here instead of passing on a failure branch.
            var sentinelWritten = false;
            for (var gi = 0; gi < 5 && !sentinelWritten; ++gi) {
                sentinelWritten = fixture.setClipboardText("DVS-CLIPBOARD-SENTINEL-should-be-overwritten");
                if (!sentinelWritten)
                    wait(20);
            }
            if (!sentinelWritten)
                skip("no usable clipboard in this session: the copy success path cannot be exercised here");
            var copyOk = false;
            for (var ci = 0; ci < 5 && !copyOk; ++ci) {
                mouseClick(button, button.width / 2, button.height / 2);
                tryCompare(rgb.parent, "visible", true);
                rgb.triggered();
                wait(30);
                copyOk = workspace.marqueeNoticeText.indexOf("已复制") >= 0;
            }
            verify(copyOk,
                   "a verified copy must report success, not a silent failure: "
                   + workspace.marqueeNoticeText);
            compare(fixture.clipboardText(), "rgb(120, 130, 140)");
        }

        // ---- Probe colour copy: the failure path -------------------------------------------
        //
        // The controllable failure boundary at the UI: with no frozen sample the copy action
        // explains itself, returns false, and keeps the button disabled - it never writes and
        // never reports a silent success.

        function test_copy_reports_failure_and_returns_false_without_a_sample() {
            const canvas = hoverImageAt(0.5);
            verify(canvas !== null);
            const button = findChild(workspace, "imageCopyColorButton");
            const label = findChild(workspace, "imageCopyColorSample");
            verify(button !== null && label !== null);
            tryCompare(button, "enabled", true);

            // Park the pointer off the pixel so the frozen sample is the last valid one and a
            // live hover cannot re-populate it after it is cleared.
            mouseMove(button, button.width / 2, button.height / 2);
            tryCompare(workspace, "hoverPoint", null);

            // Drop the sample: the copy is disabled and the menu says why.
            imageReview.clearFrozenProbeSample();
            tryCompare(button, "enabled", false);
            verify(label.text.indexOf("无有效样本") >= 0, "the menu explains the disabled state");

            // Driving the action anyway must report the failure and return false.
            const copied = workspace.copyProbeColor(0);
            verify(copied === false, "a copy with no sample must return false");
            verify(workspace.marqueeNoticeText.indexOf("没有可复制的颜色样本") >= 0,
                   "the copy must explain the missing sample: " + workspace.marqueeNoticeText);
        }

        // ---- Alpha threshold observation filter -------------------------------------------------
        //
        // Default off; "off" and "on with T = 0" are different states. Strict greater-than:
        // A=20/T=25 and A=25/T=25 are hidden, A=26/T=25 passes.

        function test_alpha_filter_toggle_threshold_and_badge() {
            const toggle = findChild(workspace, "imageAlphaFilterButton");
            const row = findChild(workspace, "imageAlphaFilterRow");
            const spin = findChild(workspace, "imageAlphaFilterSpin");
            const reset = findChild(workspace, "imageAlphaFilterResetButton");
            const badge = findChild(workspace, "imageAlphaFilterBadge");
            verify(toggle !== null && row !== null && spin !== null && reset !== null
                   && badge !== null);
            // Default off, and the threshold controls stay hidden until it is on.
            verify(!imageReview.alphaFilterEnabled, "the filter is off by default");
            tryCompare(row, "visible", false);
            tryCompare(badge, "visible", false);

            mouseClick(toggle, toggle.width / 2, toggle.height / 2, Qt.LeftButton);
            tryCompare(imageReview, "alphaFilterEnabled", true);
            tryCompare(row, "visible", true);
            compare(toggle.text, "Alpha 过滤：A > 0");
            // T = 0 still hides A = 0: "on with T = 0" is not the same as "off".
            compare(imageReview.alphaThreshold, 0);
            // The badge only claims the filter while the observation it belongs to is on
            // screen; elsewhere it says so instead of silently filtering.
            compare(imageReview.viewMode, 2);
            tryCompare(badge, "text", "Alpha 过滤 A > 0");

            // The spin box commits the exact value the user typed through the same
            // workspace function the slider and the reset use, and it mirrors the
            // controller back through its binding, so the two can never disagree.
            workspace.setAlphaThreshold(25);
            tryCompare(imageReview, "alphaThreshold", 25);
            tryCompare(spin, "value", 25);
            compare(toggle.text, "Alpha 过滤：A > 25");
            // The badge spells out the strict-greater rule so the boundary is not a guess.
            verify(badge.text.indexOf("A >") >= 0);

            // T = 255 lets nothing through, which is a valid result and is stated as one.
            workspace.setAlphaThreshold(255);
            tryCompare(imageReview, "alphaThreshold", 255);
            tryCompare(badge, "text", "Alpha 过滤 A > 255：无像素通过（有效过滤结果）");

            // The reset button is the reliable way back to "off": it restores both the
            // threshold and the switch through the same guarded path the slider uses.
            workspace.resetAlphaThreshold();
            tryCompare(imageReview, "alphaFilterEnabled", false);
            compare(imageReview.alphaThreshold, 0);
            tryCompare(row, "visible", false);

            // Outside the observation it belongs to, the filter is reported as not applied
            // instead of silently filtering (or silently not filtering).
            mouseClick(toggle, toggle.width / 2, toggle.height / 2, Qt.LeftButton);
            tryCompare(imageReview, "alphaFilterEnabled", true);
            imageReview.viewMode = 0;
            tryCompare(badge, "text", "Alpha 过滤未应用（当前不是 RGB 忽略透明度）");
            workspace.resetAlphaThreshold();
            tryCompare(imageReview, "alphaFilterEnabled", false);
            compare(imageReview.alphaThreshold, 0);
            workspace.clearImageHover();
        }

        // ---- Right-click close of one image side -------------------------------------------------
        //
        // The menu target is the chip that owns the side, so a same-named file, a source that
        // was replaced while the menu was open and a still-loading side can never be confused.
        // A right click opens the menu only: it must not fire the left-button direct look.

        function test_right_click_chip_opens_close_menu_without_switching_side() {
            imageReview.compareMode = 0;
            workspace.singleViewShowSecondary = false;
            const chipB = findChild(workspace, "imageSourceChipB");
            const menu = findChild(workspace, "imageSourceChipCloseMenuB");
            const closeAction = findChild(workspace, "imageCloseSecondaryAction");
            const reason = findChild(workspace, "imageCloseSecondaryReason");
            verify(chipB !== null && menu !== null && closeAction !== null && reason !== null);
            tryCompare(chipB, "visible", true);
            // The spy must be bound to the function-local chip explicitly: an unqualified
            // name in the temporary object's scope resolves to nothing, which used to
            // leave the target null and the "no direct look" assertion vacuous.
            const spyDirect = createTemporaryQmlObject(
                "import QtTest; SignalSpy { signalName: \"directLookRequested\" }",
                root);
            verify(spyDirect !== null);
            spyDirect.target = chipB;
            const spyClose = createTemporaryQmlObject(
                "import QtTest; SignalSpy { target: workspace; signalName: \"closeSideRequested\" }",
                root);
            verify(spyClose !== null);

            // A right click must not switch the displayed side first. A TapHandler only
            // emits `tapped` once the press is released, so the whole press/release pair is
            // delivered before the menu is expected. VcsMenu is a Popup.Window, so the menu
            // lives in its own window and `visible` on the item inside the workspace stays
            // false - `opened` is the observable state.
            mouseClick(chipB, chipB.width / 2, chipB.height / 2, Qt.RightButton);
            tryCompare(menu, "opened", true);
            compare(workspace.singleViewShowSecondary, false,
                    "a right click must not perform the left-button direct look");
            compare(spyDirect.count, 0);

            // Closing B keeps A; closing A keeps B. The chip asks for exactly its own side,
            // and the workspace routes it through the guarded single-side close. The real
            // controller's state names the outcome: closing B keeps A as the only image,
            // and closing the last image reaches the empty state.
            closeAction.triggered();
            compare(spyClose.count, 1);
            compare(String(spyClose.signalArguments[0][0]), "3", "the B chip asks for slot 3");
            verify(imageReview.hasPrimary, "closing B must keep A");
            verify(!imageReview.hasSecondary, "closing B removes exactly B");
            const chipA = findChild(workspace, "imageSourceChipA");
            const closeA = findChild(workspace, "imageClosePrimaryAction");
            verify(chipA !== null && closeA !== null);
            closeA.triggered();
            compare(spyClose.count, 2);
            compare(String(spyClose.signalArguments[1][0]), "2", "the A chip asks for slot 2");
            verify(!imageReview.hasPrimary,
                   "closing the last image must reach the empty state, not a fabricated side");
        }

        // UX-15: the A/B identities are the identity half of the 36 px rail at the panel's top
        // edge - the same line the task tabs sit on (the video workspace's UX-14 anatomy) -
        // and each chip carries its side's size. A source must not read as another toolbar
        // button or a second tab language, so the containment is the contract, not the look.
        function test_source_strip_holds_identity_and_sizes_in_the_identity_rail() {
            verify(fixture.openStandardPair());
            const strip = findChild(workspace, "imageSourceStrip");
            const chipA = findChild(workspace, "imageSourceChipA");
            const chipB = findChild(workspace, "imageSourceChipB");
            verify(strip !== null && chipA !== null && chipB !== null);
            tryCompare(strip, "visible", true);
            tryCompare(chipA, "visible", true);
            tryCompare(chipB, "visible", true);

            function hasAncestor(item, candidate) {
                let node = item.parent;
                while (node) {
                    if (node === candidate)
                        return true;
                    node = node.parent;
                }
                return false;
            }
            verify(hasAncestor(chipA, strip), "the A chip must live in the source strip");
            verify(hasAncestor(chipB, strip), "the B chip must live in the source strip");
            const fileRow = findChild(workspace, "imageFileRow");
            verify(fileRow !== null);
            verify(!hasAncestor(chipA, fileRow),
                   "the identity chips must not return to the session command flow");

            // The strip is the rail's right half: it sits on the panel's top edge, centred in
            // the 36 px band, and right-aligned so the task tabs keep the left end.
            const commandPanel = findChild(workspace, "imageCommandPanel");
            verify(commandPanel !== null);
            compare(workspace.identityRailHeight, 36);
            const stripTop = strip.mapToItem(commandPanel, 0, 0).y;
            compare(stripTop, (workspace.identityRailHeight - strip.height) / 2);
            compare(strip.mapToItem(commandPanel, strip.width, 0).x, commandPanel.width);
            verify(strip.mapToItem(commandPanel, 0, strip.height).y <= workspace.identityRailHeight);

            // Each side's size follows its chip (the standard pair is 64x64).
            const sizeA = findChild(workspace, "imageSourceSizeA");
            const sizeB = findChild(workspace, "imageSourceSizeB");
            verify(sizeA !== null && sizeB !== null);
            tryCompare(sizeA, "visible", true);
            tryCompare(sizeB, "visible", true);
            compare(String(sizeA.text), "64×64");
            compare(String(sizeB.text), "64×64");
        }

        function test_compact_source_strip_shares_space_between_filenames() {
            root.height = 640;
            workspace.compactChrome = true;
            const strip = findChild(workspace, "imageSourceStrip");
            const a = findChild(strip, "imageSourceChipA");
            const b = findChild(strip, "imageSourceChipB");
            function filename(chip) {
                for (const item of chip.contentItem.children) {
                    if (item.text === chip.chipTitle)
                        return item;
                }
                return null;
            }
            const nameA = filename(a);
            const nameB = filename(b);
            verify(nameA !== null && nameB !== null);
            function setTestTitle(chip, title) {
                const binding = createTemporaryQmlObject('import QtQuick; Binding { property: "chipTitle" }', root);
                binding.value = title;
                binding.target = chip;
                return binding;
            }
            const titleA = setTestTitle(a, "evidence-a.png");
            const titleB = setTestTitle(b, "evidence-b.png");
            compare(nameA.text, "evidence-a.png");
            compare(nameB.text, "evidence-b.png");
            tryCompare(nameA, "truncated", false);
            tryCompare(nameB, "truncated", false);
            compare(strip.height, 32);

            root.width = 320;
            titleA.value = "reference_".repeat(15) + ".png";
            tryCompare(nameA, "truncated", true);
            verify(!nameB.truncated, "a long A should leave the short B fully readable");
            verify(a.width > b.width, "A can use the space the shorter B does not need");

            titleB.value = "candidate_".repeat(15) + ".png";
            tryCompare(nameB, "truncated", true);
            waitForPolish(a.parent);
            verify(b.x >= a.x + a.width);
            verify(b.mapToItem(strip, b.width, 0).x <= strip.width);
            fuzzyCompare(a.width, b.width, 1, "both long names get a share");
            compare(strip.height, 32);

            const pairWidth = a.width;
            verify(imageReview.closeSecondary());
            tryCompare(b, "visible", false);
            verify(a.width > pairWidth, "the remaining file can use the released width");
            verify(a.mapToItem(strip, a.width, 0).x <= strip.width);
            root.width = 960;
            titleA.value = "evidence-a.png";
            tryCompare(nameA, "truncated", false);
        }

        // Workspace redesign §6: an unequal-size pair in a difference mode explains itself
        // in a persistent strip above the canvas - naming both sizes, never showing 0 -
        // and the strip's own action opts into resampling.
        function test_size_mismatch_banner_names_both_sizes_and_opts_into_resampling() {
            verify(fixture.openPair(64, 48, [120, 130, 140, 255], 32, 24, [122, 128, 140, 255]));
            imageReview.compareMode = 2;
            const banner = findChild(workspace, "imageDiffUnavailableNotice");
            verify(banner !== null);
            tryCompare(banner, "visible", true);
            const noticeText = findChild(workspace, "imageDiffUnavailableText");
            verify(noticeText !== null);
            const sentence = String(noticeText.text);
            verify(sentence.indexOf("64×48") >= 0, "the banner must name A's size: " + sentence);
            verify(sentence.indexOf("32×24") >= 0, "the banner must name B's size: " + sentence);

            // The strip rides the top edge of the canvas area, not its middle.
            compare(banner.y, 0);
            verify(banner.height <= 36);

            const enableButton = findChild(workspace, "diffEnableResampleButton");
            verify(enableButton !== null);
            tryCompare(enableButton, "visible", true);
            mouseClick(enableButton, enableButton.width / 2, enableButton.height / 2);
            tryCompare(imageReview, "resampleAllowed", true);
            // Once resampling is on the action leaves the strip; the explanation no longer
            // blocks the diff the user just opted into.
            tryCompare(enableButton, "visible", false);
        }

        // IMG-P2-f: the WIDE tier's persistent error sentence elides when the readouts take
        // the row - the compact tier already kept the full sentence on a hover tooltip. The
        // wide sentence now carries the same HoverHandler + VcsToolTip pair, so an
        // explanation that is cut off on the bar can still be read in full.
        function test_wide_error_sentence_keeps_its_full_text_on_hover() {
            // A real controller error, not a stubbed string: an unequal pair cannot produce
            // a pixel difference while resampling is off, and that is the explanation the
            // status bar has to carry.
            verify(fixture.openPair(64, 48, [120, 130, 140, 255], 32, 24, [122, 128, 140, 255]));
            imageReview.resampleAllowed = false;
            imageReview.compareMode = 2;
            tryVerify(() => workspace.errorText.length > 0, 5000,
                "the unequal pair must report the size-mismatch explanation");
            const sentence = String(workspace.errorText);
            verify(sentence.indexOf("尺寸不同") >= 0, "a real controller error is expected: " + sentence);

            // Park the pointer away from the bar first: a synthetic hover outlives its case.
            mouseMove(workspace, 1, 1);
            wait(0);
            const notice = findChild(workspace, "imageWideErrorNotice");
            const tip = findChild(workspace, "imageWideErrorToolTip");
            verify(notice !== null, "the wide tier must expose its error sentence");
            verify(tip !== null, "the wide sentence must own a tooltip");
            tryCompare(notice, "visible", true);
            tryVerify(() => notice.width > 0, 5000, "the wide sentence needs a laid-out slot");
            compare(String(notice.text), sentence);
            // The full text lives on the tooltip even when the bar has to elide the line.
            compare(String(tip.text), sentence, "the tooltip must carry the whole sentence");
            verify(!tip.visible, "no tooltip until the pointer rests on the sentence");

            // Resting on the sentence shows the same full text the bar may have elided.
            mouseMove(notice, notice.width / 2, notice.height / 2);
            tryCompare(tip, "visible", true);
            compare(String(tip.text), sentence);
            // Leaving the sentence closes it again.
            mouseMove(workspace, 1, 1);
            tryCompare(tip, "visible", false);

            // Clear the error again so the next case starts from the wide tier's clean bar.
            imageReview.resampleAllowed = false;
            imageReview.compareMode = 0;
            tryVerify(() => workspace.errorText.length === 0, 5000, "the error must clear again");
        }

        function test_resample_status_action_supports_mouse_and_keyboard() {
            verify(fixture.openPair(64, 48, [120, 130, 140, 255], 32, 24, [122, 128, 140, 255]));
            imageReview.compareMode = 2;
            imageReview.resampleAllowed = true;
            const badge = findChild(workspace, "imageResampleBadge");
            const button = findChild(workspace, "imageResampleToggleButton");
            verify(badge && button);
            tryCompare(badge, "visible", true);
            verify(badge.text.indexOf("关闭") >= 0, "the visible label names the action");
            waitForPolish(workspace.Window.window);
            mouseClick(button, button.width / 2, button.height / 2);
            tryCompare(imageReview, "resampleAllowed", false);

            imageReview.resampleAllowed = true;
            tryCompare(button, "visible", true);
            button.forceActiveFocus(Qt.TabFocusReason);
            tryCompare(button, "activeFocus", true);
            keyClick(Qt.Key_Space);
            tryCompare(imageReview, "resampleAllowed", false);
        }

        // ---- P3 second cut: the right parameter / inspector column -----------------------

        // Workspace redesign §7: while editing, the tool parameter stack lives in the
        // right panel beside the canvas - whole-image operations as its fixed top group,
        // the tool's confirm pair pinned at its bottom - and the command band keeps only
        // the session actions while the panel is docked.
        function test_edit_parameters_live_in_a_docked_right_panel() {
            root.width = 1180;
            verify(fixture.openStandardPair());
            workspace.imageEdit = imageEditMock;
            const canvas = findChild(workspace, "imageStageContent");
            verify(canvas !== null);
            waitForRendering(workspace);
            const canvasWidthWhileViewing = canvas.width;

            verify(workspace.beginImageEdit());
            tryCompare(workspace, "editModeActive", true);
            tryCompare(workspace, "imagePanelDocked", true);
            const panel = findChild(workspace, "imageParamsPanel");
            verify(panel !== null);
            tryCompare(panel, "visible", true);
            compare(panel.width, 288, "the panel keeps the shared inspector default width");

            // Docked means the canvas column really ceded the rail, the panel and the two
            // row gaps - the panel never slides over the picture.
            waitForRendering(workspace);
            compare(Math.round(canvasWidthWhileViewing - canvas.width),
                    64 + 12 + 288 + 12,
                    "the canvas must shrink by rail + gap + panel + gap while the panel docks");
            const canvasEndX = canvas.mapToItem(panel, canvas.width, 0).x;
            verify(canvasEndX <= 0, "the canvas must end before the panel starts");

            // The pinned confirm pair and the fixed whole-image group are on screen
            // without any scrolling.
            const apply = findChild(workspace, "imageEditApplyCropButton");
            verify(apply !== null);
            tryCompare(apply, "visible", true);
            const scale = findChild(workspace, "imageEditScaleButton");
            verify(scale !== null);
            tryCompare(scale, "visible", true);

            // The command band keeps only the session actions while the panel is docked:
            // the fixed short row stays out of the layout.
            const bandRow = findChild(workspace, "imageEditParamsRow");
            verify(bandRow !== null);
            tryCompare(bandRow, "visible", false);

            workspace.finishImageEdit();
            workspace.imageEdit = null;
        }

        // Workspace redesign §10.2: when the panel cannot dock (the canvas guard), it
        // becomes a closable drawer and the command band carries the tool name plus the
        // confirm/cancel pair on a fixed short row - submitting a crop never requires
        // opening the drawer, and opening it never narrows the canvas.
        function test_edit_drawer_keeps_confirm_actions_on_the_fixed_short_row() {
            verify(fixture.openStandardPair());
            workspace.imageEdit = imageEditMock;
            verify(workspace.beginImageEdit());
            tryCompare(workspace, "editModeActive", true);

            tryCompare(workspace, "imagePanelDocked", false);
            const panel = findChild(workspace, "imageParamsPanel");
            verify(panel !== null);
            tryCompare(panel, "visible", false);

            const bandRow = findChild(workspace, "imageEditParamsRow");
            verify(bandRow !== null);
            tryCompare(bandRow, "visible", true);
            const bandApply = findChild(workspace, "imageEditBandApplyButton");
            verify(bandApply !== null);
            tryCompare(bandApply, "visible", true);

            const canvas = findChild(workspace, "imageStageContent");
            const canvasWidthWhileClosed = canvas.width;

            // Opening the drawer overlays the canvas; it must not reflow it. Keyboard
            // activation (Space on the focused button) drives the same clicked() path as a
            // mouse press while staying immune to this host's clamped-window mouse
            // delivery quirks; the button keeps activeFocusOnTab, so the path is real.
            const openButton = findChild(workspace, "imageEditBandOpenPanelButton");
            verify(openButton !== null);
            waitForPolish(openButton);
            openButton.forceActiveFocus();
            verify(openButton.activeFocus);
            keyClick(Qt.Key_Space);
            tryCompare(panel, "visible", true);
            tryCompare(workspace, "imagePanelDocked", false);
            compare(canvas.width, canvasWidthWhileClosed, "a drawer overlays, it never narrows the canvas");

            // Closing the drawer restores the short row without losing the tool state.
            const closeButton = findChild(workspace, "imagePanelCloseButton");
            verify(closeButton !== null);
            waitForPolish(closeButton);
            closeButton.forceActiveFocus();
            keyClick(Qt.Key_Space);
            tryCompare(panel, "visible", false);
            tryCompare(bandRow, "visible", true);

            workspace.finishImageEdit();
            workspace.imageEdit = null;
        }

        // Workspace redesign §6: the difference statistics live in the image inspector's
        // 对比 page as a metric table; the canvas keeps only the mode identity, one
        // headline number and the honesty warnings - the long sentence no longer parks
        // over the middle of the picture.
        function test_diff_statistics_live_in_the_inspector_compare_page() {
            verify(fixture.openStandardPair());
            imageReview.compareMode = 2;
            tryVerify(() => imageReview.hasDiffResult);
            const diffViewport = findChild(workspace, "diffViewport");
            verify(diffViewport !== null);

            // Inspector closed: the canvas shows the short headline, never the table.
            workspace.reviewShell = shellMock;
            shellMock.inspectorVisible = false;
            const panel = findChild(workspace, "imageParamsPanel");
            verify(panel !== null);
            tryCompare(panel, "visible", false);
            const shortLabel = String(diffViewport.label);
            verify(shortLabel.indexOf("峰值") >= 0, "the canvas keeps one headline number: " + shortLabel);
            verify(shortLabel.indexOf("MAE") < 0, "the aggregate wording belongs to the inspector: " + shortLabel);

            // One shared toggle opens the image inspector (same switch as the video side).
            shellMock.inspectorVisible = true;
            tryCompare(panel, "visible", true);
            const peak = findChild(workspace, "imageDiffStatPeak");
            const mae = findChild(workspace, "imageDiffStatMae");
            const scope = findChild(workspace, "imageDiffStatScope");
            verify(peak !== null && mae !== null && scope !== null);
            tryCompare(peak, "visible", true);
            verify(String(peak.text).length > 0, "the peak value must be present, not elided away");
            verify(/^\d+\.\d\d$/.test(String(mae.text)), "MAE keeps its two-decimal reading: " + mae.text);
            verify(String(scope.text).length > 0, "the 口径 line must stay readable in the panel");

            // The 信息 page carries the per-side identity facts the viewport labels own.
            workspace.imageInspectorTab = 1;
            const sizeA = findChild(workspace, "imageInspectorSizeA");
            verify(sizeA !== null);
            tryCompare(sizeA, "visible", true);
            compare(String(sizeA.text), "64×64");
            const peakWhileOnInfo = findChild(workspace, "imageDiffStatPeak");
            tryCompare(peakWhileOnInfo, "visible", false);
            workspace.imageInspectorTab = 0;

            shellMock.inspectorVisible = false;
            tryCompare(panel, "visible", false);
            workspace.reviewShell = null;
        }

        // Declared last on purpose: a failed open leaves the reason on screen, so this case must not
        // run before the others. The compact tier sizes the reason from a hand-summed row remainder,
        // and nothing checked that the sentence stays inside the bar when it is really present:
        // errorText is read only and comes from controller state, so earlier attempts had no entry.
        // openPrimary on a path that cannot exist produces that state through the real code path.
        function test_compact_error_notice_fits_inside_the_status_bar() {
            workspace.compactChrome = true;
            root.width = 960;
            waitForPolish(workspace.Window.window);

            const opened = imageReview.openPrimary("file:///definitely/missing/compare-station.png");
            verify(!opened, "precondition: opening a missing path must fail");
            tryVerify(() => String(workspace.errorText).length > 0, 5000,
                      "the refusal must surface as the visible reason");
            waitForPolish(workspace.Window.window);

            const status = findChild(workspace, "imageStatusBar");
            const notice = findChild(workspace, "imageCompactErrorNotice");
            verify(status !== null && notice !== null, "the compact reason and its bar must exist");
            tryCompare(notice, "visible", true);
            verify(notice.width >= 60, "the reason keeps its minimum width: " + notice.width);
            const right = notice.mapToItem(status, notice.width, 0).x;
            verify(right <= status.width + 0.5,
                   "the reason must stay inside the bar: right=" + right + " bar=" + status.width);
            tryVerify(() => status.height <= 40, 5000, "the status stays on one line with a reason");
        }
    }
}
