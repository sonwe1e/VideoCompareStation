pragma ComponentBehavior: Bound

import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs

// Component-level contracts for the shell's transient channel. The shell places the column at the
// stage's bottom-right corner, so what is pinned here is the inside: the toast wraps a long
// refusal inside the width the shell allows, the queue panel lists one row per queued request and
// reports the intent id its cancel button belongs to, the progress row cancels the open it names,
// and the four panels stack without overlapping.
Item {
    id: root

    width: 960
    height: 900

    QtObject {
        id: catalogStub

        function intentKindText(kind, sourceCount) {
            return ["打开对比", "还原观察", "记录问题"][kind % 3] + " · " + sourceCount;
        }
    }

    readonly property string longRefusal: "无法在当前比较中打开这组素材：选中的 4 个文件中包含一个目录和一个不支持的编码，另外两个文件的时长不同，无法建立帧对齐。请只选择两个同级同长的视频，或先用「打开图片对」处理图片。"

    Dvs.NotificationStack {
        id: stack

        noticeWidth: 560
        messageCatalog: catalogStub
        // Top-left, not bottom-right: a column anchored to the bottom moves every time a panel\n        // appears, and a synthetic click would then race the relayout. The shell's own corner is\n        // placement, not layout, so pinning the origin keeps these cases deterministic.\n        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: 16
    }

    TestCase {
        name: "NotificationStack"
        when: windowShown

        function init() {
            stack.intentMessage = "";
            stack.runningIntent = ({});
            stack.queuedIntents = [];
            stack.opening = false;
            stack.openingText = "";
            stack.openFailureMessage = "";
            wait(0);
        }

        // A refusal can carry several sentences: it has to wrap inside the toast instead of
        // stretching past the width the shell allowed or clipping its own text.
        function test_long_refusal_wraps_inside_the_allowed_width() {
            stack.intentMessage = root.longRefusal;
            waitForRendering(stack);
            const toast = findChild(stack, "intentToast");
            const text = findChild(stack, "intentToastText");

            verify(toast !== null && text !== null);
            verify(toast.visible);
            verify(toast.width <= stack.noticeWidth + 0.5,
                "toast grew past the allowed width: " + toast.width);
            verify(text.width <= toast.width - 30,
                "text box ignored the toast padding: " + text.width);
            verify(text.height > 20, "the long refusal did not wrap: " + text.height);
            verify(text.height <= toast.height,
                "the wrapped text is taller than its box: " + text.height + " > " + toast.height);
        }

        // Each queued request owns its own cancel button and the id must travel with the click:
        // cancelling "the second row" is how a queued open/restore is dropped.
        function test_queued_rows_cancel_by_their_own_intent_id() {
            const spy = createTemporaryObject(spyComponent, root);
            stack.runningIntent = ({
                "id": 11,
                "kind": 1,
                "sourceCount": 2
            });
            stack.queuedIntents = [
                {
                    "id": 12,
                    "kind": 0,
                    "sourceCount": 2
                },
                {
                    "id": 13,
                    "kind": 2,
                    "sourceCount": 3
                }
            ];
            waitForRendering(stack);
            const panel = findChild(stack, "intentQueuePanel");
            const second = findChild(stack, "cancelQueuedButton-1");

            verify(panel !== null && panel.visible);
            verify(second !== null, "the second queued row has no cancel button");
            mouseClick(second);
            wait(0);
            compare(spy.count, 1);
            compare(spy.signalArguments[0][0], 13);
        }

        function test_cancel_all_and_open_cancel_are_reported() {
            const allSpy = createTemporaryObject(allSpyComponent, root);
            stack.queuedIntents = [{
                    "id": 21,
                    "kind": 0,
                    "sourceCount": 2
                }];
            waitForRendering(stack);
            const cancelAll = findChild(stack, "cancelAllQueuedButton");

            verify(cancelAll !== null);
            mouseClick(cancelAll);
            wait(0);
            compare(allSpy.count, 1);

            const openSpy = createTemporaryObject(openSpyComponent, root);
            stack.opening = true;
            stack.openingText = "正在打开图片…";
            waitForRendering(stack);
            const cancelOpen = findChild(stack, "cancelImageOpenButton");

            verify(cancelOpen !== null && cancelOpen.visible);
            mouseClick(cancelOpen);
            wait(0);
            compare(openSpy.count, 1);
        }

        // The four panels share one column: visible ones stack in order and none overlaps the
        // next, so the queue panel can never cover the toast that explains a refused action.
        function test_visible_panels_stack_without_overlap() {
            stack.intentMessage = "已取消导出";
            stack.runningIntent = ({
                "id": 31,
                "kind": 0,
                "sourceCount": 2
            });
            stack.opening = true;
            stack.openingText = "正在打开图片…";
            stack.openFailureMessage = "无法打开 A：文件已被占用。";
            waitForRendering(stack);
            const toast = findChild(stack, "intentToast");
            const queue = findChild(stack, "intentQueuePanel");
            const progress = findChild(stack, "imageOpenProgress");
            const failure = findChild(stack, "openFailureNotice");

            verify(toast !== null && queue !== null && progress !== null && failure !== null);
            const panels = [toast, queue, progress, failure].filter(panel => panel.visible);

            compare(panels.length, 4, "precondition: all four panels are visible");
            for (let index = 1; index < panels.length; ++index) {
                const previous = panels[index - 1];
                const current = panels[index];
                const gap = current.mapToItem(stack, 0, 0).y - previous.mapToItem(stack, 0, previous.height).y;

                verify(gap >= 0, "panel " + index + " overlaps the panel above it: " + gap + " [prev y=" + previous.y + " h=" + previous.height + " next y=" + current.y + " h=" + current.height + " spacing=" + stack.spacing + "]");
            }
        }
    }

    Component {
        id: spyComponent

        SignalSpy {
            signalName: "cancelQueuedRequested"
            target: stack
        }
    }

    Component {
        id: allSpyComponent

        SignalSpy {
            signalName: "cancelAllQueuedRequested"
            target: stack
        }
    }

    Component {
        id: openSpyComponent

        SignalSpy {
            signalName: "cancelOpenRequested"
            target: stack
        }
    }
}
