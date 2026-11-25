// Shared local-path comparison for the QML layer. Two files carried their own copy of
// "are these two local paths the same file" (Main.qml's sameFilePath and
// ImageWorkspace.qml's sameLocalPath); they now share one implementation so a change to
// the comparison rule cannot land in one place only.
//
// The rule: normalise separators to forward slashes, drop trailing slashes, compare
// case-insensitively (Windows paths are case-insensitive), and require both sides to be
// non-empty. The non-empty requirement is what keeps an unset path from matching another
// unset path - every caller in both files already guards its left operand, so the
// requirement only ever rejects the "nothing vs nothing" case.
.pragma library

function normalizeLocalPath(path) {
    return String(path || "").replace(/\\/g, "/").replace(/\/+$/, "").toLowerCase();
}

function sameLocalPath(first, second) {
    const left = normalizeLocalPath(first);
    const right = normalizeLocalPath(second);
    return left.length > 0 && left === right;
}