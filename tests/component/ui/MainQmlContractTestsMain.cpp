#include "MainQmlContractHarness.h"

#include <cstdio>

void initializeMainQmlContractResources() {
    Q_INIT_RESOURCE(dvs_ui_qml_resources);
}

namespace {

int g_bindingLoopWarnings = 0;
QtMessageHandler g_previousMessageHandler = nullptr;

void countBindingLoops(const QtMsgType type,
                       const QMessageLogContext& context,
                       const QString& message) {
    if (type == QtWarningMsg && message.contains(QStringLiteral("Binding loop detected"))) {
        ++g_bindingLoopWarnings;
        std::fprintf(stderr, "%s\n", qPrintable(message));
    }
    // Never forward to ourselves: the environment below installs this handler for the whole binary
    // and the per-case counter installs it again, so the saved previous handler can end up being
    // this function - forwarding to it recursed until the stack overflowed inside the witness.
    if (g_previousMessageHandler != nullptr && g_previousMessageHandler != countBindingLoops) {
        g_previousMessageHandler(type, context, message);
    }
}

} // namespace

namespace dvs::ui {

BindingLoopCounter::BindingLoopCounter() {
    g_previousMessageHandler = qInstallMessageHandler(countBindingLoops);
}

BindingLoopCounter::~BindingLoopCounter() {
    qInstallMessageHandler(g_previousMessageHandler);
}

int BindingLoopCounter::count() const {
    return g_bindingLoopWarnings;
}

void BindingLoopEnvironment::SetUp() {
    counter_ = std::make_unique<BindingLoopCounter>();
}

void BindingLoopEnvironment::TearDown() {
    const int loops = counter_ != nullptr ? counter_->count() : -1;
    EXPECT_EQ(loops, 0) << "QML reported a binding loop during this suite; a loop settles the "
                           "layout by recomputation instead of by construction";
}

} // namespace dvs::ui

namespace {

[[maybe_unused]] const bool kBindingLoopEnvironmentRegistered = [] {
    ::testing::AddGlobalTestEnvironment(new dvs::ui::BindingLoopEnvironment);
    return true;
}();

} // namespace

int main(int argumentCount, char* arguments[]) {
    dvs::ui::configureGraphicsBackend();
    QGuiApplication application{argumentCount, arguments};
    initializeMainQmlContractResources();
    // The single Dvs.Ui registration entry: every type name the QML files can reference,
    // registered exactly once for the whole process.
    dvs::ui::registerDvsUiTypes();
    testing::InitGoogleTest(&argumentCount, arguments);
    return RUN_ALL_TESTS();
}
