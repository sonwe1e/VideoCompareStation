import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs

Item {
    id: root

    width: 400
    height: 300

    // Records the trace-bridge calls the cache makes. The desktop shell injects the real
    // DiagnosticsProbe as a context property; a component test supplies this stub so the grab
    // logic can be exercised without a render window or a trace sink.
    QtObject {
        id: diagnosticsStub
        objectName: "dvsDiagnostics"
        property var stages: []

        function record(stage, value) {
            stages = stages.concat([[stage, value]]);
        }
    }

    // Stands in for the viewport output item the cache samples. It records every grab request so
    // the test can assert when a capture was attempted without depending on a real render pass.
    Item {
        id: grabTarget
        objectName: "grabTarget"
        width: 320
        height: 180
        property int grabRequests: 0
        property var lastRequestedSize: null
        property bool deferGrabs: false
        property var callbacks: []

        function grabToImage(callback, targetSize) {
            grabRequests += 1;
            lastRequestedSize = targetSize;
            if (deferGrabs)
                callbacks = callbacks.concat([callback]);
            return deferGrabs;
        }

        function finishGrab(url) {
            const callback = callbacks[0];
            callbacks = callbacks.slice(1);
            callback({ url: url });
        }
    }

    Dvs.TimelineThumbnailCache {
        id: cache
        objectName: "thumbnailCache"
        sourceItem: grabTarget
        currentFrame: 0
        totalFrames: 600
        generation: 1
        diagnostics: diagnosticsStub
    }

    TestCase {
        name: "TimelineThumbnailCache"
        when: windowShown

        function init() {
            grabTarget.deferGrabs = false;
            while (grabTarget.callbacks.length > 0)
                grabTarget.finishGrab("");
            cache.playing = false;
            cache.generation = 1;
            cache.reset();
            cache.currentFrame = 0;
            // Clear the counters last: assigning a sampled frame above starts a grab, and that
            // grab belongs to the reset, not to the test case.
            grabTarget.grabRequests = 0;
            diagnosticsStub.stages = [];
        }

        function test_rapid_return_keeps_only_the_latest_visit() {
            grabTarget.deferGrabs = true;
            cache.currentFrame = 5;
            cache.currentFrame = 10;
            cache.currentFrame = 5;
            compare(grabTarget.grabRequests, 1);
            grabTarget.finishGrab("image://old/5");
            compare(cache.urlForFrame(5), "");
            compare(cache.accountedBytes, 0);
            compare(grabTarget.grabRequests, 2);
            grabTarget.finishGrab("image://current/5");
            compare(cache.urlForFrame(5), "image://current/5");
            compare(cache.accountedBytes, cache.targetWidth * cache.targetHeight * 4);
            compare(grabTarget.callbacks.length, 0);
        }

        function test_reset_invalidates_the_pending_grab_and_queued_visit() {
            grabTarget.deferGrabs = true;
            cache.currentFrame = 5;
            cache.currentFrame = 10;
            cache.generation++;
            grabTarget.finishGrab("image://previous/5");
            compare(cache.accountedBytes, 0);
            compare(grabTarget.callbacks.length, 0);
            cache.currentFrame = 5;
            cache.reset();
            grabTarget.finishGrab("image://invalidated/5");
            compare(cache.urlForFrame(5), "");
        }

        function test_playback_discards_an_outstanding_paused_grab() {
            grabTarget.deferGrabs = true;
            cache.currentFrame = 5;
            cache.playing = true;
            grabTarget.finishGrab("image://stale/5");
            compare(cache.urlForFrame(5), "");
            compare(cache.accountedBytes, 0);
        }

        // Sample interval for a 600-frame clip is every 5th frame, so 0 and 5 are samples and 3 is
        // not. Only sampled frames may start a grab.
        function test_capture_only_samples_the_interval_grid() {
            cache.currentFrame = 5;
            compare(grabTarget.grabRequests, 1, "sampled frame must request a grab");
            cache.currentFrame = 6;
            compare(grabTarget.grabRequests, 1, "non-sampled frame must not request a grab");
        }

        // A sample is captured once. Re-visiting it must not re-grab while it is still cached.
        function test_cached_sample_is_not_re_captured() {
            cache.currentFrame = 10;
            compare(grabTarget.grabRequests, 1);
            cache.urls = Object.assign({}, cache.urls, {
                10: "image://stub/10"
            });
            cache.currentFrame = 15;
            cache.currentFrame = 10;
            compare(grabTarget.grabRequests, 2, "only the uncached sample 15 may start a grab");
            compare(cache.urlForFrame(10), "image://stub/10");
        }

        // While playing, the asynchronous grab result would be discarded by the callback guard
        // anyway (currentFrame advances before the callback runs), so capture must not spend
        // the offscreen render at all; paused stepping resumes grabbing.
        function test_capture_skips_while_playing() {
            cache.playing = true;
            cache.currentFrame = 20;
            compare(grabTarget.grabRequests, 0, "playing frames must not grab");
            cache.playing = false;
            cache.currentFrame = 25;
            compare(grabTarget.grabRequests, 1, "paused steps must resume grabbing");
        }

        // urlForFrame stays a pure lookup: an uncached sample returns an empty url so the hover
        // popup hides instead of showing a frame it does not have.
        function test_url_for_uncached_sample_is_empty() {
            compare(cache.urlForFrame(5), "");
            compare(cache.nearestSample(7), 5);
            compare(cache.nearestSample(0), 0);
            // The last frame snaps to the highest sample, or to the final frame when the frame
            // count is not a whole number of intervals.
            compare(cache.nearestSample(594), 595);
            compare(cache.nearestSample(599), 599);
        }

        // The trace bridge reports the requested frame before the grab and the same frame when it
        // completes; a gate or scheduler change must not silently drop either half of the pair.
        function test_trace_bridge_reports_the_requested_frame() {
            cache.currentFrame = 20;
            compare(diagnosticsStub.stages.length, 1);
            compare(diagnosticsStub.stages[0][0], "grab-requested");
            compare(diagnosticsStub.stages[0][1], 20);
        }

        // A new generation replaces the content, so cached samples from the previous generation
        // must not survive it.
        function test_generation_change_resets_cache() {
            cache.urls = Object.assign({}, cache.urls, {
                25: "image://stub/25"
            });
            cache.accountedBytes = 1024;
            cache.generation = 2;
            compare(cache.urlForFrame(25), "");
            compare(cache.accountedBytes, 0);
        }

        // isExact means "this image is the hovered frame", not "a grid sample is cached".
        function test_preview_info_marks_only_identical_sample_as_exact() {
            cache.urls = Object.assign({}, cache.urls, {
                10: "image://stub/10"
            });
            const exact = cache.previewInfoForFrame(10);
            compare(exact.isExact, true);
            compare(exact.sampleFrame, 10);

            const near = cache.previewInfoForFrame(12);
            compare(near.isExact, false);
            compare(near.sampleFrame, 10);
            compare(near.url, "image://stub/10");

            // Beyond one sample interval the neighbour must not be borrowed.
            const far = cache.previewInfoForFrame(30);
            compare(far.url, "");
            compare(far.isExact, false);
        }
    }
}
