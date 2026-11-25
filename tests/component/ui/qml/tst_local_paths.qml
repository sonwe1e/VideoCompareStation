import QtQuick
import QtTest
import "../../../../src/ui_qml/qml/LocalPaths.js" as LocalPaths

/*
 * CQ-15: the shared local-path comparison Main.qml (sameFilePath) and
 * ImageWorkspace.qml (sameLocalPath) both delegate to. Pinned as pure logic: separator
 * normalisation, trailing-slash tolerance, Windows case-insensitivity, and the
 * "nothing never matches nothing" rule that keeps an unset path from matching another
 * unset one.
 */
Item {
    width: 100
    height: 100

    TestCase {
        name: "LocalPaths"
        when: windowShown

        function test_identicalPathsMatch() {
            compare(LocalPaths.sameLocalPath("C:/Media/a.mp4", "C:/Media/a.mp4"), true);
        }

        function test_separatorsAreNormalised() {
            compare(LocalPaths.sameLocalPath("C:\\Media\\a.mp4", "C:/Media/a.mp4"), true);
        }

        function test_comparisonIsCaseInsensitive() {
            compare(LocalPaths.sameLocalPath("c:/media/A.MP4", "C:/Media/a.mp4"), true);
        }

        function test_trailingSlashesAreIgnored() {
            compare(LocalPaths.sameLocalPath("C:/Media/a/", "C:/Media/a"), true);
        }

        function test_differentPathsDoNotMatch() {
            compare(LocalPaths.sameLocalPath("C:/Media/a.mp4", "C:/Media/b.mp4"), false);
        }

        function test_emptyNeverMatchesEmpty() {
            compare(LocalPaths.sameLocalPath("", ""), false);
            compare(LocalPaths.sameLocalPath(null, undefined), false);
        }

        function test_emptyNeverMatchesAPath() {
            compare(LocalPaths.sameLocalPath("", "C:/Media/a.mp4"), false);
            compare(LocalPaths.sameLocalPath("C:/Media/a.mp4", ""), false);
        }

        function test_normalizeIsExposedForDebugging() {
            compare(LocalPaths.normalizeLocalPath("C:\\Media\\A\\"), "c:/media/a");
        }
    }
}