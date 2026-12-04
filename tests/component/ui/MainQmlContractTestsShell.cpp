#include "MainQmlContractHarness.h"

namespace dvs::ui {

// The real inspector's Repeater consumes [label, value] pairs. A bare label string
// is indexable too, but silently renders its first two characters instead of the ratio.
TEST(MainQmlContractTests, PairMetricsMismatchRowPreservesPolicyAndPercentage) {
    WorkspaceHarness harness;
    harness.shell->setInspectorVisible(true);
    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::Difference);
    ASSERT_TRUE(harness.create()) << harness.error;
    auto* const inspector = harness.root->findChild<QQuickItem*>(QStringLiteral("tabbedInspector"));
    ASSERT_NE(inspector, nullptr);
    auto* const readout = inspector->findChild<QQuickItem*>(QStringLiteral("metricsReadoutBlock"));
    ASSERT_NE(readout, nullptr);
    QJSValue inspectorObject = harness.engine.newQObject(inspector);
    QJSValue rowsFunction = inspectorObject.property(QStringLiteral("metricsRows"));
    ASSERT_TRUE(rowsFunction.isCallable());

    struct RatioCase {
        double ratio;
        const char* text;
    };
    // Zero keeps the existing small-percentage convention; this fix only restores the
    // missing pair. The repeated 25% case also rejects a stale value after changing samples.
    const std::array<RatioCase, 6U> cases{{
        {0.25, "25.00%"},
        {0.0, "< 0.01%"},
        {0.00005, "< 0.01%"},
        {0.0001, "0.01%"},
        {1.0, "100.00%"},
        {0.25, "25.00%"},
    }};
    const QStringList policies{
        QStringLiteral("亮度"), QStringLiteral("任一通道"), QStringLiteral("全部通道")};
    const std::array<int, 3U> thresholds{0, 16, 255};
    for (int policy = 0; policy < 3; ++policy) {
        for (const RatioCase& sample : cases) {
            const int threshold = thresholds[static_cast<std::size_t>(policy)];
            const QVariantMap metrics{
                {QStringLiteral("available"), true},
                {QStringLiteral("errorKey"), QString{}},
                {QStringLiteral("hasCurrentSample"), true},
                {QStringLiteral("currentComparable"), true},
                {QStringLiteral("metricId"), QStringLiteral("cpu-rgb-absolute-v1")},
                {QStringLiteral("thresholdPolicy"), policy},
                {QStringLiteral("threshold"), threshold},
                {QStringLiteral("currentMae"), 2.0},
                {QStringLiteral("currentMse"), 4.0},
                {QStringLiteral("currentPsnrDb"), 42.11},
                {QStringLiteral("currentMaxAbsError"), 8.0},
                {QStringLiteral("currentMismatchRatio"), sample.ratio},
                {QStringLiteral("currentMismatchPixels"), sample.ratio * 1'000'000.0},
                {QStringLiteral("currentPixelCount"), 1'000'000},
            };
            ASSERT_TRUE(inspector->setProperty("metrics", metrics));
            harness.settle();
            const QJSValue rows = rowsFunction.callWithInstance(inspectorObject);
            ASSERT_TRUE(rows.isArray());
            ASSERT_EQ(rows.property(QStringLiteral("length")).toInt(), 7);
            const QJSValue row = rows.property(4U);
            ASSERT_TRUE(row.isArray());
            ASSERT_EQ(row.property(QStringLiteral("length")).toInt(), 2);
            const QString expectedLabel =
                QStringLiteral("坏点占比（%1 ≥ 阈值 %2）").arg(policies[policy]).arg(threshold);
            EXPECT_EQ(row.property(0U).toString(), expectedLabel);
            EXPECT_EQ(row.property(1U).toString(), QString::fromLatin1(sample.text));

            // Inspect the actual delegate's two labels too, so a correct helper result
            // cannot hide a broken model-to-text connection.
            int matchedRows = 0;
            QList<QQuickItem*> pending{readout};
            while (!pending.isEmpty()) {
                QQuickItem* const object = pending.takeLast();
                pending.append(object->childItems());
                if (object->property("text").toString() != expectedLabel) {
                    continue;
                }
                ASSERT_NE(object->parentItem(), nullptr);
                QStringList siblingTexts;
                for (QQuickItem* sibling : object->parentItem()->childItems()) {
                    if (sibling->property("text").isValid()) {
                        siblingTexts.push_back(sibling->property("text").toString());
                    }
                }
                EXPECT_EQ(siblingTexts,
                          (QStringList{expectedLabel, QString::fromLatin1(sample.text)}));
                ++matchedRows;
            }
            EXPECT_EQ(matchedRows, 1);
        }
    }
}

// Instantiate only the real inspector item: no Main window, media service or rendered pixels.
TEST(MainQmlContractTests, PairMetricsScopeNoteExplainsSampleSpaceAndWraps) {
    QQmlEngine engine;
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/TabbedInspector.qml")}};
    const QVariantMap properties{
        {QStringLiteral("controller"),
         QVariantMap{{QStringLiteral("alignmentMode"), 0},
                     {QStringLiteral("activePairTimeInfo"), QVariantMap{}},
                     {QStringLiteral("currentInexactReason"), QString{}},
                     {QStringLiteral("sources"), QVariantList{}},
                     {QStringLiteral("dropFrameTimecodeAvailable"), false},
                     {QStringLiteral("alignmentTimelineMarkerOverflowCount"), 0},
                     {QStringLiteral("sourceMediaInfo"), QVariantList{}}}},
        {QStringLiteral("preferences"),
         QVariantMap{{QStringLiteral("differenceMetric"), 0},
                     {QStringLiteral("differenceGain"), 0},
                     {QStringLiteral("differenceFilter"), 0},
                     {QStringLiteral("oscMode"), 0}}},
        {QStringLiteral("session"), QVariantMap{}},
        {QStringLiteral("metrics"),
         QVariantMap{{QStringLiteral("available"), true},
                     {QStringLiteral("errorKey"), QString{}},
                     {QStringLiteral("hasCurrentSample"), false},
                     {QStringLiteral("sampling"), false},
                     {QStringLiteral("metricId"), QStringLiteral("cpu-rgb-absolute-v1")}}},
        {QStringLiteral("borderColor"), QColor{Qt::gray}},
        {QStringLiteral("primaryTextColor"), QColor{Qt::white}},
        {QStringLiteral("mutedTextColor"), QColor{Qt::gray}},
        {QStringLiteral("singleMode"), false},
        {QStringLiteral("sourceCount"), 2},
        {QStringLiteral("wipeMode"), false},
        {QStringLiteral("differenceMode"), true},
        {QStringLiteral("analysisGridMode"), false},
        {QStringLiteral("differenceEdges"), QVariantList{}},
        {QStringLiteral("sourceIdentities"), QVariantList{}},
        {QStringLiteral("differenceEdge"), 0},
        {QStringLiteral("referenceSourceIndex"), 0},
        {QStringLiteral("differenceThresholdEnabled"), false},
        {QStringLiteral("differenceThresholdCode"), 0},
        {QStringLiteral("differenceThresholdPolicy"), 1},
        {QStringLiteral("wipePosition"), 0.5},
        {QStringLiteral("roiEnabled"), false},
        {QStringLiteral("graphicsReady"), false},
        {QStringLiteral("dropFrameTimecode"), false},
        {QStringLiteral("currentFrame"), 0},
        {QStringLiteral("inFrame"), -1},
        {QStringLiteral("outFrame"), -1},
        {QStringLiteral("rangePlaybackActive"), false},
        {QStringLiteral("width"), 300},
        {QStringLiteral("height"), 1200},
    };
    const std::unique_ptr<QObject> root{component.createWithInitialProperties(properties)};
    ASSERT_NE(root, nullptr) << componentErrors(component);
    auto* const note = root->findChild<QQuickItem*>(QStringLiteral("metricsScopeNote"));
    ASSERT_NE(note, nullptr);
    EXPECT_EQ(note->window(), nullptr);
    EXPECT_TRUE(note->isVisible());
    EXPECT_EQ(note->property("text").toString(),
              QStringLiteral("解码转换后的全帧 RGBA8 RGB 值（忽略 Alpha），非原始码值；"
                             "10 位输入也按 8 位统计。ROI、视图缩放、显示旋转／重采样及"
                             "显示增益不改变统计，不等同当前屏幕差异。"));
    QQuickItem* const column = note->parentItem();
    ASSERT_NE(column, nullptr);
    // Probe the metrics column directly so this remains windowless. These are component
    // geometry checks, not a native inspector screenshot or a full-window resize acceptance.
    for (const qreal width : {252.0, 332.0, 252.0}) {
        column->setWidth(width);
        ASSERT_TRUE(QMetaObject::invokeMethod(note, "forceLayout"));
        ASSERT_TRUE(QMetaObject::invokeMethod(column, "forceLayout"));
        QCoreApplication::processEvents();
        EXPECT_DOUBLE_EQ(note->width(), width);
        EXPECT_GT(note->height(), 22.0);
        EXPECT_LE(note->property("contentWidth").toReal(), width + 1.0);
        EXPECT_GE(note->height(), note->property("contentHeight").toReal());
        EXPECT_GE(column->implicitHeight(), note->y() + note->height());
    }
}

// Legend swatches must follow the same semantic mapping as the timeline, never color-name prose.
TEST(MainQmlContractTests, TimelineMarkerLegendUsesThemeColorsAndWraps) {
    QQmlEngine engine;
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/TabbedInspector.qml")}};
    const QVariantMap properties{
        {QStringLiteral("controller"),
         QVariantMap{{QStringLiteral("alignmentMode"), 0},
                     {QStringLiteral("activePairTimeInfo"), QVariantMap{}},
                     {QStringLiteral("currentInexactReason"), QString{}},
                     {QStringLiteral("sources"), QVariantList{}},
                     {QStringLiteral("dropFrameTimecodeAvailable"), false},
                     {QStringLiteral("alignmentTimelineMarkerOverflowCount"), 2},
                     {QStringLiteral("sourceMediaInfo"), QVariantList{}}}},
        {QStringLiteral("preferences"),
         QVariantMap{{QStringLiteral("differenceMetric"), 0},
                     {QStringLiteral("differenceGain"), 0},
                     {QStringLiteral("differenceFilter"), 0},
                     {QStringLiteral("oscMode"), 0}}},
        {QStringLiteral("session"), QVariantMap{}},
        {QStringLiteral("metrics"),
         QVariantMap{{QStringLiteral("available"), true},
                     {QStringLiteral("errorKey"), QString{}},
                     {QStringLiteral("hasCurrentSample"), false},
                     {QStringLiteral("sampling"), false},
                     {QStringLiteral("metricId"), QStringLiteral("cpu-rgb-absolute-v1")}}},
        {QStringLiteral("borderColor"), QColor{Qt::gray}},
        {QStringLiteral("primaryTextColor"), QColor{Qt::white}},
        {QStringLiteral("mutedTextColor"), QColor{Qt::gray}},
        {QStringLiteral("singleMode"), false},
        {QStringLiteral("sourceCount"), 2},
        {QStringLiteral("wipeMode"), false},
        {QStringLiteral("differenceMode"), true},
        {QStringLiteral("analysisGridMode"), false},
        {QStringLiteral("differenceEdges"), QVariantList{}},
        {QStringLiteral("sourceIdentities"), QVariantList{}},
        {QStringLiteral("differenceEdge"), 0},
        {QStringLiteral("referenceSourceIndex"), 0},
        {QStringLiteral("differenceThresholdEnabled"), false},
        {QStringLiteral("differenceThresholdCode"), 0},
        {QStringLiteral("differenceThresholdPolicy"), 1},
        {QStringLiteral("wipePosition"), 0.5},
        {QStringLiteral("roiEnabled"), false},
        {QStringLiteral("graphicsReady"), false},
        {QStringLiteral("dropFrameTimecode"), false},
        {QStringLiteral("currentFrame"), 0},
        {QStringLiteral("inFrame"), -1},
        {QStringLiteral("outFrame"), -1},
        {QStringLiteral("rangePlaybackActive"), false},
        {QStringLiteral("width"), 300},
        {QStringLiteral("height"), 760},
    };
    const std::unique_ptr<QObject> root{component.createWithInitialProperties(properties)};
    ASSERT_NE(root, nullptr) << componentErrors(component);
    auto* const tabs = root->findChild<QQuickItem*>(QStringLiteral("inspectorTabBar"));
    ASSERT_NE(tabs, nullptr);
    tabs->setProperty("currentIndex", 1);
    auto* const legend = root->findChild<QQuickItem*>(QStringLiteral("timelineMarkerLegend"));
    auto* const note = root->findChild<QQuickItem*>(QStringLiteral("timelineMarkerLegendNote"));
    auto* const overflow = root->findChild<QQuickItem*>(QStringLiteral("markerOverflowNotice"));
    ASSERT_NE(legend, nullptr);
    ASSERT_NE(note, nullptr);
    ASSERT_NE(overflow, nullptr);
    EXPECT_TRUE(legend->isVisible());
    EXPECT_EQ(note->property("text").toString(),
              QStringLiteral("低置信度、待复核和已拒绝区间共用中性色；"
                             "悬停时间轴标记可查看类型与置信度。"));

    QQmlComponent themeProbe{&engine};
    themeProbe.setData(R"qml(
        import QtQuick
        import "qrc:/qml/VcsTheme.js" as Theme
        QtObject {
            property color neutral: Theme.markerOther
            function markerColor(kind) { return Theme.timelineMarkerColor(kind); }
        }
    )qml",
                       QUrl{});
    const std::unique_ptr<QObject> theme{themeProbe.create()};
    ASSERT_NE(theme, nullptr) << componentErrors(themeProbe);
    for (const QString& kind : {QStringLiteral("low-confidence"),
                                QStringLiteral("review-segment"),
                                QStringLiteral("rejected-segment")}) {
        QVariant actualColor;
        ASSERT_TRUE(QMetaObject::invokeMethod(theme.get(),
                                              "markerColor",
                                              Q_RETURN_ARG(QVariant, actualColor),
                                              Q_ARG(QVariant, kind)));
        EXPECT_EQ(QColor{actualColor.toString()}, theme->property("neutral").value<QColor>());
    }
    const std::array<std::pair<QString, QString>, 5> entries{{
        {QStringLiteral("missing"), QStringLiteral("缺失")},
        {QStringLiteral("duplicate"), QStringLiteral("重复")},
        {QStringLiteral("extra"), QStringLiteral("多余")},
        {QStringLiteral("anchor"), QStringLiteral("锚点")},
        {QStringLiteral("low-confidence"), QStringLiteral("低置信度")},
    }};
    auto* const repeater =
        legend->findChild<QObject*>(QStringLiteral("timelineMarkerLegendEntries"));
    ASSERT_NE(repeater, nullptr);
    EXPECT_EQ(repeater->property("count").toInt(), static_cast<int>(entries.size()));
    QQuickItem* const column = legend->parentItem();
    ASSERT_NE(column, nullptr);
    // Resize the real panel, including a return to the minimum size. No Main or renderer is used.
    for (const qreal width : {300.0, 380.0, 300.0}) {
        root->setProperty("width", width);
        QCoreApplication::processEvents();
        ASSERT_TRUE(QMetaObject::invokeMethod(legend, "forceLayout"));
        ASSERT_TRUE(QMetaObject::invokeMethod(note, "forceLayout"));
        ASSERT_TRUE(QMetaObject::invokeMethod(column, "forceLayout"));
        EXPECT_DOUBLE_EQ(legend->width(), width - 28.0);
        int entryIndex = 0;
        for (const auto& [kind, labelText] : entries) {
            SCOPED_TRACE(kind.toStdString());
            QQuickItem* entry = nullptr;
            ASSERT_TRUE(QMetaObject::invokeMethod(
                repeater, "itemAt", Q_RETURN_ARG(QQuickItem*, entry), Q_ARG(int, entryIndex)));
            ++entryIndex;
            ASSERT_NE(entry, nullptr);
            auto* const swatch =
                entry->findChild<QQuickItem*>(QStringLiteral("timelineMarkerLegendSwatch-") + kind);
            auto* const label =
                entry->findChild<QQuickItem*>(QStringLiteral("timelineMarkerLegendLabel-") + kind);
            ASSERT_NE(swatch, nullptr);
            ASSERT_NE(label, nullptr);
            QVariant expectedColor;
            ASSERT_TRUE(QMetaObject::invokeMethod(theme.get(),
                                                  "markerColor",
                                                  Q_RETURN_ARG(QVariant, expectedColor),
                                                  Q_ARG(QVariant, kind)));
            EXPECT_EQ(swatch->property("color").value<QColor>(), QColor{expectedColor.toString()});
            EXPECT_EQ(label->property("text").toString(), labelText);
            EXPECT_TRUE(swatch->isVisible());
            EXPECT_TRUE(label->isVisible());
            EXPECT_GT(label->width(), 0.0);
            EXPECT_GT(label->height(), 0.0);
            EXPECT_GE(swatch->width(), 8.0);
            EXPECT_GE(swatch->height(), 8.0);
            EXPECT_GE(entry->x(), 0.0);
            EXPECT_LE(entry->x() + entry->width(), legend->width());
            EXPECT_LE(label->x() + label->width(), entry->width());
            EXPECT_GE(legend->height(), entry->y() + entry->height());
        }
        EXPECT_GE(note->y(), legend->y() + legend->height());
        EXPECT_LE(note->property("contentWidth").toReal(), note->width() + 1.0);
        EXPECT_GE(note->height(), note->property("contentHeight").toReal());
        EXPECT_TRUE(overflow->isVisible());
        EXPECT_GE(overflow->y(), note->y() + note->height());
    }
}

TEST(MainQmlContractTests, TimingDiagnosticsCardRendersInReviewTabWhenProvided) {
    QQmlEngine engine;
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/TabbedInspector.qml")}};

    QQmlComponent mockProbe{&engine};
    mockProbe.setData(R"qml(
        import QtQuick
        QtObject {
            property bool hasActivePlayback: true
            property int sessionEpoch: 1
            // The publication gap counter deliberately disagrees with the player skip counter.
            property int skippedFrameSetCount: 17
            property bool hasDecodeSamples: false
            property bool hasRenderScheduleSamples: false
            property bool hasDrawToAckSamples: false
            property string decodeLatencyP95Text: hasDecodeSamples ? "12.5" : "—"
            property double decodeLatencyMaxMs: 25.0
            property string renderScheduleP95Text: hasRenderScheduleSamples ? "≤1234.6" : "—"
            property double renderScheduleMaxMs: 3.4
            property string drawToAckP95Text: hasDrawToAckSamples ? "0.0" : "—"
            property double drawToAckMaxMs: 0.0
            property string systemPresentationStatus: "可用 (Flip Model)"
            property string driverKind: "Hardware"
            property bool isIndirectDisplayWarning: false
        }
    )qml",
                      QUrl{});
    const std::unique_ptr<QObject> mockDiag{mockProbe.create()};
    ASSERT_NE(mockDiag, nullptr) << componentErrors(mockProbe);
    QQmlComponent catalogComponent{&engine,
                                   QUrl{QStringLiteral("qrc:/qml/ReviewMessageCatalog.qml")}};
    const std::unique_ptr<QObject> catalog{catalogComponent.create()};
    ASSERT_NE(catalog, nullptr) << componentErrors(catalogComponent);

    const QVariantMap properties{
        {QStringLiteral("controller"),
         QVariantMap{{QStringLiteral("alignmentMode"), 0},
                     {QStringLiteral("sessionEpoch"), 1},
                     {QStringLiteral("playbackRunPresentedFrames"), 0},
                     {QStringLiteral("playbackRunSkippedFrameSets"), 0},
                     {QStringLiteral("activePairTimeInfo"), QVariantMap{}},
                     {QStringLiteral("currentInexactReason"), QString{}},
                     {QStringLiteral("sources"), QVariantList{}},
                     {QStringLiteral("dropFrameTimecodeAvailable"), false},
                     {QStringLiteral("alignmentTimelineMarkerOverflowCount"), 0},
                     {QStringLiteral("sourceMediaInfo"), QVariantList{}}}},
        {QStringLiteral("preferences"),
         QVariantMap{{QStringLiteral("differenceMetric"), 0},
                     {QStringLiteral("differenceGain"), 0},
                     {QStringLiteral("differenceFilter"), 0},
                     {QStringLiteral("oscMode"), 0}}},
        {QStringLiteral("session"), QVariantMap{}},
        {QStringLiteral("metrics"), QVariantMap{}},
        {QStringLiteral("timingDiagnostics"), QVariant::fromValue(mockDiag.get())},
        {QStringLiteral("messageCatalog"), QVariant::fromValue(catalog.get())},
        {QStringLiteral("borderColor"), QColor{Qt::gray}},
        {QStringLiteral("primaryTextColor"), QColor{Qt::white}},
        {QStringLiteral("mutedTextColor"), QColor{Qt::gray}},
        {QStringLiteral("singleMode"), false},
        {QStringLiteral("sourceCount"), 2},
        {QStringLiteral("wipeMode"), false},
        {QStringLiteral("differenceMode"), true},
        {QStringLiteral("analysisGridMode"), false},
        {QStringLiteral("differenceEdges"), QVariantList{}},
        {QStringLiteral("sourceIdentities"), QVariantList{}},
        {QStringLiteral("differenceEdge"), 0},
        {QStringLiteral("referenceSourceIndex"), 0},
        {QStringLiteral("differenceThresholdEnabled"), false},
        {QStringLiteral("differenceThresholdCode"), 0},
        {QStringLiteral("differenceThresholdPolicy"), 1},
        {QStringLiteral("wipePosition"), 0.5},
        {QStringLiteral("roiEnabled"), false},
        {QStringLiteral("graphicsReady"), false},
        {QStringLiteral("dropFrameTimecode"), false},
        {QStringLiteral("currentFrame"), 0},
        {QStringLiteral("inFrame"), -1},
        {QStringLiteral("outFrame"), -1},
        {QStringLiteral("rangePlaybackActive"), false},
        {QStringLiteral("width"), 320},
        {QStringLiteral("height"), 800},
    };
    const std::unique_ptr<QObject> root{component.createWithInitialProperties(properties)};
    ASSERT_NE(root, nullptr) << componentErrors(component);
    auto* const tabs = root->findChild<QQuickItem*>(QStringLiteral("inspectorTabBar"));
    ASSERT_NE(tabs, nullptr);
    tabs->setProperty("currentIndex", 1);

    auto* const card = root->findChild<QQuickItem*>(QStringLiteral("timingDiagnosticsCard"));
    ASSERT_NE(card, nullptr);
    EXPECT_TRUE(card->isVisible());
    auto* const badge = root->findChild<QQuickItem*>(QStringLiteral("timingDroppedFramesBadge"));
    ASSERT_NE(badge, nullptr);
    EXPECT_TRUE(badge->isVisible());
    auto* const skip = root->findChild<QQuickItem*>(QStringLiteral("timingSkippedFrameSetsText"));
    auto* const decode = root->findChild<QQuickItem*>(QStringLiteral("timingDecodeLatencyText"));
    auto* const schedule =
        root->findChild<QQuickItem*>(QStringLiteral("timingRenderScheduleLatencyText"));
    auto* const draw = root->findChild<QQuickItem*>(QStringLiteral("timingDrawToAckLatencyText"));
    ASSERT_NE(skip, nullptr);
    ASSERT_NE(decode, nullptr);
    ASSERT_NE(schedule, nullptr);
    ASSERT_NE(draw, nullptr);
    EXPECT_EQ(skip->property("text").toString(), QStringLiteral("尚无播放样本"));
    EXPECT_EQ(skip->property("color").value<QColor>(), QColor{Qt::gray});
    EXPECT_EQ(decode->property("text").toString(), QStringLiteral("—"));
    EXPECT_EQ(schedule->property("text").toString(), QStringLiteral("—"));
    EXPECT_EQ(draw->property("text").toString(), QStringLiteral("—"));

    auto playback = properties.value(QStringLiteral("controller")).toMap();
    playback[QStringLiteral("playbackRunPresentedFrames")] = 1;
    ASSERT_TRUE(root->setProperty("controller", playback));
    EXPECT_EQ(skip->property("text").toString(), QStringLiteral("0 组"));
    const auto measuredColor = skip->property("color").value<QColor>();
    EXPECT_NE(measuredColor, QColor{Qt::gray});
    playback[QStringLiteral("playbackRunSkippedFrameSets")] = 3;
    ASSERT_TRUE(root->setProperty("controller", playback));
    EXPECT_EQ(skip->property("text").toString(), QStringLiteral("3 组"));
    EXPECT_NE(skip->property("color").value<QColor>(), measuredColor);

    ASSERT_TRUE(mockDiag->setProperty("hasDecodeSamples", true));
    ASSERT_TRUE(mockDiag->setProperty("hasDrawToAckSamples", true));
    auto* const decodeMax =
        card->findChild<QQuickItem*>(QStringLiteral("timingDecodeLatencyMaxText"));
    auto* const scheduleMax =
        card->findChild<QQuickItem*>(QStringLiteral("timingRenderScheduleLatencyMaxText"));
    auto* const drawMax =
        card->findChild<QQuickItem*>(QStringLiteral("timingDrawToAckLatencyMaxText"));
    auto* const unitHeader = card->findChild<QQuickItem*>(QStringLiteral("timingUnitHeader"));
    auto* const p95Header = card->findChild<QQuickItem*>(QStringLiteral("timingP95Header"));
    auto* const maxHeader = card->findChild<QQuickItem*>(QStringLiteral("timingMaxHeader"));
    auto* const drawLabel = card->findChild<QQuickItem*>(QStringLiteral("timingDrawLabel"));
    ASSERT_NE(decodeMax, nullptr);
    ASSERT_NE(scheduleMax, nullptr);
    ASSERT_NE(drawMax, nullptr);
    ASSERT_NE(unitHeader, nullptr);
    ASSERT_NE(p95Header, nullptr);
    ASSERT_NE(maxHeader, nullptr);
    ASSERT_NE(drawLabel, nullptr);
    EXPECT_EQ(unitHeader->property("text").toString(), QStringLiteral("耗时（ms）"));
    EXPECT_EQ(p95Header->property("text").toString(), QStringLiteral("P95"));
    EXPECT_EQ(maxHeader->property("text").toString(), QStringLiteral("最大值"));
    EXPECT_EQ(decode->property("text").toString(), QStringLiteral("12.5"));
    EXPECT_EQ(decodeMax->property("text").toString(), QStringLiteral("25.0"));
    EXPECT_EQ(draw->property("text").toString(), QStringLiteral("0.0"));
    EXPECT_EQ(drawMax->property("text").toString(), QStringLiteral("0.0"));
    EXPECT_EQ(schedule->property("text").toString(), QStringLiteral("—"));
    EXPECT_EQ(scheduleMax->property("text").toString(), QStringLiteral("—"));

    auto* const inspector = qobject_cast<QQuickItem*>(root.get());
    ASSERT_NE(inspector, nullptr);
    const auto directory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    QQuickWindow window;
    inspector->setParentItem(window.contentItem());
    if (!directory.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(directory));
        window.resize(320, 800);
        window.show();
    }
    auto* const grid = decode->parentItem();
    ASSERT_NE(grid, nullptr);
    for (const int width : {260, 288, 320}) {
        SCOPED_TRACE(::testing::Message() << "inspector width " << width);
        inspector->setWidth(width);
        ASSERT_TRUE(mockDiag->setProperty("hasRenderScheduleSamples", false));
        QCoreApplication::processEvents();
        grid->ensurePolished();
        const qreal p95Right = p95Header->x() + p95Header->width();
        const qreal maxRight = maxHeader->x() + maxHeader->width();
        ASSERT_TRUE(mockDiag->setProperty("renderScheduleMaxMs", 15000.0));
        ASSERT_TRUE(mockDiag->setProperty("hasRenderScheduleSamples", true));
        grid->ensurePolished();
        EXPECT_EQ(schedule->property("text").toString(), QStringLiteral("≤1234.6"));
        EXPECT_EQ(scheduleMax->property("text").toString(), QStringLiteral("15000.0"));
        EXPECT_GT(p95Header->x(), drawLabel->x() + drawLabel->width());
        EXPECT_GT(maxHeader->x(), p95Right);
        EXPECT_LE(maxRight, grid->width());
        for (auto* value : {decode, schedule, draw, decodeMax, scheduleMax, drawMax}) {
            const bool maximum = value == decodeMax || value == scheduleMax || value == drawMax;
            EXPECT_NEAR(value->x() + value->width(), maximum ? maxRight : p95Right, 0.5);
            EXPECT_EQ(value->property("horizontalAlignment").toInt(), Qt::AlignRight);
            EXPECT_GE(value->width(), value->property("contentWidth").toReal());
            EXPECT_EQ(value->property("lineCount").toInt(), 1);
        }
        if (!directory.isEmpty()) {
            ASSERT_TRUE(mockDiag->setProperty("hasDrawToAckSamples", false));
            EXPECT_EQ(draw->property("text").toString(), QStringLiteral("—"));
            static_cast<void>(window.grabWindow());
            const auto capture = window.grabWindow();
            ASSERT_FALSE(capture.isNull());
            const auto rect = card->mapRectToScene(card->boundingRect());
            const auto pixels =
                QTransform::fromScale(capture.width() / static_cast<qreal>(window.width()),
                                      capture.height() / static_cast<qreal>(window.height()))
                    .mapRect(rect)
                    .toAlignedRect();
            ASSERT_TRUE(capture.rect().contains(pixels));
            ASSERT_TRUE(capture.copy(pixels).save(
                QDir(directory).filePath(QStringLiteral("playback-health-%1.png").arg(width))));
            ASSERT_TRUE(mockDiag->setProperty("hasDrawToAckSamples", true));
        }
    }
    playback[QStringLiteral("sessionEpoch")] = 2;
    ASSERT_TRUE(root->setProperty("controller", playback));
    EXPECT_EQ(decode->property("text").toString(), QStringLiteral("—"));
    EXPECT_EQ(draw->property("text").toString(), QStringLiteral("—"));
    EXPECT_EQ(drawMax->property("text").toString(), QStringLiteral("—"));
    EXPECT_EQ(decodeMax->property("text").toString(), QStringLiteral("—"));
    auto* const liveBadge = root->findChild<QQuickItem*>(QStringLiteral("timingLiveBadge"));
    ASSERT_NE(liveBadge, nullptr);
    EXPECT_TRUE(liveBadge->isVisible());
    inspector->setParentItem(nullptr);
}

TEST(MainQmlContractTests, MapsEveryCurrentMediaErrorAndExcludesDeletedUiDomains) {
    QFile messageCatalog{QStringLiteral(":/qml/ReviewMessageCatalog.qml")};
    ASSERT_TRUE(messageCatalog.open(QIODevice::ReadOnly));
    const QString source = QString::fromUtf8(messageCatalog.readAll());
    constexpr std::array<std::string_view, 28U> kMediaErrorKeys{
        "invalid-argument",
        "invalid-rate",
        "invalid-frame-id",
        "invalid-frame-count",
        "invalid-dimensions",
        "invalid-duration",
        "invalid-media-descriptor",
        "arithmetic-overflow",
        "source-frame-rate-mismatch",
        "source-frame-count-mismatch",
        "source-duration-mismatch",
        "source-resolution-mismatch",
        "source-color-metadata-mismatch",
        "frame-out-of-range",
        "source-missing",
        "source-fingerprint-mismatch",
        "file-io",
        "media-open-failed",
        "media-probe-failed",
        "invalid-cfr-timing",
        "unsupported-codec",
        "unsupported-pixel-format",
        "media-decode-failed",
        "frame-timeline-invalid",
        "frame-budget-exceeded",
        "graphics-unavailable",
        "graphics-device-lost",
        "frame-presentation-timed-out",
    };
    for (const std::string_view key : kMediaErrorKeys) {
        EXPECT_TRUE(
            source.contains(QStringLiteral("case \"") +
                            QString::fromLatin1(key.data(), static_cast<qsizetype>(key.size())) +
                            QStringLiteral("\":")))
            << key;
    }
    for (const QString& removed : {QStringLiteral("clip-out-of-range"),
                                   QStringLiteral("clip-not-found"),
                                   QStringLiteral("export-record-not-found"),
                                   QStringLiteral("duplicate-clip-selection"),
                                   QStringLiteral("invalid-export-mode"),
                                   QStringLiteral("invalid-export-geometry")}) {
        EXPECT_FALSE(source.contains(removed)) << removed.toStdString();
    }
}

TEST(MainQmlContractTests, InstantiatesRootAndSeparatesManualAlignmentStates) {
    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kReady;
    snapshot->playbackState = domain::PlaybackState::kPaused;
    snapshot->displayedFrame = domain::FrameId{0};
    snapshot->canonicalFrameCount = 10U;
    snapshot->sources = {
        application::SessionSourceView{
            .sourceId = 0U,
            .role = domain::ComparisonRole::kReference,
            .displayName = "A",
        },
        application::SessionSourceView{
            .sourceId = 1U,
            .role = domain::ComparisonRole::kPrediction,
            .displayName = "B",
        },
    };
    snapshot->presentedSources = {
        application::PresentedSourceState{
            .sourceId = 0U,
            .sourceFrameId = domain::FrameId{0},
            .matchKind = application::FrameMatchKind::ExactIndex,
        },
        application::PresentedSourceState{
            .sourceId = 1U,
            .sourceFrameId = domain::FrameId{0},
            .matchKind = application::FrameMatchKind::ExactIndex,
        },
    };
    snapshot->manualAlignmentAnchors = {
        application::SourceAlignmentAnchors{
            .sourceId = 1U,
            .anchors =
                {
                    application::ManualAlignmentAnchor{
                        .canonicalFrameId = domain::FrameId{2U},
                        .sourceFrameId = domain::FrameId{3U},
                    },
                },
        },
    };
    std::vector<application::PlaybackCommand> submitted;
    std::vector<application::CommandTerminal> terminals;
    ReviewController controller{
        ReviewController::Dependencies{
            .submit =
                [&submitted](application::PlaybackCommand command) {
                    submitted.push_back(std::move(command));
                    return application::PortSubmitResult::Accepted;
                },
            .snapshot = [snapshot] { return snapshot; },
            .takeCompletedCommands =
                [&terminals] {
                    std::vector<application::CommandTerminal> result = std::move(terminals);
                    terminals.clear();
                    return result;
                },
        },
    };
    ReviewPreferencesController preferences{std::make_shared<ClosedSettingsRepository>()};
    // A persisted three-source-only pair must not make a two-source session black. The
    // preference remains intact for a later third source, while the render-facing state
    // resolves to the valid A/B edge.
    preferences.setViewMode(ReviewPreferencesController::ViewMode::Wipe);
    preferences.setDifferenceEdge(ReviewPreferencesController::DifferenceEdge::Edge0And2);
    ReviewShellController shell{controller, preferences};
    ReviewSessionFacade facade{controller, preferences, shell};

    QQmlEngine engine;
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    engine.rootContext()->setContextProperty(QStringLiteral("reviewController"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewPreferences"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewSession"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewFacade"), &facade);
    QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/Main.qml")}};
    ASSERT_EQ(component.status(), QQmlComponent::Ready) << componentErrors(component);

    std::unique_ptr<QObject> root{
        component.createWithInitialProperties(defaultPilotWindowProperties())};
    ASSERT_NE(root, nullptr) << componentErrors(component);
    ASSERT_NE(qobject_cast<QQuickWindow*>(root.get()), nullptr);
    QCoreApplication::processEvents();
    ASSERT_EQ(controller.sources()->rowCount(), 2);
    EXPECT_EQ(root->property("effectiveViewMode").toInt(), ComparisonSurface::Wipe);
    EXPECT_EQ(root->property("differenceEdge").toInt(), ComparisonSurface::Edge0And1);
    EXPECT_EQ(static_cast<int>(preferences.differenceEdge()),
              static_cast<int>(ReviewPreferencesController::DifferenceEdge::Edge0And2));
    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "setInPoint"));
    EXPECT_EQ(shell.inFrame(), 0);
    EXPECT_EQ(shell.inMediaTime(), controller.mediaTimeForFrame(0));
    shell.clearRange();

    EXPECT_EQ(shell.queuedIntentCount(), 0);
    EXPECT_TRUE(shell.queuedIntents().isEmpty());
    EXPECT_TRUE(shell.activeIntent().isEmpty());

    EXPECT_TRUE(root->property("manualAnchorActive").toBool());
    EXPECT_FALSE(root->property("manualOffsetActive").toBool());
    EXPECT_TRUE(root->property("anyManualAlignmentActive").toBool());

    QObject* const alignmentModeStatus =
        root->findChild<QObject*>(QStringLiteral("alignmentModeStatus"));
    QObject* const offsetStatus =
        root->findChild<QObject*>(QStringLiteral("manualOffsetStatusLabel"));
    QObject* const anchorButton = root->findChild<QObject*>(QStringLiteral("manualAnchorsButton"));
    QObject* const offsetRepeater =
        root->findChild<QObject*>(QStringLiteral("sourceOffsetRepeater"));
    ASSERT_NE(alignmentModeStatus, nullptr);
    ASSERT_NE(offsetStatus, nullptr);
    ASSERT_NE(anchorButton, nullptr);
    ASSERT_NE(offsetRepeater, nullptr);
    EXPECT_EQ(offsetRepeater->property("count").toInt(), 2);
    EXPECT_EQ(alignmentModeStatus->property("text").toString(), QStringLiteral("手动对齐"));
    EXPECT_EQ(offsetStatus->property("text").toString(), QStringLiteral("帧对齐偏移"));
    EXPECT_EQ(anchorButton->property("text").toString(), QStringLiteral("已设手动锚点…"));

    auto* const window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_NE(window, nullptr);
    QObject* const inspector = root->findChild<QObject*>(QStringLiteral("manualAnchorDialog"));
    QObject* const tabbedInspector = root->findChild<QObject*>(QStringLiteral("tabbedInspector"));
    auto* const compareBar = root->findChild<QQuickItem*>(QStringLiteral("compareModeBar"));
    auto* const transport = root->findChild<QQuickItem*>(QStringLiteral("transport"));
    auto* const transportBar = root->findChild<QQuickItem*>(QStringLiteral("transportBar"));
    auto* const viewport = root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    auto* const surface = root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    auto* const sideModeButton = root->findChild<QQuickItem*>(QStringLiteral("sideModeButton"));
    QObject* const analysisChrome =
        root->findChild<QObject*>(QStringLiteral("analysisControlsChrome"));
    QObject* const surfaceLabelRepeater =
        root->findChild<QObject*>(QStringLiteral("surfaceLabelRepeater"));
    auto* const frameErrorBanner = root->findChild<QQuickItem*>(QStringLiteral("frameErrorBanner"));
    QObject* const activeSourceRepeater =
        root->findChild<QObject*>(QStringLiteral("activeSourceRepeater"));
    QObject* const timeline = root->findChild<QObject*>(QStringLiteral("timelineSlider"));
    QObject* const shortcutHelp = root->findChild<QObject*>(QStringLiteral("shortcutHelpOverlay"));
    QObject* const contextViewMenu = root->findChild<QObject*>(QStringLiteral("contextViewMenu"));
    QObject* const reviewContextMenu =
        root->findChild<QObject*>(QStringLiteral("reviewContextMenu"));
    QObject* const contextOpenAction =
        root->findChild<QObject*>(QStringLiteral("contextOpenAction"));
    QObject* const contextPairMenu = root->findChild<QObject*>(QStringLiteral("contextPairMenu"));
    QObject* const contextReferenceMenu =
        root->findChild<QObject*>(QStringLiteral("contextReferenceMenu"));
    QObject* const contextInfoAction =
        root->findChild<QObject*>(QStringLiteral("contextInfoAction"));
    QObject* const immersiveHud = root->findChild<QObject*>(QStringLiteral("immersiveReviewHud"));
    auto* const firstButton = root->findChild<QQuickItem*>(QStringLiteral("firstButton"));
    auto* const lastButton = root->findChild<QQuickItem*>(QStringLiteral("lastButton"));
    QObject* const analysisGridMenuItem =
        root->findChild<QObject*>(QStringLiteral("analysisGridMenuItem"));
    QObject* const compareMenu = root->findChild<QObject*>(QStringLiteral("compareMenu"));
    QObject* const analyzeMenu = root->findChild<QObject*>(QStringLiteral("analyzeMenu"));
    ASSERT_NE(inspector, nullptr);
    ASSERT_NE(tabbedInspector, nullptr);
    ASSERT_NE(compareBar, nullptr);
    ASSERT_NE(transport, nullptr);
    ASSERT_NE(transportBar, nullptr);
    ASSERT_NE(viewport, nullptr);
    ASSERT_NE(surface, nullptr);
    EXPECT_EQ(surface->property("viewMode").toInt(), ComparisonSurface::Wipe);
    EXPECT_EQ(surface->property("differenceEdge").toInt(), ComparisonSurface::Edge0And1);
    ASSERT_NE(sideModeButton, nullptr);
    ASSERT_NE(analysisChrome, nullptr);
    ASSERT_NE(surfaceLabelRepeater, nullptr);
    ASSERT_NE(frameErrorBanner, nullptr);
    ASSERT_NE(activeSourceRepeater, nullptr);
    ASSERT_NE(timeline, nullptr);
    ASSERT_NE(shortcutHelp, nullptr);
    ASSERT_NE(contextViewMenu, nullptr);
    ASSERT_NE(reviewContextMenu, nullptr);
    ASSERT_NE(contextOpenAction, nullptr);
    ASSERT_NE(contextPairMenu, nullptr);
    ASSERT_NE(contextReferenceMenu, nullptr);
    ASSERT_NE(contextInfoAction, nullptr);
    ASSERT_NE(immersiveHud, nullptr);
    ASSERT_NE(firstButton, nullptr);
    ASSERT_NE(lastButton, nullptr);
    ASSERT_NE(analysisGridMenuItem, nullptr);
    ASSERT_NE(compareMenu, nullptr);
    ASSERT_NE(analyzeMenu, nullptr);
    EXPECT_FALSE(analysisGridMenuItem->property("enabled").toBool());
    EXPECT_FALSE(inspector->property("visible").toBool());
    EXPECT_EQ(root->property("minimumWidth").toDouble(), 960.0);
    EXPECT_TRUE(compareBar->isVisible());
    EXPECT_GT(transport->width(), 0.0);
    EXPECT_GT(firstButton->width(), 0.0);
    EXPECT_GT(lastButton->width(), 0.0);
    auto* const nextButton = root->findChild<QQuickItem*>(QStringLiteral("nextButton"));
    auto* const nextFiveButton = root->findChild<QQuickItem*>(QStringLiteral("nextFiveButton"));
    auto* const nextSecondButton = root->findChild<QQuickItem*>(QStringLiteral("nextSecondButton"));
    auto* const playbackRateCombo =
        root->findChild<QQuickItem*>(QStringLiteral("playbackRateCombo"));
    ASSERT_NE(nextButton, nullptr);
    ASSERT_NE(nextFiveButton, nullptr);
    ASSERT_NE(nextSecondButton, nullptr);
    ASSERT_NE(playbackRateCombo, nullptr);
    EXPECT_LT(nextButton->x(), nextFiveButton->x());
    EXPECT_LT(nextFiveButton->x(), nextSecondButton->x());
    EXPECT_LT(nextSecondButton->x(), lastButton->x());
    // Plan 2026-10-24 §8 layer 2: the playback-rate combo moved from the row's tail into
    // the LEFT column (current rate beside the centred navigation row), and the long-press
    // walk-rate selector joined the continuity switch in the RIGHT column. The row-order
    // witness keeps its inner-button ordering and adds the three-column placement - mapped
    // to scene coordinates, because the cells are sibling rows inside the layer item.
    auto* const jogRateCombo = root->findChild<QQuickItem*>(QStringLiteral("jogRateCombo"));
    ASSERT_NE(jogRateCombo, nullptr);
    const double rateComboSceneX = playbackRateCombo->mapToScene(QPointF{}).x();
    const double firstButtonSceneX = firstButton->mapToScene(QPointF{}).x();
    const double lastButtonSceneX = lastButton->mapToScene(QPointF{}).x();
    const double jogComboSceneX = jogRateCombo->mapToScene(QPointF{}).x();
    EXPECT_LT(rateComboSceneX, firstButtonSceneX);
    EXPECT_GT(jogComboSceneX, lastButtonSceneX);
    // Revealing the canvas tools includes the alignment status outside analysis modes.
    ASSERT_TRUE(QMetaObject::invokeMethod(viewport, "focusCanvasTools"));
    EXPECT_TRUE(analysisChrome->property("visible").toBool());
    EXPECT_EQ(surfaceLabelRepeater->property("count").toInt(), 2);
    EXPECT_EQ(activeSourceRepeater->property("count").toInt(), 2);
    EXPECT_GE(viewport->height() / window->contentItem()->height(), 0.78);

    snapshot->lastError = domain::makeMediaError(domain::MediaErrorCode::kMediaDecodeFailed,
                                                 domain::MediaOperation::kMediaDecode,
                                                 domain::SourceId{0U},
                                                 true,
                                                 "Synthetic frame read failure.");
    controller.refreshProjection();
    QCoreApplication::processEvents();
    EXPECT_TRUE(frameErrorBanner->isVisible());
    const QPointF bannerTopLeft = frameErrorBanner->mapToItem(viewport, QPointF{0.0, 0.0});
    EXPECT_GE(bannerTopLeft.y(), 0.0);
    EXPECT_LE(bannerTopLeft.y() + frameErrorBanner->height(), viewport->height());
    snapshot->lastError.reset();
    controller.refreshProjection();
    QCoreApplication::processEvents();

    preferences.setViewMode(ReviewPreferencesController::ViewMode::Wipe);
    for (const double wipePosition : {0.05, 0.95}) {
        root->setProperty("wipePosition", wipePosition);
        QCoreApplication::processEvents();
        QVariant firstBadgeResult;
        QVariant secondBadgeResult;
        ASSERT_TRUE(QMetaObject::invokeMethod(viewport,
                                              "surfaceLabelGeometry",
                                              Q_RETURN_ARG(QVariant, firstBadgeResult),
                                              Q_ARG(QVariant, QVariant{0})));
        ASSERT_TRUE(QMetaObject::invokeMethod(viewport,
                                              "surfaceLabelGeometry",
                                              Q_RETURN_ARG(QVariant, secondBadgeResult),
                                              Q_ARG(QVariant, QVariant{1})));
        const QVariantMap firstBadge = firstBadgeResult.toMap();
        const QVariantMap secondBadge = secondBadgeResult.toMap();
        ASSERT_FALSE(firstBadge.isEmpty());
        ASSERT_FALSE(secondBadge.isEmpty());
        const QVariantMap leftWipeBadge =
            firstBadge.value(QStringLiteral("sourceSlot")).toInt() == 0 ? firstBadge : secondBadge;
        const QVariantMap rightWipeBadge =
            firstBadge.value(QStringLiteral("sourceSlot")).toInt() == 1 ? firstBadge : secondBadge;
        EXPECT_TRUE(leftWipeBadge.value(QStringLiteral("visible")).toBool());
        EXPECT_TRUE(rightWipeBadge.value(QStringLiteral("visible")).toBool());
        EXPECT_LE(leftWipeBadge.value(QStringLiteral("x")).toDouble() +
                      leftWipeBadge.value(QStringLiteral("width")).toDouble(),
                  rightWipeBadge.value(QStringLiteral("x")).toDouble());
        EXPECT_GE(leftWipeBadge.value(QStringLiteral("x")).toDouble(), 0.0);
        EXPECT_LE(rightWipeBadge.value(QStringLiteral("x")).toDouble() +
                      rightWipeBadge.value(QStringLiteral("width")).toDouble(),
                  viewport->width());
    }
    preferences.setViewMode(ReviewPreferencesController::ViewMode::SideBySide);
    QVariant zoomResult;
    ASSERT_TRUE(QMetaObject::invokeMethod(timeline,
                                          "setZoom",
                                          Q_RETURN_ARG(QVariant, zoomResult),
                                          Q_ARG(QVariant, QVariant{2.0}),
                                          Q_ARG(QVariant, QVariant{0.5})));
    EXPECT_GT(timeline->property("zoomFactor").toDouble(), 1.0);

    window->resize(960, 640);
    window->show();
    for (int iteration = 0; iteration < 5; ++iteration) {
        QCoreApplication::processEvents();
    }
    const QPointF transportTopLeft =
        transportBar->mapToItem(window->contentItem(), QPointF{0.0, 0.0});
    EXPECT_EQ(window->contentItem()->width(), window->width());
    EXPECT_GE(transportTopLeft.x(), 0.0);
    EXPECT_LE(transportTopLeft.x() + transportBar->width(), window->width())
        << "left=" << transportTopLeft.x() << " barWidth=" << transportBar->width()
        << " contentWidth=" << window->contentItem()->width();

    ASSERT_TRUE(QMetaObject::invokeMethod(compareMenu, "open"));
    for (int iteration = 0; iteration < 5; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_TRUE(compareMenu->property("opened").toBool());
    EXPECT_TRUE(root->property("anyMenuOpen").toBool());
    EXPECT_FALSE(root->property("globalMediaShortcutsEnabled").toBool());
    const std::size_t submittedBeforeMenuShortcut = submitted.size();
    sendKey(*window, Qt::Key_Right);
    EXPECT_EQ(submitted.size(), submittedBeforeMenuShortcut);
    ASSERT_TRUE(QMetaObject::invokeMethod(compareMenu, "close"));
    for (int iteration = 0; iteration < 5; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_FALSE(root->property("anyMenuOpen").toBool());
    EXPECT_TRUE(root->property("globalMediaShortcutsEnabled").toBool());

    sideModeButton->forceActiveFocus();
    ASSERT_TRUE(sideModeButton->hasActiveFocus());
    EXPECT_FALSE(root->property("globalMediaShortcutsEnabled").toBool());
    // D1: pure mode lives on H; Tab keeps its platform meaning (focus navigation).
    sendKey(*window, Qt::Key_H);
    QCoreApplication::processEvents();
    EXPECT_FALSE(root->property("chromeVisible").toBool());
    EXPECT_TRUE(root->property("globalMediaShortcutsEnabled").toBool());
    EXPECT_TRUE(viewport->hasActiveFocus());
    // The pointer sits over the canvas here (it did before H was pressed, and collapsing the
    // chrome moves the layout under it). A passive hover must not wake the transport back up:
    // immersive mode has the bottom wake strip for that. The message carries the two flags the
    // verdict is derived from so a failure names which one broke.
    auto* const wakeHover = root->findChild<QObject*>(QStringLiteral("immersiveWakeHover"));
    ASSERT_NE(wakeHover, nullptr);
    EXPECT_FALSE(wakeHover->property("hovered").toBool());
    EXPECT_EQ(root->property("oscState").toInt(), 2)
        << "immersiveOscRevealed=" << root->property("immersiveOscRevealed").toBool();
    EXPECT_FALSE(transport->isVisible());
    EXPECT_FALSE(analysisChrome->property("visible").toBool());
    EXPECT_DOUBLE_EQ(viewport->property("radius").toDouble(), 0.0);
    QObject* const viewportBorder = viewport->property("border").value<QObject*>();
    ASSERT_NE(viewportBorder, nullptr);
    EXPECT_EQ(viewportBorder->property("width").toInt(), 0);
    const QPointF immersiveTopLeft = viewport->mapToItem(window->contentItem(), QPointF{0.0, 0.0});
    EXPECT_DOUBLE_EQ(immersiveTopLeft.x(), 0.0);
    EXPECT_DOUBLE_EQ(immersiveTopLeft.y(), 0.0);
    EXPECT_DOUBLE_EQ(viewport->width(), window->contentItem()->width());
    EXPECT_DOUBLE_EQ(viewport->height(), window->contentItem()->height());
    EXPECT_DOUBLE_EQ(surface->x(), 0.0);
    EXPECT_DOUBLE_EQ(surface->y(), 0.0);
    EXPECT_DOUBLE_EQ(surface->width(), viewport->width());
    EXPECT_DOUBLE_EQ(surface->height(), viewport->height());

    sendKey(*window, Qt::Key_Right);
    ASSERT_FALSE(submitted.empty());
    const auto* const step = std::get_if<application::StepFramesCommand>(&submitted.back());
    ASSERT_NE(step, nullptr);
    EXPECT_EQ(step->delta, 1);
    snapshot->displayedFrame = domain::FrameId{1};
    terminals.push_back(application::CommandTerminal{
        .context = application::commandContext(submitted.back()),
        .outcome = application::CommandOutcome::Succeeded,
    });
    snapshot->displayedFrame = domain::FrameId{2};
    controller.refreshProjection();
    QCoreApplication::processEvents();
    EXPECT_TRUE(immersiveHud->property("visible").toBool());

    // Left/Right step a single frame in every preset (plan 1.5.md §11.1). Preset 1 (Player) no
    // longer maps Right to a 5-second jump (5 * 30 = 150 frames) — that violated the ±1
    // expectation. Multi-frame jumps in preset 1 remain available via Ctrl+Right (stepSeconds(30)).
    preferences.setShortcutPreset(1);
    QCoreApplication::processEvents();
    sendKey(*window, Qt::Key_Right);
    ASSERT_FALSE(submitted.empty());
    const auto* const playerStep = std::get_if<application::StepFramesCommand>(&submitted.back());
    ASSERT_NE(playerStep, nullptr);
    EXPECT_EQ(playerStep->delta, 1);
    terminals.push_back(application::CommandTerminal{
        .context = application::commandContext(submitted.back()),
        .outcome = application::CommandOutcome::Succeeded,
    });
    controller.refreshProjection();
    preferences.setShortcutPreset(0);

    sendKey(*window, Qt::Key_Question);
    EXPECT_TRUE(shortcutHelp->property("visible").toBool());
    shortcutHelp->setProperty("visible", false);
    QElapsedTimer hudWait;
    hudWait.start();
    while (hudWait.elapsed() < 900) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5U);
    }
    EXPECT_FALSE(immersiveHud->property("visible").toBool());
    sendKey(*window, Qt::Key_Space);
    ASSERT_FALSE(submitted.empty());
    EXPECT_NE(std::get_if<application::PlayCommand>(&submitted.back()), nullptr);

    sendKey(*window, Qt::Key_H);
    QCoreApplication::processEvents();
    EXPECT_TRUE(root->property("chromeVisible").toBool());
    EXPECT_TRUE(transport->isVisible());

    snapshot->sources.push_back(application::SessionSourceView{
        .sourceId = 2U,
        .role = domain::ComparisonRole::kPrediction,
        .displayName = "C",
    });
    snapshot->presentedSources.push_back(application::PresentedSourceState{
        .sourceId = 2U,
        .sourceFrameId = domain::FrameId{2},
        .matchKind = application::FrameMatchKind::ExactIndex,
    });
    preferences.setViewMode(ReviewPreferencesController::ViewMode::ThreeUp);
    controller.refreshProjection();
    QCoreApplication::processEvents();
    EXPECT_EQ(controller.sourceCount(), 3);
    EXPECT_EQ(shell.effectiveViewMode(), ComparisonSurface::ThreeUp);
    EXPECT_EQ(root->property("effectiveViewMode").toInt(), ComparisonSurface::ThreeUp);
    EXPECT_EQ(surfaceLabelRepeater->property("count").toInt(), 3);
    EXPECT_EQ(activeSourceRepeater->property("count").toInt(), 3);
    EXPECT_TRUE(analysisGridMenuItem->property("enabled").toBool());

    // Three-up (3 sources): each source panel gets a divider outline.
    QObject* const panelDividerRepeater =
        root->findChild<QObject*>(QStringLiteral("panelDividerRepeater"));
    ASSERT_NE(panelDividerRepeater, nullptr);
    EXPECT_EQ(panelDividerRepeater->property("count").toInt(), 3);
    // Analysis Grid (3 sources): same divider treatment; labels must stay inside the
    // viewport and must not overlap the analysis chrome.
    preferences.setViewMode(ReviewPreferencesController::ViewMode::AnalysisGrid);
    controller.refreshProjection();
    QCoreApplication::processEvents();
    EXPECT_EQ(root->property("effectiveViewMode").toInt(), 4);
    EXPECT_EQ(panelDividerRepeater->property("count").toInt(), 3);
    EXPECT_EQ(surfaceLabelRepeater->property("count").toInt(), 3);
    ASSERT_TRUE(QMetaObject::invokeMethod(viewport, "focusCanvasTools"));
    EXPECT_TRUE(analysisChrome->property("visible").toBool());
    auto* const chromeItem = qobject_cast<QQuickItem*>(analysisChrome);
    ASSERT_NE(chromeItem, nullptr);
    const QRectF chromeRectInViewport(chromeItem->mapToItem(viewport, QPointF{0, 0}),
                                      chromeItem->size());
    for (int slot = 0; slot < 3; ++slot) {
        QVariant labelResult;
        ASSERT_TRUE(QMetaObject::invokeMethod(viewport,
                                              "surfaceLabelGeometry",
                                              Q_RETURN_ARG(QVariant, labelResult),
                                              Q_ARG(QVariant, QVariant{slot})));
        const QVariantMap label = labelResult.toMap();
        ASSERT_FALSE(label.isEmpty());
        EXPECT_TRUE(label.value(QStringLiteral("visible")).toBool());
        const qreal labelX = label.value(QStringLiteral("x")).toDouble();
        const qreal labelW = label.value(QStringLiteral("width")).toDouble();
        // surfaceLabelGeometry reports x/width/visible; pull the real y/height from the
        // live label delegate so containment and chrome-overlap use actual geometry.
        QQuickItem* labelDelegate = nullptr;
        ASSERT_TRUE(QMetaObject::invokeMethod(surfaceLabelRepeater,
                                              "itemAt",
                                              Q_RETURN_ARG(QQuickItem*, labelDelegate),
                                              Q_ARG(int, slot)));
        ASSERT_NE(labelDelegate, nullptr);
        const qreal labelY = labelDelegate->y();
        const qreal labelH = labelDelegate->height();
        EXPECT_GE(labelX, 0.0);
        EXPECT_GE(labelY, 0.0);
        EXPECT_LE(labelX + labelW, viewport->width());
        EXPECT_LE(labelY + labelH, viewport->height());
        EXPECT_TRUE(QRectF(labelX, labelY, labelW, labelH).intersects(chromeRectInViewport) ==
                    false)
            << "source label slot " << slot << " overlaps analysis chrome";
    }
    preferences.setViewMode(ReviewPreferencesController::ViewMode::ThreeUp);
    controller.refreshProjection();
    QCoreApplication::processEvents();

    // In multi-source the TabbedInspector exposes the Compare/Review/Info tabs.
    shell.setInspectorVisible(true);
    QCoreApplication::processEvents();
    // The inspector's tab tree is instantiated on first open, so its children are looked up
    // after the open, exactly like a user reaching them through the inspector toggle.
    QObject* const setInButton = root->findChild<QObject*>(QStringLiteral("setInButton"));
    QObject* const setOutButton = root->findChild<QObject*>(QStringLiteral("setOutButton"));
    QObject* const clearRangeButton = root->findChild<QObject*>(QStringLiteral("clearRangeButton"));
    QObject* const loopRangeButton = root->findChild<QObject*>(QStringLiteral("loopRangeButton"));
    QObject* const mediaInfoRepeater =
        root->findChild<QObject*>(QStringLiteral("mediaInfoRepeater"));
    ASSERT_NE(setInButton, nullptr);
    ASSERT_NE(setOutButton, nullptr);
    ASSERT_NE(clearRangeButton, nullptr);
    ASSERT_NE(loopRangeButton, nullptr);
    ASSERT_NE(mediaInfoRepeater, nullptr);
    QObject* const inspectorTabBar =
        tabbedInspector->findChild<QObject*>(QStringLiteral("inspectorTabBar"));
    ASSERT_NE(inspectorTabBar, nullptr);
    EXPECT_EQ(inspectorTabBar->property("count").toInt(), 3);
    for (const char* const tabName : {"compareTabButton", "reviewTabButton", "infoTabButton"}) {
        QObject* const tab = tabbedInspector->findChild<QObject*>(QString::fromLatin1(tabName));
        ASSERT_NE(tab, nullptr);
        EXPECT_TRUE(tab->property("visible").toBool());
    }
    // Restore the pre-existing hidden-inspector state so the following two-source and
    // one-source sections observe the same chrome layout as before this check.
    shell.setInspectorVisible(false);
    QCoreApplication::processEvents();

    snapshot->sources.resize(2U);
    snapshot->presentedSources.resize(2U);
    controller.refreshProjection();
    preferences.setViewMode(ReviewPreferencesController::ViewMode::AnalysisGrid);
    QCoreApplication::processEvents();
    // Two-source effective state falls back safely without overwriting the persisted three-up
    // preference, which becomes valid again if a third source is later restored.
    EXPECT_EQ(preferences.viewMode(), ReviewPreferencesController::ViewMode::AnalysisGrid);
    EXPECT_EQ(root->property("effectiveViewMode").toInt(), ComparisonSurface::SideBySide);
    EXPECT_EQ(activeSourceRepeater->property("count").toInt(), 2);
    EXPECT_FALSE(analysisGridMenuItem->property("enabled").toBool());

    snapshot->sources.resize(1U);
    snapshot->presentedSources.resize(1U);
    controller.refreshProjection();
    QCoreApplication::processEvents();
    EXPECT_EQ(surfaceLabelRepeater->property("count").toInt(), 1);
    EXPECT_EQ(activeSourceRepeater->property("count").toInt(), 1);
    // EX-03: the comparison bar survives a single video, with the tasks disabled and the
    // reason printed in the bar; the way into a comparison is one click away.
    EXPECT_TRUE(compareBar->isVisible());
    auto* const singleHint =
        compareBar->findChild<QObject*>(QStringLiteral("singleSourceCompareHint"));
    ASSERT_NE(singleHint, nullptr);
    EXPECT_TRUE(singleHint->property("visible").toBool());
    auto* const addVideo = compareBar->findChild<QObject*>(QStringLiteral("modeBarAddVideoButton"));
    ASSERT_NE(addVideo, nullptr);
    EXPECT_TRUE(addVideo->property("visible").toBool());

    shell.setInspectorVisible(true);
    QCoreApplication::processEvents();
    EXPECT_TRUE(tabbedInspector->property("visible").toBool());
    EXPECT_EQ(tabbedInspector->property("effectiveTab").toInt(), 1);
    EXPECT_TRUE(setInButton->property("visible").toBool());
    EXPECT_TRUE(setOutButton->property("visible").toBool());

    // In single mode the inspector keeps only the Review/Info tabs; the Compare tab hides and
    // the Review-tab range actions remain reachable.
    QObject* const compareTab =
        tabbedInspector->findChild<QObject*>(QStringLiteral("compareTabButton"));
    QObject* const reviewTab =
        tabbedInspector->findChild<QObject*>(QStringLiteral("reviewTabButton"));
    QObject* const infoTab = tabbedInspector->findChild<QObject*>(QStringLiteral("infoTabButton"));
    ASSERT_NE(compareTab, nullptr);
    ASSERT_NE(reviewTab, nullptr);
    ASSERT_NE(infoTab, nullptr);
    EXPECT_FALSE(compareTab->property("visible").toBool());
    EXPECT_TRUE(reviewTab->property("visible").toBool());
    EXPECT_TRUE(infoTab->property("visible").toBool());
    EXPECT_TRUE(loopRangeButton->property("visible").toBool());
    EXPECT_TRUE(clearRangeButton->property("visible").toBool());

    snapshot->sessionState = domain::SessionState::kEmpty;
    snapshot->displayedFrame.reset();
    snapshot->canonicalFrameCount = 0U;
    snapshot->sources.clear();
    snapshot->presentedSources.clear();
    snapshot->validatedComparison.reset();
    controller.refreshProjection();
    QCoreApplication::processEvents();
    EXPECT_EQ(root->property("oscState").toInt(), 2);
    EXPECT_FALSE(transport->isVisible());
    // The compare menu stays openable with an empty session: its inspector row and the
    // single-source explanation have to remain reachable (UX-09). Only the comparison rows
    // carry the source-count gate now.
    EXPECT_TRUE(compareMenu->property("enabled").toBool());
    EXPECT_FALSE(analyzeMenu->property("enabled").toBool());
    EXPECT_TRUE(reviewContextMenu->property("emptyStateOnly").toBool());
    EXPECT_EQ(reviewContextMenu->property("availableActionCount").toInt(), 2);
}

TEST(MainQmlContractTests, DockedTransportResolvesContextuallyAndClearsViewport) {
    // Harness: a mutable two-source session so the contextual transport rule can be
    // exercised across multi (pinned/docked), single (auto-hide/overlay), and empty
    // (hidden) topologies on one instantiated Main.qml.
    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kReady;
    snapshot->playbackState = domain::PlaybackState::kPaused;
    snapshot->displayedFrame = domain::FrameId{0};
    snapshot->canonicalFrameCount = 10U;
    snapshot->sources = {
        application::SessionSourceView{
            .sourceId = 0U,
            .role = domain::ComparisonRole::kReference,
            .displayName = "A",
        },
        application::SessionSourceView{
            .sourceId = 1U,
            .role = domain::ComparisonRole::kPrediction,
            .displayName = "B",
        },
    };
    snapshot->presentedSources = {
        application::PresentedSourceState{
            .sourceId = 0U,
            .sourceFrameId = domain::FrameId{0},
            .matchKind = application::FrameMatchKind::ExactIndex,
        },
        application::PresentedSourceState{
            .sourceId = 1U,
            .sourceFrameId = domain::FrameId{0},
            .matchKind = application::FrameMatchKind::ExactIndex,
        },
    };
    std::vector<application::PlaybackCommand> submitted;
    std::vector<application::CommandTerminal> terminals;
    ReviewController controller{
        ReviewController::Dependencies{
            .submit =
                [&submitted](application::PlaybackCommand command) {
                    submitted.push_back(std::move(command));
                    return application::PortSubmitResult::Accepted;
                },
            .snapshot = [snapshot] { return snapshot; },
            .takeCompletedCommands =
                [&terminals] {
                    std::vector<application::CommandTerminal> result = std::move(terminals);
                    terminals.clear();
                    return result;
                },
        },
    };
    ReviewPreferencesController preferences{std::make_shared<ClosedSettingsRepository>()};
    ReviewShellController shell{controller, preferences};
    ReviewSessionFacade facade{controller, preferences, shell};

    QQmlEngine engine;
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    engine.rootContext()->setContextProperty(QStringLiteral("reviewController"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewPreferences"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewSession"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewFacade"), &facade);
    QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/Main.qml")}};
    ASSERT_EQ(component.status(), QQmlComponent::Ready) << componentErrors(component);

    std::unique_ptr<QObject> root{
        component.createWithInitialProperties(defaultPilotWindowProperties())};
    ASSERT_NE(root, nullptr) << componentErrors(component);
    auto* const window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_NE(window, nullptr);

    window->resize(960, 640);
    window->show();
    const auto processLayout = [] {
        for (int iteration = 0; iteration < 5; ++iteration) {
            QCoreApplication::processEvents();
        }
    };
    processLayout();

    auto* const transport = root->findChild<QQuickItem*>(QStringLiteral("transport"));
    auto* const viewport = root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    ASSERT_NE(transport, nullptr);
    ASSERT_NE(viewport, nullptr);

    const auto rectInContent = [&](QQuickItem* item) {
        const QPointF tl = item->mapToItem(window->contentItem(), QPointF{0.0, 0.0});
        return QRectF(tl.x(), tl.y(), item->width(), item->height());
    };

    // --- Multi-source: contextual rule resolves to pinned/docked. ---
    ASSERT_EQ(controller.sourceCount(), 2);
    EXPECT_FALSE(root->property("singleMode").toBool());
    EXPECT_TRUE(root->property("transportDocked").toBool());
    EXPECT_FALSE(root->property("transportHidden").toBool());

    // Docked transport must sit below the viewport and not geometrically intersect it.
    {
        const QRectF transportRect = rectInContent(transport);
        const QRectF viewportRect = rectInContent(viewport);
        EXPECT_FALSE(transportRect.intersects(viewportRect))
            << "docked transport must not intersect viewport (transport=" << transportRect.x()
            << "," << transportRect.y() << " " << transportRect.width() << "x"
            << transportRect.height() << " viewport=" << viewportRect.x() << "," << viewportRect.y()
            << " " << viewportRect.width() << "x" << viewportRect.height() << ")";
        EXPECT_GE(transportRect.top(), viewportRect.bottom() - 1.0)
            << "docked transport top must be at/under viewport bottom";
    }

    // Transport right edge stays within the content width at 960x640.
    {
        const QPointF transportRight =
            transport->mapToItem(window->contentItem(), QPointF{transport->width(), 0.0});
        EXPECT_LE(transportRight.x(), window->contentItem()->width() + 1.0);
    }

    // --- Single source: contextual rule resolves to auto-hide/overlay. ---
    snapshot->sources.resize(1U);
    snapshot->presentedSources.resize(1U);
    controller.refreshProjection();
    processLayout();
    EXPECT_EQ(controller.sourceCount(), 1);
    EXPECT_TRUE(root->property("singleMode").toBool());
    EXPECT_FALSE(root->property("transportDocked").toBool());
    EXPECT_FALSE(root->property("transportHidden").toBool());

    // Overlay transport must overlap the canvas (intersects the viewport footprint).
    {
        const QRectF transportRect = rectInContent(transport);
        const QRectF viewportRect = rectInContent(viewport);
        EXPECT_TRUE(transportRect.intersects(viewportRect))
            << "overlay transport must intersect viewport (transport=" << transportRect.x() << ","
            << transportRect.y() << " " << transportRect.width() << "x" << transportRect.height()
            << " viewport=" << viewportRect.x() << "," << viewportRect.y() << " "
            << viewportRect.width() << "x" << viewportRect.height() << ")";
    }

    // --- Empty: transport hidden and its controls disabled. ---
    snapshot->sources.clear();
    snapshot->presentedSources.clear();
    snapshot->sessionState = domain::SessionState::kEmpty;
    snapshot->displayedFrame.reset();
    snapshot->canonicalFrameCount = 0U;
    controller.refreshProjection();
    processLayout();
    EXPECT_EQ(controller.sourceCount(), 0);
    EXPECT_TRUE(root->property("transportHidden").toBool());
    EXPECT_FALSE(root->property("transportDocked").toBool());
    EXPECT_FALSE(transport->isVisible());
    EXPECT_FALSE(transport->property("controlsEnabled").toBool())
        << "hidden auto-hide panel must expose controlsEnabled == false";
}

// A2/A3. The backlog carried two narrow-window claims that were never reproduced: the floating
// transport covering the viewport's own fit/reset row below ~1100 px, and the transient notice
// stack running under the right-hand drawer. Both only occur in the overlay topology, so this
// uses a single source, and both are asserted at Main.qml's declared 960 px minimum width. If the
// defect does not reproduce, this test is the evidence that closes it - it must not be deleted
// after a green run, because a passing geometry assertion is exactly what settles the claim.
TEST(MainQmlContractTests, NarrowWindowKeepsViewportCornerControlsReachable) {
    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kReady;
    snapshot->playbackState = domain::PlaybackState::kPaused;
    snapshot->displayedFrame = domain::FrameId{0};
    snapshot->canonicalFrameCount = 10U;
    snapshot->sources = {
        application::SessionSourceView{
            .sourceId = 0U,
            .role = domain::ComparisonRole::kReference,
            .displayName = "A",
        },
    };
    snapshot->presentedSources = {
        application::PresentedSourceState{
            .sourceId = 0U,
            .sourceFrameId = domain::FrameId{0},
            .matchKind = application::FrameMatchKind::ExactIndex,
        },
    };
    std::vector<application::PlaybackCommand> submitted;
    std::vector<application::CommandTerminal> terminals;
    ReviewController controller{
        ReviewController::Dependencies{
            .submit =
                [&submitted](application::PlaybackCommand command) {
                    submitted.push_back(std::move(command));
                    return application::PortSubmitResult::Accepted;
                },
            .snapshot = [snapshot] { return snapshot; },
            .takeCompletedCommands =
                [&terminals] {
                    std::vector<application::CommandTerminal> result = std::move(terminals);
                    terminals.clear();
                    return result;
                },
        },
    };
    ReviewPreferencesController preferences{std::make_shared<ClosedSettingsRepository>()};
    ReviewShellController shell{controller, preferences};
    ReviewSessionFacade facade{controller, preferences, shell};

    QQmlEngine engine;
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    engine.rootContext()->setContextProperty(QStringLiteral("reviewController"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewPreferences"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewSession"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewFacade"), &facade);
    QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/Main.qml")}};
    ASSERT_EQ(component.status(), QQmlComponent::Ready) << componentErrors(component);

    std::unique_ptr<QObject> root{
        component.createWithInitialProperties(defaultPilotWindowProperties())};
    ASSERT_NE(root, nullptr) << componentErrors(component);
    auto* const window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_NE(window, nullptr);

    window->resize(960, 640);
    window->show();
    const auto processLayout = [] {
        for (int iteration = 0; iteration < 8; ++iteration) {
            QCoreApplication::processEvents();
        }
    };
    processLayout();

    ASSERT_EQ(controller.sourceCount(), 1);
    // A single source resolves to the auto-hide overlay transport - the only topology in which the
    // floating bar can sit on top of the viewport at all.
    ASSERT_FALSE(root->property("transportDocked").toBool());
    ASSERT_FALSE(root->property("transportHidden").toBool());

    const auto rectInContent = [window](QQuickItem* item) {
        const QPointF tl = item->mapToItem(window->contentItem(), QPointF{0.0, 0.0});
        return QRectF(tl.x(), tl.y(), item->width(), item->height());
    };

    auto* const transport = root->findChild<QQuickItem*>(QStringLiteral("transport"));
    auto* const viewCommands = root->findChild<QQuickItem*>(QStringLiteral("viewportViewCommands"));
    auto* const fit = root->findChild<QQuickItem*>(QStringLiteral("viewportFitButton"));
    auto* const hideTools = root->findChild<QObject*>(QStringLiteral("hideCanvasToolsMenuItem"));
    auto* const autoTools = root->findChild<QObject*>(QStringLiteral("autoCanvasToolsMenuItem"));
    ASSERT_NE(transport, nullptr);
    ASSERT_NE(viewCommands, nullptr);
    ASSERT_NE(fit, nullptr);
    ASSERT_NE(hideTools, nullptr);
    ASSERT_NE(autoTools, nullptr);
    window->requestActivate();
    processLayout();
    sendKey(*window, Qt::Key_F6);
    processLayout();
    ASSERT_TRUE(viewCommands->isVisible()) << "F6 reveals the paused canvas tools";
    EXPECT_TRUE(fit->hasActiveFocus());
    ASSERT_TRUE(transport->isVisible()) << "the overlay transport must be revealed for this claim";

    const QRectF transportRect = rectInContent(transport);
    const QRectF viewCommandsRect = rectInContent(viewCommands);
    EXPECT_GT(viewCommandsRect.width(), 0.0);
    EXPECT_GT(viewCommandsRect.height(), 0.0);

    EXPECT_FALSE(transportRect.intersects(viewCommandsRect))
        << "the floating transport must not cover the viewport's fit/reset row at 960 px "
        << "(transport=" << transportRect.x() << "," << transportRect.y() << " "
        << transportRect.width() << "x" << transportRect.height()
        << " viewCommands=" << viewCommandsRect.x() << "," << viewCommandsRect.y() << " "
        << viewCommandsRect.width() << "x" << viewCommandsRect.height() << ")";

    // Both controls have to stay inside the window as well, or they are unreachable regardless of
    // whether anything overlaps them.
    const QRectF contentRect{
        0.0, 0.0, window->contentItem()->width(), window->contentItem()->height()};
    EXPECT_TRUE(contentRect.contains(viewCommandsRect))
        << "the fit/reset row must stay inside the window at the minimum width";

    ASSERT_TRUE(QMetaObject::invokeMethod(hideTools, "triggered"));
    EXPECT_TRUE(hideTools->property("checked").toBool());
    sendKey(*window, Qt::Key_F6);
    EXPECT_FALSE(viewCommands->isVisible());
    EXPECT_FALSE(fit->hasActiveFocus());
    auto* const markIn = transport->findChild<QQuickItem*>(QStringLiteral("transportMarkInButton"));
    auto* const markOut =
        transport->findChild<QQuickItem*>(QStringLiteral("transportMarkOutButton"));
    ASSERT_NE(markIn, nullptr);
    ASSERT_NE(markOut, nullptr);
    EXPECT_TRUE(markIn->isVisible());
    EXPECT_TRUE(markOut->isVisible());
    static_cast<void>(window->grabWindow());
    processLayout();
    for (auto* chip : {markIn, markOut}) {
        SCOPED_TRACE(chip->objectName().toStdString());
        ASSERT_TRUE(chip->isEnabled());
        ASSERT_TRUE(chip->property("chipEnabled").toBool());
        const auto position = chip->mapToScene(chip->boundingRect().center());
        ASSERT_TRUE(contentRect.contains(position)) << position.x() << "," << position.y();
        sendMouseMove(*window, position);
        sendMousePress(*window, position);
        sendMouseRelease(*window, position);
        EXPECT_EQ(chip == markIn ? shell.inFrame() : shell.outFrame(), controller.currentFrame());
    }
    ASSERT_TRUE(QMetaObject::invokeMethod(autoTools, "triggered"));
    EXPECT_TRUE(autoTools->property("checked").toBool());
    sendKey(*window, Qt::Key_F6);
    EXPECT_TRUE(viewCommands->isVisible());
}

// U02 design tokens: the key controls must actually consume the token values pinned by
// ui.vcs_theme. This is the drift guard in the implementation direction - a control that
// silently falls back to a literal 12 px label or a 30 px hit area fails here even though the
// token itself still reads correctly.
// The window title was a literal for a long time, so several review windows looked identical in the
// taskbar. The composition has its own case; this one proves the QML actually calls it - a stray
// literal would leave that case passing and the window unchanged.
// The window opens on the card with nothing open. A keyboard user who presses Enter first must be
// able to open something, so the primary entry has to own the initial focus.
// A dialog takes focus while it is open. When it closes, focus has to come back to where it was, or
// a keyboard user is stranded with no focused control and the next Tab starts from the top.
TEST(MainQmlContractTests, ClosingADialogReturnsFocusToWhereItWas) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.settle();
    auto* const button =
        harness.root->findChild<QQuickItem*>(QStringLiteral("emptyOpenFilesButton"));
    ASSERT_NE(button, nullptr);
    button->forceActiveFocus(Qt::TabFocusReason);
    harness.settle();
    ASSERT_EQ(harness.window->activeFocusItem(), button) << "precondition: the button holds focus";

    auto* const dialog = harness.root->findChild<QObject*>(QStringLiteral("manualAnchorDialog"));
    ASSERT_NE(dialog, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(dialog, "open"));
    harness.settle();
    EXPECT_TRUE(dialog->property("opened").toBool()) << "precondition: the dialog opened";

    ASSERT_TRUE(QMetaObject::invokeMethod(dialog, "close"));
    harness.settle();
    auto* const focused = harness.window->activeFocusItem();
    ASSERT_NE(focused, nullptr) << "closing the dialog left nothing focused";
    EXPECT_EQ(focused->property("objectName").toString().toStdString(),
              std::string("emptyOpenFilesButton"))
        << "focus did not return to the control that opened the dialog";

    // A second cycle: the restore target has to be re-captured for the current owner, not replayed
    // from the first close. Repeated menu/dialog cycles are the ordinary keyboard workflow, and a
    // stale target silently moves focus to a control the operator did not come from.
    auto* const other =
        harness.root->findChild<QQuickItem*>(QStringLiteral("emptyOpenFolderButton"));
    ASSERT_NE(other, nullptr);
    other->forceActiveFocus(Qt::TabFocusReason);
    harness.settle();
    ASSERT_EQ(harness.window->activeFocusItem(), other)
        << "precondition: the second owner holds focus";
    ASSERT_TRUE(QMetaObject::invokeMethod(dialog, "open"));
    harness.settle();
    ASSERT_TRUE(dialog->property("opened").toBool()) << "precondition: the dialog reopened";
    ASSERT_TRUE(QMetaObject::invokeMethod(dialog, "close"));
    harness.settle();
    auto* const refocused = harness.window->activeFocusItem();
    ASSERT_NE(refocused, nullptr) << "the second close left nothing focused";
    EXPECT_EQ(refocused->property("objectName").toString().toStdString(),
              std::string("emptyOpenFolderButton"))
        << "the second close reused the first owner instead of the current one";
}
// The title cases so far prove the composition rule and that an empty window uses it. This one
// proves the wiring end to end: open a real task and the window title names it, so a taskbar or
// Alt-Tab list can tell two review windows apart.
TEST(MainQmlContractTests, OpeningATaskNamesTheWindow) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("video_c1.mp4"));
    ASSERT_TRUE(writeTestPng(path));

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    const QString untitled = harness.window->title();
    ASSERT_FALSE(untitled.isEmpty()) << "precondition: the window has a title before a task opens";

    QVariant accepted;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(),
        "openMediaFilesSelection",
        Q_RETURN_ARG(QVariant, accepted),
        Q_ARG(QVariant, QVariant::fromValue(QVariantList{QUrl::fromLocalFile(path)}))));
    ASSERT_TRUE(accepted.toBool());
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {std::filesystem::path{path.toStdWString()}}));
    harness.settle();

    const QVariantMap tab = harness.videoTasks->tabs().first().toMap();
    const QString taskTitle = tab.value(QStringLiteral("title")).toString();
    ASSERT_EQ(taskTitle, QStringLiteral("video_c1.mp4")) << "precondition: the task carries a name";
    EXPECT_NE(harness.window->title(), untitled) << "the title did not follow the open task";
    EXPECT_TRUE(harness.window->title().contains(taskTitle))
        << "the title must name the task: " << harness.window->title().toStdString();
}
TEST(MainQmlContractTests, FirstScreenOwnsTheInitialFocus) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    // The harness starts with a ready session, so the card is not on screen yet. Put it in the
    // empty state the way a first run does, then ask where focus went.
    harness.snapshot->sources.clear();
    harness.snapshot->presentedSources.clear();
    harness.snapshot->validatedComparison.reset();
    harness.snapshot->canonicalTimeline.reset();
    harness.snapshot->canonicalFrameCount = 0U;
    harness.snapshot->sessionState = domain::SessionState::kEmpty;
    harness.snapshot->displayedFrame.reset();
    harness.controller->refreshProjection();
    harness.settle();
    auto* const focused = harness.window->activeFocusItem();
    ASSERT_NE(focused, nullptr) << "the window opened with nothing focused";
    EXPECT_EQ(focused->property("objectName").toString().toStdString(),
              std::string("emptyOpenFilesButton"))
        << "initial focus belongs on the primary entry, not on the stage";
}
TEST(MainQmlContractTests, WindowTitleComesFromTheCompositionRule) {
    // A version the QML cannot have hardcoded, so a leftover literal fails this case even though
    // the fallback text alone would look identical when the application version is empty.
    const QString previousVersion = QCoreApplication::applicationVersion();
    QCoreApplication::setApplicationVersion(QStringLiteral("9.9.9-title-probe"));
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.settle();
    auto* const window = harness.window;
    ASSERT_NE(window, nullptr);
    EXPECT_EQ(window->title().toStdString(),
              std::string("CompareStation 9.9.9-title-probe — 视觉审查"))
        << "the window title is produced by WindowTitle.compose, not left as a literal";
    QCoreApplication::setApplicationVersion(previousVersion);
}

TEST(MainQmlContractTests, MainWindowRequiredPilotServicesAreEnforced) {
    ReviewController controller{ReviewController::Dependencies{
        .submit =
            [](application::PlaybackCommand) { return application::PortSubmitResult::Accepted; },
        .snapshot = [] { return std::make_shared<application::SessionSnapshot>(); },
        .takeCompletedCommands = [] { return std::vector<application::CommandTerminal>{}; },
    }};
    ReviewPreferencesController preferences{std::make_shared<ClosedSettingsRepository>()};
    ReviewShellController shell{controller, preferences};
    ReviewSessionFacade facade{controller, preferences, shell};
    ImageReviewController imageReview;
    ColorClipboardController colorClipboard;

    QQmlEngine engine;
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    engine.rootContext()->setContextProperty(QStringLiteral("reviewController"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewPreferences"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewSession"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewFacade"), &facade);
    QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/Main.qml")}};
    ASSERT_EQ(component.status(), QQmlComponent::Ready) << componentErrors(component);

    {
        const std::unique_ptr<QObject> root{component.createWithInitialProperties(
            pilotWindowProperties(imageReview, colorClipboard))};
        ASSERT_NE(root, nullptr) << componentErrors(component);
        QString error;
        EXPECT_TRUE(verifyMainWindowPilotServices(*root, imageReview, colorClipboard, &error))
            << error.toStdString();
    }
    {
        const std::unique_ptr<QObject> root{component.create()};
        EXPECT_EQ(root, nullptr);
        const std::string errors = componentErrors(component);
        EXPECT_NE(errors.find("Required property stillImageController was not initialized"),
                  std::string::npos)
            << errors;
    }
    {
        QVariantMap properties = pilotWindowProperties(imageReview, colorClipboard);
        properties.remove(QStringLiteral("colorClipboardService"));
        const std::unique_ptr<QObject> root{component.createWithInitialProperties(properties)};
        EXPECT_EQ(root, nullptr);
        const std::string errors = componentErrors(component);
        EXPECT_NE(errors.find("Required property colorClipboardService was not initialized"),
                  std::string::npos)
            << errors;
    }
    {
        QVariantMap properties = pilotWindowProperties(imageReview, colorClipboard);
        properties.insert(QStringLiteral("stillImageController"),
                          QVariant::fromValue(static_cast<QObject*>(nullptr)));
        const std::unique_ptr<QObject> root{component.createWithInitialProperties(properties)};
        ASSERT_NE(root, nullptr) << componentErrors(component);
        QString error;
        EXPECT_FALSE(verifyMainWindowPilotServices(*root, imageReview, colorClipboard, &error));
        EXPECT_FALSE(error.isEmpty());
    }
    {
        QObject wrongType;
        QVariantMap properties = pilotWindowProperties(imageReview, colorClipboard);
        properties.insert(QStringLiteral("stillImageController"), QVariant::fromValue(&wrongType));
        const std::unique_ptr<QObject> root{component.createWithInitialProperties(properties)};
        ASSERT_NE(root, nullptr) << componentErrors(component);
        QString error;
        EXPECT_FALSE(verifyMainWindowPilotServices(*root, imageReview, colorClipboard, &error));
        EXPECT_FALSE(error.isEmpty());
    }
}

// Windows convention: a context menu opens on right-button release at the press point, not on
// the press. Opening on press puts the menu under a held button and pops it while the user is
// still deciding, and a right-drag over the picture should never pop it at all.
TEST(MainQmlContractTests, ViewerContextMenuOpensOnReleaseNotOnPress) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("menu-a.mp4"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("menu-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("key-source", 10), 0);
    }

    WorkspaceHarness harness;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        120,
        400'000));
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const menu = harness.root->findChild<QObject*>(QStringLiteral("reviewContextMenu"));
    auto* const navigation =
        harness.root->findChild<QQuickItem*>(QStringLiteral("viewportNavigation"));
    ASSERT_NE(menu, nullptr);
    ASSERT_NE(navigation, nullptr);
    ASSERT_TRUE(navigation->isVisible());
    const QPointF center =
        navigation->mapToScene(QPointF{navigation->width() / 2.0, navigation->height() / 2.0});

    sendMousePress(*harness.window, center, Qt::RightButton);
    harness.settle();
    EXPECT_FALSE(menu->property("anyMenuOpen").toBool())
        << "the menu must not open while the right button is still held";
    sendMouseRelease(*harness.window, center, Qt::RightButton);
    harness.settle();
    EXPECT_TRUE(menu->property("anyMenuOpen").toBool())
        << "a right click opens the menu on release";
    ASSERT_TRUE(QMetaObject::invokeMethod(menu, "close"));
    harness.settle();
    EXPECT_FALSE(menu->property("anyMenuOpen").toBool());

    // A right-drag over the picture is not a context click.
    const QPointF dragEnd{center.x() + 24.0, center.y()};
    sendMousePress(*harness.window, center, Qt::RightButton);
    sendMouseMove(*harness.window, dragEnd);
    sendMouseRelease(*harness.window, dragEnd, Qt::RightButton);
    harness.settle();
    EXPECT_FALSE(menu->property("anyMenuOpen").toBool())
        << "dragging with the right button must not pop the context menu";
}

// A magnified comparison is pannable by dragging, so the canvas must say so before the grab:
// open hand while hovering a zoomed picture, closed hand during the drag, arrow at fit. The
// image viewport has always drawn this contract; the video canvas kept the plain arrow.
TEST(MainQmlContractTests, ZoomedCanvasShowsTheGrabCursorBeforeAndDuringPan) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("pan-a.mp4"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("pan-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("key-source", 10), 0);
    }

    WorkspaceHarness harness;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        120,
        400'000));
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const navigation =
        harness.root->findChild<QQuickItem*>(QStringLiteral("viewportNavigation"));
    auto* const surface = harness.root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(navigation, nullptr);
    ASSERT_NE(surface, nullptr);
    ASSERT_TRUE(navigation->isVisible());
    const QPointF center =
        navigation->mapToScene(QPointF{navigation->width() / 2.0, navigation->height() / 2.0});

    EXPECT_EQ(navigation->property("cursorShape").toInt(), static_cast<int>(Qt::ArrowCursor))
        << "a fit-scaled picture has nothing to pan";

    ASSERT_TRUE(QMetaObject::invokeMethod(
        surface, "zoomAt", Q_ARG(qreal, 0.5), Q_ARG(qreal, 0.5), Q_ARG(qreal, 2.0)));
    harness.settle();
    EXPECT_EQ(navigation->property("cursorShape").toInt(), static_cast<int>(Qt::OpenHandCursor))
        << "a zoomed picture must announce that it can be dragged";

    sendMousePress(*harness.window, center);
    harness.settle();
    EXPECT_EQ(navigation->property("cursorShape").toInt(), static_cast<int>(Qt::ClosedHandCursor))
        << "the live grab must read as a closed hand";
    sendMouseRelease(*harness.window, center);
    harness.settle();
    EXPECT_EQ(navigation->property("cursorShape").toInt(), static_cast<int>(Qt::OpenHandCursor))
        << "releasing the drag returns to the open hand";
}

// The play chip's tooltip advertises Space, and the global transport shortcut also owns Space.
// With the chip focused both paths are live, so the question the audit left open is whether one
// press submits one command or two. The chip's own keyboard contract activates it and the
// application shortcut matches the same key: measure it instead of guessing. One press must
// submit exactly one PlayCommand; two would mean Play followed by Pause (a silent no-op).
TEST(MainQmlContractTests, FocusedPlaybackChipTogglesPlaybackExactlyOnce) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("space-a.mp4"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("space-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("key-source", 10), 0);
    }

    WorkspaceHarness harness;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        120,
        400'000));
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const playback = harness.root->findChild<QQuickItem*>(QStringLiteral("playbackButton"));
    ASSERT_NE(playback, nullptr);
    playback->forceActiveFocus(Qt::TabFocusReason);
    harness.settle();
    ASSERT_TRUE(playback->hasActiveFocus());

    const std::size_t before = harness.submitted.size();
    sendKey(*harness.window, Qt::Key_Space);
    harness.settle();
    ASSERT_GT(harness.submitted.size(), before) << "Space must reach one of the two owners";
    EXPECT_EQ(harness.submitted.size(), before + 1)
        << "the focused chip and the global Space shortcut must not both act";
    EXPECT_NE(std::get_if<application::PlayCommand>(&harness.submitted.back()), nullptr);
}

// The decisive probe for the same ownership question: a chip whose verb is NOT playback (更多).
// Here the two owners diverge, so the outcome names the winner. Benchmark behaviour (VLC,
// YouTube, Netflix) is that Space stays the global play/pause verb while tabbing and
// Enter/Return activates the focused chip; if the chip's own Space branch won, the bar would
// expand and nothing would play.
TEST(MainQmlContractTests, SpaceStaysTheGlobalVerbWhileATransportChipHasFocus) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("space-global-a.mp4"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("space-global-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("key-source", 10), 0);
    }

    WorkspaceHarness harness;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        120,
        400'000));
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const expand =
        harness.root->findChild<QQuickItem*>(QStringLiteral("transportExpandToggle"));
    auto* const transportBar = harness.root->findChild<QQuickItem*>(QStringLiteral("transportBar"));
    ASSERT_NE(expand, nullptr);
    ASSERT_NE(transportBar, nullptr);
    expand->forceActiveFocus(Qt::TabFocusReason);
    harness.settle();
    ASSERT_TRUE(expand->hasActiveFocus());

    const bool expandedBefore = transportBar->property("transportExpanded").toBool();
    const std::size_t before = harness.submitted.size();
    sendKey(*harness.window, Qt::Key_Space);
    harness.settle();
    EXPECT_EQ(transportBar->property("transportExpanded").toBool(), expandedBefore)
        << "Space must not activate the focused chip";
    ASSERT_GT(harness.submitted.size(), before) << "Space must still toggle playback";
    EXPECT_EQ(harness.submitted.size(), before + 1);
    EXPECT_NE(std::get_if<application::PlayCommand>(&harness.submitted.back()), nullptr);

    // Enter keeps the local verb: the focused chip stays keyboard-operable.
    sendKey(*harness.window, Qt::Key_Return);
    harness.settle();
    EXPECT_NE(transportBar->property("transportExpanded").toBool(), expandedBefore)
        << "Return activates the focused chip";

    // The icon buttons are the other half of the same rule: they press on Space by default, so
    // they stay out of the Tab chain (their verbs all have global chords) and cannot shadow the
    // global verb. Chips keep the focus because they have no chord of their own.
    auto* const play = harness.root->findChild<QQuickItem*>(QStringLiteral("playbackButton"));
    auto* const next = harness.root->findChild<QQuickItem*>(QStringLiteral("nextButton"));
    ASSERT_NE(play, nullptr);
    ASSERT_NE(next, nullptr);
    EXPECT_FALSE(play->property("activeFocusOnTab").toBool())
        << "a transport button must not take Space away from play/pause";
    EXPECT_FALSE(next->property("activeFocusOnTab").toBool());
}

// A long menu in a short window must stay inside the window and scroll. The style's content
// ListView only becomes interactive once the popup is capped, so the cap is the contract.
TEST(MainQmlContractTests, LongMenuFitsAndScrollsOnAShortWindow) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    // Only the test window, not Main.qml's production minimum height.
    harness.window->setMinimumHeight(0);
    harness.window->resize(900, 400);
    harness.settle();

    auto* const fileMenu = harness.root->findChild<QObject*>(QStringLiteral("fileMenu"));
    ASSERT_NE(fileMenu, nullptr);
    fileMenu->setProperty("visible", true);
    harness.settle();
    ASSERT_TRUE(fileMenu->property("opened").toBool());
    auto* const content = fileMenu->property("contentItem").value<QObject*>();
    ASSERT_NE(content, nullptr);
    const double menuHeight = fileMenu->property("height").toDouble();
    const double contentHeight = content->property("contentHeight").toDouble();
    EXPECT_LE(menuHeight, harness.window->height() - 10.0)
        << "a menu taller than the window must be capped, not pushed past the edge";
    EXPECT_GT(menuHeight, 200.0)
        << "the cap must keep a usable menu, not clamp every menu to the floor";
    EXPECT_GT(contentHeight, content->property("height").toDouble())
        << "the capped menu must leave its rows scrollable";
    EXPECT_TRUE(content->property("interactive").toBool())
        << "the style's content list must scroll once the menu is capped";

    // At the production minimum height (640) the same menu must not be capped at all: the
    // window-height cap only bites when the menu is actually taller than the window.
    fileMenu->setProperty("visible", false);
    harness.settle();
    harness.window->resize(900, 640);
    harness.settle();
    fileMenu->setProperty("visible", true);
    harness.settle();
    ASSERT_TRUE(fileMenu->property("opened").toBool());
    EXPECT_GT(fileMenu->property("height").toDouble(), 400.0)
        << "a 640 px window must not clamp a ~465 px menu";
    fileMenu->setProperty("visible", false);
}

// The help table is taller than a short window. It used to be a bare Column, so the last rows
// (the static mouse verbs) were pushed past the screen edge with no way to reach them. The table
// must fit inside the overlay and scroll - with the wheel and with the keyboard.
TEST(MainQmlContractTests, ShortcutHelpFitsAndScrollsOnAShortWindow) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    // This changes only the test window, not Main.qml's production minimum height: the point
    // is a window genuinely shorter than the help table.
    harness.window->setMinimumHeight(0);
    harness.window->resize(900, 520);
    harness.settle();

    auto* const shortcutHelp =
        harness.root->findChild<QObject*>(QStringLiteral("shortcutHelpOverlay"));
    ASSERT_NE(shortcutHelp, nullptr);
    shortcutHelp->setProperty("visible", true);
    harness.settle();
    ASSERT_TRUE(shortcutHelp->property("opened").toBool());

    // The header hint must name both ways out now that "?" toggles the overlay.
    auto* const dismissHint =
        harness.root->findChild<QObject*>(QStringLiteral("shortcutHelpDismissHint"));
    ASSERT_NE(dismissHint, nullptr);
    const QString hintText = dismissHint->property("text").toString();
    EXPECT_TRUE(hintText.contains(QStringLiteral("Esc"))) << qPrintable(hintText);
    EXPECT_TRUE(hintText.contains(QStringLiteral("?"))) << qPrintable(hintText);

    auto* const scroll = harness.root->findChild<QObject*>(QStringLiteral("shortcutHelpScroll"));
    ASSERT_NE(scroll, nullptr);
    const double viewHeight = scroll->property("height").toDouble();
    const double contentHeight = scroll->property("contentHeight").toDouble();
    EXPECT_GT(viewHeight, 0.0);
    EXPECT_GT(contentHeight, viewHeight) << "the table is longer than the short window";
    EXPECT_LE(shortcutHelp->property("height").toDouble(), harness.window->height() - 20.0)
        << "the help popup must fit inside the window";

    // The title row is outside the scroll area, so "Esc 关闭" stays readable while the rows move.
    auto* const helpTitle = qobject_cast<QQuickItem*>(
        harness.root->findChild<QObject*>(QStringLiteral("shortcutHelpTitle")));
    ASSERT_NE(helpTitle, nullptr);
    const qreal titleY = helpTitle->mapToScene(QPointF(0, 0)).y();

    // End reaches the last row; Home returns to the title; Down is one step, not a page.
    sendKey(*harness.window, Qt::Key_End);
    harness.settle();
    EXPECT_NEAR(scroll->property("contentY").toDouble(), contentHeight - viewHeight, 2.0)
        << "End must reach the bottom of the table";
    EXPECT_NEAR(helpTitle->mapToScene(QPointF(0, 0)).y(), titleY, 0.5)
        << "the title row must not scroll with the rows";
    sendKey(*harness.window, Qt::Key_Home);
    harness.settle();
    EXPECT_NEAR(scroll->property("contentY").toDouble(), 0.0, 1.0);
    sendKey(*harness.window, Qt::Key_Down);
    harness.settle();
    EXPECT_NEAR(scroll->property("contentY").toDouble(), 32.0, 1.0);
    // The scroll container must not swallow Escape: the popup still closes itself, so a
    // keyboard user can always dismiss the help after scrolling.
    sendKey(*harness.window, Qt::Key_Escape);
    harness.settle();
    EXPECT_FALSE(shortcutHelp->property("visible").toBool())
        << "Escape must still dismiss the help after the table took focus";

    // Reopening must hand the keyboard back to the rows: the one-time Component.onCompleted
    // focus must not be the only path, or the second open cannot be scrolled by keyboard.
    const double beforeReopenScroll = scroll->property("contentY").toDouble();
    shortcutHelp->setProperty("visible", true);
    harness.settle();
    ASSERT_TRUE(shortcutHelp->property("opened").toBool());
    sendKey(*harness.window, Qt::Key_Down);
    harness.settle();
    EXPECT_NEAR(scroll->property("contentY").toDouble(), beforeReopenScroll + 32.0, 1.0)
        << "the reopened help must still scroll from the keyboard";

    // "?" is a real toggle: the key that opens the help closes it again.
    sendKey(*harness.window, Qt::Key_Question);
    harness.settle();
    EXPECT_FALSE(shortcutHelp->property("visible").toBool())
        << "pressing ? again must close the help";
}

// The stage plates and badges all carried a literal 5 px corner, which is not on the theme's
// radius scale (VcsTheme.js: micro 4 / subtle 6 / small 8 / medium 10 / large 12 / card 18).
// One tier per class of surface keeps a status plate, a badge and a banner reading as the same
// family; the 26 px colour swatch takes the tightest tier.
TEST(MainQmlContractTests, StageOverlayCornersStayOnTheThemeScale) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("radius-a.mp4"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("radius-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("key-source", 10), 0);
    }

    WorkspaceHarness harness;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        120,
        400'000));
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    const int scale[] = {4, 6, 8, 10, 12, 18};
    const auto expectOnScale = [&](const QString& name) {
        auto* const item = harness.root->findChild<QObject*>(name);
        ASSERT_TRUE(item != nullptr) << "missing overlay: " << name.toStdString();
        const int radius = item->property("radius").toInt();
        EXPECT_NE(std::find(std::begin(scale), std::end(scale), radius), std::end(scale))
            << name.toStdString() << " radius=" << radius;
    };
    // The surface-label swatch is a delegate of a Repeater over sourcePanelRects; this harness
    // never lays out stage panels, so that one is a token substitution covered by the QML
    // checks rather than a runtime instance here.
    for (const QString& name : {QStringLiteral("analysisControlsChrome"),
                                QStringLiteral("pixelScaleBadgeBackground"),
                                QStringLiteral("viewportPixelReadoutPlate"),
                                QStringLiteral("differencePeekIndicator"),
                                QStringLiteral("inexactDifferenceBanner"),
                                QStringLiteral("candidateDifferenceBanner")}) {
        expectOnScale(name);
    }
}

// Saving a comparison picture writes a display result, not source material: the shell must refuse
// a target that is one of the sources under review, or the original the comparison is judged
// against is destroyed by an exported screenshot.
TEST(MainQmlContractTests, ComparisonSaveRefusesToOverwriteAReviewedSource) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString sourcePath = directory.filePath(QStringLiteral("reviewed.mp4"));
    ASSERT_TRUE(writeTestPng(sourcePath));

    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QVariant accepted;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(),
        "openMediaFilesSelection",
        Q_RETURN_ARG(QVariant, accepted),
        Q_ARG(QVariant, QVariant::fromValue(QVariantList{QUrl::fromLocalFile(sourcePath)}))));
    ASSERT_TRUE(accepted.toBool());
    ASSERT_TRUE(
        succeedPendingVideoOpen(harness, {std::filesystem::path{sourcePath.toStdWString()}}));
    harness.settle();
    ASSERT_FALSE(harness.controller->sourceUrls().isEmpty())
        << "precondition: the committed session names its reviewed sources";

    QVariant protectedResult;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(),
        "comparisonSaveTargetIsReviewedSource",
        Q_RETURN_ARG(QVariant, protectedResult),
        Q_ARG(QVariant, QVariant::fromValue(QUrl::fromLocalFile(sourcePath)))));
    EXPECT_TRUE(protectedResult.toBool())
        << "the reviewed source must be refused as a comparison-save target";

    const QString copyPath = directory.filePath(QStringLiteral("comparison.png"));
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(),
        "comparisonSaveTargetIsReviewedSource",
        Q_RETURN_ARG(QVariant, protectedResult),
        Q_ARG(QVariant, QVariant::fromValue(QUrl::fromLocalFile(copyPath)))));
    EXPECT_FALSE(protectedResult.toBool()) << "a normal export target must not be refused";
    harness.window->close();
}

} // namespace dvs::ui
