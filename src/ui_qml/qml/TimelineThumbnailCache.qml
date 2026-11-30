pragma ComponentBehavior: Bound

import QtQuick

QtObject {
    id: cache

    objectName: "timelineThumbnailCache"

    required property Item sourceItem
    required property int currentFrame
    required property int totalFrames
    required property var generation
    // Grab-capture only serves paused/stepping review: while playing, currentFrame advances
    // before the asynchronous grab callback runs, so the result would be discarded by the
    // callback guard anyway and the offscreen render + readback is wasted work.
    property bool playing: false
    // UI trace bridge (DiagnosticsProbe). Optional so a component test can supply a stub; when
    // absent, or when tracing is disabled, recording is a no-op.
    // qmllint disable unqualified
    property var diagnostics: (typeof dvsDiagnostics !== "undefined") ? dvsDiagnostics : null
    // qmllint enable unqualified
    property int targetWidth: 176
    property int targetHeight: 99
    property int maximumBytes: 8 * 1024 * 1024
    readonly property int sampleInterval: Math.max(1, Math.ceil(Math.max(1, totalFrames) / 120))
    property var urls: ({})
    property var handles: ({})
    property var lruFrames: []
    property int accountedBytes: 0
    property bool grabInFlight: false
    property var latestVisit: null

    function reset() {
        latestVisit = null;
        urls = {};
        handles = {};
        lruFrames = [];
        accountedBytes = 0;
    }

    function nearestSample(frame) {
        return Math.max(0, Math.min(Math.max(0, totalFrames - 1), Math.round(Number(frame) / sampleInterval) * sampleInterval));
    }

    function touch(frame) {
        const next = lruFrames.filter(value => Number(value) !== Number(frame));
        next.push(frame);
        lruFrames = next;
    }

    function capture(frame) {
        latestVisit = null;
        if (playing)
            return;
        if (!sourceItem || sourceItem.width <= 0 || sourceItem.height <= 0 || frame < 0)
            return;
        const sample = nearestSample(frame);
        if (sample !== Number(frame) || urls[sample] !== undefined)
            return;
        // A -> B -> A can complete the first grab while A is current again. Identify the
        // visit itself and keep just the newest waiting sample while a readback is active.
        latestVisit = {
            frame: sample
        };
        if (!grabInFlight)
            startGrab();
    }

    function startGrab() {
        const visit = latestVisit;
        grabInFlight = true;
        if (diagnostics)
            diagnostics.record("grab-requested", visit.frame);
        const accepted = sourceItem.grabToImage(result => {
            if (diagnostics)
                diagnostics.record("grab-completed", visit.frame);
            cache.grabInFlight = false;
            if (cache.latestVisit === visit) {
                cache.latestVisit = null;
                if (result && result.url)
                    cache.storeGrab(visit.frame, result);
            } else if (cache.latestVisit) {
                cache.capture(cache.currentFrame);
            }
        }, Qt.size(targetWidth, targetHeight));
        if (!accepted) {
            grabInFlight = false;
            latestVisit = null;
        }
    }

    function storeGrab(sample, result) {
        const nextUrls = Object.assign({}, cache.urls);
        const nextHandles = Object.assign({}, cache.handles);
        nextUrls[sample] = result.url;
        nextHandles[sample] = result;
        cache.urls = nextUrls;
        cache.handles = nextHandles;
        cache.accountedBytes += cache.targetWidth * cache.targetHeight * 4;
        cache.touch(sample);
        while (cache.accountedBytes > cache.maximumBytes && cache.lruFrames.length > 1) {
            const evicted = cache.lruFrames[0];
            cache.lruFrames = cache.lruFrames.slice(1);
            const prunedUrls = Object.assign({}, cache.urls);
            const prunedHandles = Object.assign({}, cache.handles);
            delete prunedUrls[evicted];
            delete prunedHandles[evicted];
            cache.urls = prunedUrls;
            cache.handles = prunedHandles;
            cache.accountedBytes -= cache.targetWidth * cache.targetHeight * 4;
        }
    }

    function previewInfoForFrame(frame) {
        if (frame < 0 || totalFrames <= 0) {
            return {
                url: "",
                sampleFrame: -1,
                isExact: false
            };
        }
        const target = Number(frame);
        const sample = nearestSample(target);
        if (urls[sample] !== undefined) {
            touch(sample);
            return {
                url: urls[sample],
                sampleFrame: sample,
                isExact: sample === target
            };
        }
        let closestSample = -1;
        let minDiff = Infinity;
        const keys = Object.keys(urls);
        for (let i = 0; i < keys.length; ++i) {
            const k = Number(keys[i]);
            const diff = Math.abs(k - target);
            if (diff < minDiff) {
                minDiff = diff;
                closestSample = k;
            }
        }
        // Only borrow a neighbour sample within one grid step; farther frames would mislead.
        if (closestSample >= 0 && urls[closestSample] !== undefined && Math.abs(closestSample - target) <= sampleInterval) {
            return {
                url: urls[closestSample],
                sampleFrame: closestSample,
                isExact: false
            };
        }
        return {
            url: "",
            sampleFrame: -1,
            isExact: false
        };
    }

    function urlForFrame(frame) {
        return previewInfoForFrame(frame).url;
    }

    onCurrentFrameChanged: capture(currentFrame)
    onGenerationChanged: reset()
    onPlayingChanged: if (playing)
        latestVisit = null
}
