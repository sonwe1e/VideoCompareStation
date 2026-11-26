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