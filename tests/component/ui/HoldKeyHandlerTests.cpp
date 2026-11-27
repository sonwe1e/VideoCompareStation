#include "dvs/ui/HoldKeyHandler.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QEventLoop>
#include <QKeyEvent>
#include <QObject>
#include <QThread>

#include <gtest/gtest.h>
#include <utility>
#include <vector>

namespace dvs::ui {
namespace {

void ensureCoreApplication() {
    if (QCoreApplication::instance() != nullptr) {
        return;
    }
    static int argumentCount = 1;
    static char applicationName[] = "HoldKeyHandlerTests";
    static char* arguments[] = {applicationName, nullptr};
    static QCoreApplication application{argumentCount, arguments};
    static_cast<void>(application);
}

// Pumps the event loop for a bounded wall-clock window so QTimer callbacks run. A timer that
// should be stopped is observed by pumping past its delay and several intervals.
void pumpFor(const int milliseconds) {
    QElapsedTimer elapsed;
    elapsed.start();
    while (elapsed.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(1U);
    }
    QCoreApplication::processEvents();
}

// Pumps until `done` reports true or the deadline expires, then reports the final value.
template <typename Predicate>
[[nodiscard]] bool pumpUntil(Predicate done, const int timeoutMilliseconds = 1000) {
    QElapsedTimer elapsed;
    elapsed.start();
    while (!done() && elapsed.elapsed() < timeoutMilliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(1U);
    }
    QCoreApplication::processEvents();
    return done();
}

// Signal recorder: plain lambda connections keep this test free of the QtTest dependency.
class HoldRecorder final {
public:
    explicit HoldRecorder(HoldKeyHandler& handler) {
        QObject::connect(
            &handler, &HoldKeyHandler::holdPressed, &handler, [this]() { pressed_ += 1; });
        QObject::connect(
            &handler, &HoldKeyHandler::holdReleased, &handler, [this]() { released_ += 1; });
        QObject::connect(&handler,
                         &HoldKeyHandler::repeatTick,
                         &handler,
                         [this](const int stepFrames) { ticks_.push_back(stepFrames); });
    }

    [[nodiscard]] int pressed() const noexcept {
        return pressed_;
    }

    [[nodiscard]] int released() const noexcept {
        return released_;
    }

    [[nodiscard]] const std::vector<int>& ticks() const noexcept {
        return ticks_;
    }

private:
    int pressed_ = 0;
    int released_ = 0;
    std::vector<int> ticks_;
};

// Sends a key event to the watched object and reports whether the handler consumed it.
[[nodiscard]] bool sendKey(QObject& watched,
                           const QEvent::Type type,
                           const int key,
                           const Qt::KeyboardModifiers modifiers = Qt::NoModifier,
                           const bool autoRepeat = false) {
    QKeyEvent event{type, key, modifiers, QString(), autoRepeat};
    const bool consumed = QCoreApplication::sendEvent(&watched, &event);
    QCoreApplication::processEvents();
    return consumed;
}

class HoldKeyHandlerTests : public testing::Test {
protected:
    void SetUp() override {
        ensureCoreApplication();
    }

    static void
    armHandler(HoldKeyHandler& handler, QObject& target, const int key = Qt::Key_QuoteLeft) {
        handler.setWindow(&target);
        handler.setEnabled(true);
        handler.setHoldKey(key);
    }
};

TEST_F(HoldKeyHandlerTests, PressArmsHoldAndReleaseEndsIt) {
    QObject target;
    HoldKeyHandler handler;
    armHandler(handler, target);
    HoldRecorder recorder{handler};

    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_QuoteLeft));
    EXPECT_EQ(recorder.pressed(), 1);
    EXPECT_TRUE(sendKey(target, QEvent::KeyRelease, Qt::Key_QuoteLeft));
    EXPECT_EQ(recorder.released(), 1);
}

// The OS repeat clock emits repeat pairs of BOTH presses and releases; a repeat release is
// not the user letting go. Only the real release may end the hold.
TEST_F(HoldKeyHandlerTests, AutoRepeatPairsNeverEndOrRestartTheHold) {
    QObject target;
    HoldKeyHandler handler;
    armHandler(handler, target);
    HoldRecorder recorder{handler};

    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_QuoteLeft));
    EXPECT_EQ(recorder.pressed(), 1);
    // A full repeat cycle: repeat press, repeat release, repeat press again.
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_QuoteLeft, Qt::NoModifier, true));
    EXPECT_TRUE(sendKey(target, QEvent::KeyRelease, Qt::Key_QuoteLeft, Qt::NoModifier, true));
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_QuoteLeft, Qt::NoModifier, true));
    EXPECT_EQ(recorder.pressed(), 1) << "repeats must not re-arm the hold";
    EXPECT_EQ(recorder.released(), 0) << "a repeat release must not end the hold";
    // The real release still ends it exactly once.
    EXPECT_TRUE(sendKey(target, QEvent::KeyRelease, Qt::Key_QuoteLeft));
    EXPECT_EQ(recorder.released(), 1);
}

// Pressing a modifier mid-hold and releasing the hold key with it still held must end the
// hold: gating the release by "unmodified" would pin the raw view on screen forever.
TEST_F(HoldKeyHandlerTests, ModifiedReleaseStillEndsAnArmedHold) {
    QObject target;
    HoldKeyHandler handler;
    armHandler(handler, target);
    HoldRecorder recorder{handler};

    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_QuoteLeft));
    // Shift and Ctrl variants of the release both count as the real release.
    EXPECT_TRUE(sendKey(target, QEvent::KeyRelease, Qt::Key_QuoteLeft, Qt::ShiftModifier));
    EXPECT_EQ(recorder.released(), 1);
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_QuoteLeft));
    EXPECT_TRUE(sendKey(target, QEvent::KeyRelease, Qt::Key_QuoteLeft, Qt::ControlModifier));
    EXPECT_EQ(recorder.released(), 2);
}

// Modified presses never START a hold (Shift+` is the lock, a different action) and their
// releases pass through untouched so the Shortcuts keep working.
TEST_F(HoldKeyHandlerTests, ModifiedPressNeverStartsAHoldAndPassesThrough) {
    QObject target;
    HoldKeyHandler handler;
    armHandler(handler, target);
    HoldRecorder recorder{handler};

    EXPECT_FALSE(sendKey(target, QEvent::KeyPress, Qt::Key_QuoteLeft, Qt::ShiftModifier));
    EXPECT_FALSE(sendKey(target, QEvent::KeyRelease, Qt::Key_QuoteLeft, Qt::ShiftModifier));
    EXPECT_EQ(recorder.pressed(), 0);
    EXPECT_EQ(recorder.released(), 0);
}

TEST_F(HoldKeyHandlerTests, OtherKeysAndUnarmedStatesPassThrough) {
    QObject target;
    HoldKeyHandler handler;
    armHandler(handler, target);
    HoldRecorder recorder{handler};

    EXPECT_FALSE(sendKey(target, QEvent::KeyPress, Qt::Key_A));
    EXPECT_FALSE(sendKey(target, QEvent::KeyRelease, Qt::Key_A));
    EXPECT_EQ(recorder.pressed(), 0);

    // While disabled, even the hold key belongs to someone else.
    handler.setEnabled(false);
    EXPECT_FALSE(sendKey(target, QEvent::KeyPress, Qt::Key_QuoteLeft));
    EXPECT_EQ(recorder.pressed(), 0);

    // A release for a hold that never started is not ours either.
    handler.setEnabled(true);
    EXPECT_FALSE(sendKey(target, QEvent::KeyRelease, Qt::Key_QuoteLeft));
    EXPECT_EQ(recorder.released(), 0);
}

// Losing the OS focus (Alt+Tab) ends the hold even though no key release arrives while the
// window is inactive; the raw view must never stay pinned on screen.
TEST_F(HoldKeyHandlerTests, WindowDeactivationReleasesTheHold) {
    QObject target;
    HoldKeyHandler handler;
    armHandler(handler, target);
    HoldRecorder recorder{handler};

    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_QuoteLeft));
    QEvent deactivate{QEvent::WindowDeactivate};
    QCoreApplication::sendEvent(&target, &deactivate);
    QCoreApplication::processEvents();
    EXPECT_EQ(recorder.released(), 1);
}

// Disabling the watcher (availability dropped) and reparenting to another window both end an
// armed hold instead of leaving it dangling.
TEST_F(HoldKeyHandlerTests, DisableAndWindowChangeReleaseTheHold) {
    QObject first;
    QObject second;
    HoldKeyHandler handler;
    armHandler(handler, first);
    HoldRecorder recorder{handler};

    EXPECT_TRUE(sendKey(first, QEvent::KeyPress, Qt::Key_QuoteLeft));
    handler.setEnabled(false);
    EXPECT_EQ(recorder.released(), 1);

    handler.setEnabled(true);
    EXPECT_TRUE(sendKey(first, QEvent::KeyPress, Qt::Key_QuoteLeft));
    handler.setWindow(&second);
    EXPECT_EQ(recorder.released(), 2);
    // The new window is watched from scratch: a press there arms a fresh hold.
    EXPECT_TRUE(sendKey(second, QEvent::KeyPress, Qt::Key_QuoteLeft));
    EXPECT_EQ(recorder.pressed(), 3);
}

// Changing the watched key releases an armed hold rather than reinterpreting it.
TEST_F(HoldKeyHandlerTests, HoldKeyChangeReleasesTheHold) {
    QObject target;
    HoldKeyHandler handler;
    armHandler(handler, target);
    HoldRecorder recorder{handler};

    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_QuoteLeft));
    handler.setHoldKey(Qt::Key_Tab);
    EXPECT_EQ(recorder.released(), 1);
}

// Hold acceleration contract: a tap is the consumer's one-frame step and never a repeat tick;
// holding past the repeat delay emits accelerated ticks that all carry the five-frame step
// size; releasing stops the timers so no tick arrives afterwards. The defaults are the product
// timings (300 ms delay, 60 ms interval, 5 frames) - only the delay and interval are shortened
// here so the test does not sleep for a second.
TEST_F(HoldKeyHandlerTests, RepeatTicksFiveFramesAfterTheDelayAndStopsOnRelease) {
    QObject target;
    HoldKeyHandler handler;
    armHandler(handler, target);
    // Opt-in by design (the peek handler keeps its single press) and the production timings and
    // step size are the defaults: pin both before shortening the delay and interval for speed.
    EXPECT_FALSE(handler.repeatEnabled());
    EXPECT_EQ(handler.repeatDelayMilliseconds(), 300);
    EXPECT_EQ(handler.repeatIntervalMilliseconds(), 60);
    EXPECT_EQ(handler.repeatStepFrames(), 5);
    handler.setRepeatEnabled(true);
    handler.setRepeatDelayMilliseconds(120);
    handler.setRepeatIntervalMilliseconds(25);
    HoldRecorder recorder{handler};

    // Tap: press and release land before the hold delay. The press is the consumer's single
    // one-frame step, so waiting well past the delay must produce no repeat tick at all.
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_QuoteLeft));
    EXPECT_TRUE(sendKey(target, QEvent::KeyRelease, Qt::Key_QuoteLeft));
    EXPECT_EQ(recorder.pressed(), 1);
    EXPECT_EQ(recorder.released(), 1);
    pumpFor(120 + 2 * 25 + 120);
    EXPECT_TRUE(recorder.ticks().empty()) << "a single tap must never send a repeat step";

    // Hold: one press, then the first tick not before the delay, then the interval cadence.
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_QuoteLeft));
    EXPECT_EQ(recorder.pressed(), 2);
    pumpFor(30);
    EXPECT_TRUE(recorder.ticks().empty()) << "the first repeat must wait for the hold delay";
    ASSERT_TRUE(pumpUntil([&] { return recorder.ticks().size() >= 3U; }))
        << "ticks=" << recorder.ticks().size();
    // Every tick from the first repeat onward is the accelerated five-frame step; the size
    // travels with the signal, so QML has no second copy of it.
    for (const int stepFrames : recorder.ticks()) {
        EXPECT_EQ(stepFrames, 5);
    }

    const std::size_t ticksAtRelease = recorder.ticks().size();
    EXPECT_TRUE(sendKey(target, QEvent::KeyRelease, Qt::Key_QuoteLeft));
    EXPECT_EQ(recorder.released(), 2);
    // Wait past the delay and several intervals: a timer that survived the release would keep
    // the count moving here, which is exactly the leak this contract guards against.
    pumpFor(120 + 4 * 25 + 120);
    EXPECT_EQ(recorder.ticks().size(), ticksAtRelease)
        << "release must stop the repeating timer, not leave it running";
}

} // namespace
} // namespace dvs::ui
