#include "dvs/ui/JogKeyHandler.h"
#include "dvs/ui/JogStateMachine.h"

#include <QCoreApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QObject>

#include <chrono>
#include <cstdint>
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
    static char applicationName[] = "JogKeyHandlerTests";
    static char* arguments[] = {applicationName, nullptr};
    static QCoreApplication application{argumentCount, arguments};
    static_cast<void>(application);
}

// Signal recorder: plain lambda connections keep this test free of the QtTest dependency.
class DirectionRecorder final {
public:
    explicit DirectionRecorder(JogKeyHandler& handler) {
        QObject::connect(&handler,
                         &JogKeyHandler::jogPressed,
                         &handler,
                         [this](const int direction) { pressed_.push_back(direction); });
        QObject::connect(&handler,
                         &JogKeyHandler::jogReleased,
                         &handler,
                         [this](const int direction) { released_.push_back(direction); });
    }

    [[nodiscard]] const std::vector<int>& pressed() const noexcept {
        return pressed_;
    }

    [[nodiscard]] const std::vector<int>& released() const noexcept {
        return released_;
    }

private:
    std::vector<int> pressed_;
    std::vector<int> released_;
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

// Minimal deterministic jog host: every accepted step is presented immediately, so the walk's
// own pacing (not the presentation lead) decides what is submitted.
class FastJogHost final : public JogStateMachine::Host {
public:
    std::int64_t displayed = 10;
    std::int64_t frameCount = 100;
    int framesPerSecond = 30;
    std::vector<std::int64_t> submittedSteps;

    [[nodiscard]] bool submitJogStep(const std::int64_t delta) override {
        submittedSteps.push_back(delta);
        displayed += delta;
        return true;
    }

    [[nodiscard]] std::int64_t jogDisplayedFrame() const override {
        return displayed;
    }

    [[nodiscard]] std::int64_t jogFrameCount() const override {
        return frameCount;
    }

    [[nodiscard]] int jogFramesPerSecond() const override {
        return framesPerSecond;
    }

    [[nodiscard]] bool canJogToward(const std::int64_t) const override {
        return true;
    }
};

[[nodiscard]] JogStateMachine::SteadyClockTime atMilliseconds(const std::int64_t milliseconds) {
    return JogStateMachine::SteadyClockTime{} + std::chrono::milliseconds{milliseconds};
}

class JogKeyHandlerTests : public testing::Test {
protected:
    void SetUp() override {
        ensureCoreApplication();
    }

    static void armHandler(JogKeyHandler& handler, QObject& target) {
        handler.setWindow(&target);
        handler.setEnabled(true);
        handler.setForwardEnabled(true);
        handler.setBackwardEnabled(true);
    }
};

TEST_F(JogKeyHandlerTests, BareFrameKeysMapToDirectionsAndAreConsumed) {
    QObject target;
    JogKeyHandler handler;
    armHandler(handler, target);
    DirectionRecorder recorder{handler};

    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_Left));
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_Right));
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_A));
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_D));
    EXPECT_EQ(recorder.pressed(), (std::vector<int>{-1, 1, -1, 1}));
}

TEST_F(JogKeyHandlerTests, ReleaseCompletesTheHoldAndRepeatPressesAreSuppressed) {
    QObject target;
    JogKeyHandler handler;
    armHandler(handler, target);
    DirectionRecorder recorder{handler};

    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_Right));
    // OS auto-repeat: consumed, but it must never re-trigger a jog start.
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier, true));
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier, true));
    EXPECT_EQ(recorder.pressed().size(), 1U);
    // A repeat's synthetic release does not end the hold either.
    EXPECT_TRUE(sendKey(target, QEvent::KeyRelease, Qt::Key_Right, Qt::NoModifier, true));
    EXPECT_TRUE(recorder.released().empty());

    EXPECT_TRUE(sendKey(target, QEvent::KeyRelease, Qt::Key_Right));
    EXPECT_EQ(recorder.released(), (std::vector<int>{1}));
}

// D-044: Left and A are the same product gesture - one frame back - so both must feed one jog
// state machine with the same transitions. The machine's non-idle phase is exactly what the jog
// HUD and the Esc cancel are gated on, which makes identical phases here identical HUD/Esc
// behaviour; a second accelerated handler owning one of the keys is the split D-044 forbids.
TEST_F(JogKeyHandlerTests, ArrowAndLetterKeysDriveTheSameJogTransitions) {
    struct Observation {
        bool activeAfterPress = false;
        std::int64_t direction = 0;
        std::vector<int> phases;
        std::vector<std::int64_t> steps;
        std::size_t stepsAtRelease = 0;
        bool steppedAfterRelease = false;
    };

    const auto holdKey = [this](const int key) {
        QObject target;
        JogKeyHandler handler;
        armHandler(handler, target);
        FastJogHost host;
        JogStateMachine jog{host};
        QObject::connect(&handler,
                         &JogKeyHandler::jogPressed,
                         &handler,
                         [&jog](const int direction) { jog.press(direction, atMilliseconds(0)); });
        QObject::connect(
            &handler, &JogKeyHandler::jogReleased, &handler, [&jog](const int) { jog.release(); });

        Observation observation;
        EXPECT_TRUE(sendKey(target, QEvent::KeyPress, key));
        observation.activeAfterPress = jog.phase() != JogStateMachine::Phase::Idle;
        observation.direction = jog.direction();
        observation.phases.push_back(static_cast<int>(jog.phase()));

        // The injected clock, not wall time, drives both runs: below the hold threshold, at it,
        // then through the walk and past the acceleration threshold.
        jog.poll(atMilliseconds(JogStateMachine::kHoldThreshold.count() - 1));
        observation.phases.push_back(static_cast<int>(jog.phase()));
        jog.poll(atMilliseconds(JogStateMachine::kHoldThreshold.count()));
        observation.phases.push_back(static_cast<int>(jog.phase()));
        const std::int64_t walkEnd = JogStateMachine::kHoldThreshold.count() +
                                     JogStateMachine::kAccelerationThreshold.count() + 200;
        for (std::int64_t milliseconds = JogStateMachine::kHoldThreshold.count() + 8;
             milliseconds <= walkEnd;
             milliseconds += 8) {
            jog.poll(atMilliseconds(milliseconds));
        }
        observation.phases.push_back(static_cast<int>(jog.phase()));
        observation.steps = host.submittedSteps;

        EXPECT_TRUE(sendKey(target, QEvent::KeyRelease, key));
        observation.phases.push_back(static_cast<int>(jog.phase()));
        observation.stepsAtRelease = host.submittedSteps.size();
        for (std::int64_t milliseconds = walkEnd + 8; milliseconds <= walkEnd + 200;
             milliseconds += 8) {
            jog.poll(atMilliseconds(milliseconds));
        }
        observation.steppedAfterRelease = host.submittedSteps.size() != observation.stepsAtRelease;
        return observation;
    };

    const Observation arrow = holdKey(Qt::Key_Left);
    const Observation letter = holdKey(Qt::Key_A);
    EXPECT_TRUE(arrow.activeAfterPress);
    EXPECT_TRUE(letter.activeAfterPress);
    EXPECT_EQ(arrow.direction, -1);
    EXPECT_EQ(letter.direction, -1);
    EXPECT_EQ(arrow.phases, letter.phases);
    EXPECT_EQ(arrow.steps, letter.steps);
    EXPECT_FALSE(arrow.steps.empty());
    EXPECT_FALSE(arrow.steppedAfterRelease);
    EXPECT_FALSE(letter.steppedAfterRelease);
}

TEST_F(JogKeyHandlerTests, DisabledHandlerPassesEveryKeyThrough) {
    QObject target;
    JogKeyHandler handler;
    handler.setWindow(&target);
    handler.setEnabled(false);
    handler.setForwardEnabled(true);
    handler.setBackwardEnabled(true);
    DirectionRecorder recorder{handler};

    EXPECT_FALSE(sendKey(target, QEvent::KeyPress, Qt::Key_Left));
    EXPECT_FALSE(sendKey(target, QEvent::KeyRelease, Qt::Key_Left));
    EXPECT_TRUE(recorder.pressed().empty());
}

TEST_F(JogKeyHandlerTests, DirectionGatePassesDisabledDirectionsThrough) {
    QObject target;
    JogKeyHandler handler;
    handler.setWindow(&target);
    handler.setEnabled(true);
    handler.setForwardEnabled(true);
    handler.setBackwardEnabled(false);
    DirectionRecorder recorder{handler};

    EXPECT_FALSE(sendKey(target, QEvent::KeyPress, Qt::Key_Left));
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_Right));
    EXPECT_EQ(recorder.pressed(), (std::vector<int>{1}));
}

TEST_F(JogKeyHandlerTests, ModifiedKeysAreNotJogKeys) {
    QObject target;
    JogKeyHandler handler;
    armHandler(handler, target);
    DirectionRecorder recorder{handler};

    // Shift+Left is the five-frame step, Ctrl+Right the one-second step: untouched.
    EXPECT_FALSE(sendKey(target, QEvent::KeyPress, Qt::Key_Left, Qt::ShiftModifier));
    EXPECT_FALSE(sendKey(target, QEvent::KeyPress, Qt::Key_Right, Qt::ControlModifier));
    EXPECT_TRUE(recorder.pressed().empty());
}

TEST_F(JogKeyHandlerTests, PlayerPresetAliasesOnlyMapWhenEnabled) {
    QObject target;
    JogKeyHandler handler;
    armHandler(handler, target);
    DirectionRecorder recorder{handler};

    EXPECT_FALSE(sendKey(target, QEvent::KeyPress, Qt::Key_Comma));
    EXPECT_FALSE(sendKey(target, QEvent::KeyPress, Qt::Key_Period));
    EXPECT_TRUE(recorder.pressed().empty());

    handler.setPlayerPresetKeys(true);
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_Comma));
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_Period));
    EXPECT_EQ(recorder.pressed(), (std::vector<int>{-1, 1}));
}

TEST_F(JogKeyHandlerTests, WindowDeactivationReleasesHeldKeys) {
    QObject target;
    JogKeyHandler handler;
    armHandler(handler, target);
    DirectionRecorder recorder{handler};

    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_Left));
    QEvent deactivate{QEvent::WindowDeactivate};
    static_cast<void>(QCoreApplication::sendEvent(&target, &deactivate));
    QCoreApplication::processEvents();
    EXPECT_EQ(recorder.released(), (std::vector<int>{-1}));

    // The stale physical release after focus loss is not owned anymore: pass it through.
    EXPECT_FALSE(sendKey(target, QEvent::KeyRelease, Qt::Key_Left));
    EXPECT_EQ(recorder.released().size(), 1U);
}

TEST_F(JogKeyHandlerTests, DisablingReleasesHeldKeys) {
    QObject target;
    JogKeyHandler handler;
    armHandler(handler, target);
    DirectionRecorder recorder{handler};

    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_A));
    handler.setEnabled(false);
    EXPECT_EQ(recorder.released(), (std::vector<int>{-1}));
}

// A staggered multi-key hold of one direction must survive until the last key of that direction
// is up: the consumer owns a single jog slot, so an early release would stop a walk the user is
// still holding down.
TEST_F(JogKeyHandlerTests, StaggeredMultiKeyReleaseKeepsTheWalkUntilTheLastKeyOfTheDirection) {
    QObject target;
    JogKeyHandler handler;
    armHandler(handler, target);
    DirectionRecorder recorder{handler};

    // A and Left both drive the backward walk.
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_A));
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_Left));
    EXPECT_EQ(recorder.pressed(), (std::vector<int>{-1, -1}));

    // Releasing one of them leaves the other held: no release may be emitted.
    EXPECT_TRUE(sendKey(target, QEvent::KeyRelease, Qt::Key_A));
    EXPECT_TRUE(recorder.released().empty());

    // The last key of the direction ends the walk exactly once.
    EXPECT_TRUE(sendKey(target, QEvent::KeyRelease, Qt::Key_Left));
    EXPECT_EQ(recorder.released(), (std::vector<int>{-1}));
}

// The opposite direction is a separate slot: pressing it while another direction is held starts
// the new walk (the documented behaviour), and the staggered release of the first direction must
// not end the new one.
TEST_F(JogKeyHandlerTests, OppositeDirectionPressThenStaggeredReleaseOfTheOldDirection) {
    QObject target;
    JogKeyHandler handler;
    armHandler(handler, target);
    DirectionRecorder recorder{handler};

    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_A));
    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_Right));
    EXPECT_EQ(recorder.pressed(), (std::vector<int>{-1, 1}));

    // Releasing the old direction's only key ends that slot, not the new walk.
    EXPECT_TRUE(sendKey(target, QEvent::KeyRelease, Qt::Key_A));
    EXPECT_EQ(recorder.released(), (std::vector<int>{-1}));

    EXPECT_TRUE(sendKey(target, QEvent::KeyRelease, Qt::Key_Right));
    EXPECT_EQ(recorder.released(), (std::vector<int>{-1, 1}));
}

TEST_F(JogKeyHandlerTests, OnlyTheWatchedWindowIsFiltered) {
    QObject target;
    JogKeyHandler handler;
    QObject other;
    armHandler(handler, target);
    DirectionRecorder recorder{handler};

    EXPECT_FALSE(sendKey(other, QEvent::KeyPress, Qt::Key_Left));
    EXPECT_TRUE(recorder.pressed().empty());

    EXPECT_TRUE(sendKey(target, QEvent::KeyPress, Qt::Key_Left));
    EXPECT_EQ(recorder.pressed().size(), 1U);
}

} // namespace
} // namespace dvs::ui
