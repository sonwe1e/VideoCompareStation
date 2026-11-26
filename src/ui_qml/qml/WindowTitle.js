.pragma library

// A window title that never changes makes every review window look the same in the taskbar and in
// Alt+Tab. The composition lives in this module so a test can call it directly; Main.qml only has to
// supply the two inputs it already holds.
const baseName = "CompareStation";

function compose(taskTitle, version) {
    const task = String(taskTitle === undefined || taskTitle === null ? "" : taskTitle).trim();
    if (task.length > 0)
        return task + " — " + baseName;
    const value = String(version === undefined || version === null ? "" : version).trim();
    return value.length > 0 ? baseName + " " + value + " — 视觉审查" : baseName + " — 视觉审查";
}

// Which task the window is showing. Kept apart from compose() so the precedence rule can be
// exercised with plain arrays instead of a live window: the video workspace wins when it has a
// named task, then the image workspace, and a blank title never wins.
function pickTask(videoTabs, videoIndex, imageTabs, imageIndex) {
    const named = function (tabs, index) {
        if (!tabs || index === undefined || index === null || index < 0 || index >= tabs.length)
            return "";
        const tab = tabs[index];
        if (!tab || !tab.title)
            return "";
        return String(tab.title).trim();
    };
    const videoName = named(videoTabs, videoIndex);
    if (videoName.length > 0)
        return videoName;
    return named(imageTabs, imageIndex);
}