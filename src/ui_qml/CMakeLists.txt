add_library(
    dvs_ui_models
    STATIC
        include/dvs/ui/ClipExportController.h
        include/dvs/ui/FileAssociationController.h
        include/dvs/ui/ImageFolderCursor.h
        include/dvs/ui/ImageFolderPairModel.h
        include/dvs/ui/InterpolationProtocolController.h
        include/dvs/ui/IssueLogController.h
        include/dvs/ui/JogStateMachine.h
        include/dvs/ui/NaturalOrder.h
        include/dvs/ui/PairMetricsController.h
        include/dvs/ui/PreviewThumbnailController.h
        include/dvs/ui/ReviewController.h
        include/dvs/ui/ReviewPreferencesController.h
        include/dvs/ui/ReviewSessionFacade.h
        include/dvs/ui/ReviewShellController.h
        include/dvs/ui/SampleExportController.h
        include/dvs/ui/SourceIdentity.h
        include/dvs/ui/SourceListModel.h
        include/dvs/ui/VideoFolderModel.h
        src/outputs/ClipExportController.cpp
        src/workspace/FileAssociationController.cpp
        src/image/ImageFolderCursor.cpp
        src/image/ImageFolderPairModel.cpp
        src/outputs/InterpolationProtocolController.cpp
        src/outputs/IssueLogController.cpp
        src/playback/JogStateMachine.cpp
        src/comparison/PairMetricsController.cpp
        src/playback/PreviewThumbnailController.cpp
        src/playback/ReviewController.cpp
        src/files/RecentMediaFiles.h
        src/workspace/ReviewPreferencesController.cpp
        src/workspace/ReviewSessionFacade.cpp
        src/workspace/ReviewShellController.cpp
        src/outputs/SampleExportController.cpp
        src/workspace/SourceIdentity.cpp
        src/workspace/SourceListModel.cpp
        src/files/VideoFolderModel.cpp
)
add_library(dvs::ui_models ALIAS dvs_ui_models)

target_include_directories(
    dvs_ui_models
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/files
)
target_link_libraries(
    dvs_ui_models
    PUBLIC
        dvs_application
        dvs_presentation_contract
        dvs::qt_core_dependencies
)
set_target_properties(dvs_ui_models PROPERTIES AUTOMOC ON)
dvs_apply_project_warnings(dvs_ui_models)
dvs_register_architecture_target(dvs_ui_models)
set_target_properties(dvs_ui_models PROPERTIES FOLDER "Adapters/UI")

if(DVS_BUILD_ADAPTERS)
    add_library(
        dvs_ui_d3d11_bridge
        STATIC
            include/dvs/ui/ComparisonExportController.h
            include/dvs/ui/ComparisonSurface.h
            include/dvs/ui/ColorClipboardController.h
            include/dvs/ui/DesktopApplication.h
            include/dvs/ui/DiagnosticsProbe.h
            include/dvs/ui/DirectCompare.h
            include/dvs/ui/EditImageProvider.h
            include/dvs/ui/GraphicsBackend.h
            include/dvs/ui/HoldKeyHandler.h
            include/dvs/ui/ImageColorContract.h
            include/dvs/ui/ImageEditController.h
            include/dvs/ui/ImageEditOperations.h
            include/dvs/ui/ImagePairLoader.h
            include/dvs/ui/ImageReviewController.h
            include/dvs/ui/ImageTaskHost.h
            include/dvs/ui/JogKeyHandler.h
            include/dvs/ui/MainWindowDependencies.h
            include/dvs/ui/Module.h
            include/dvs/ui/QmlTypeRegistration.h
            include/dvs/ui/RenderAckRelay.h
            include/dvs/ui/ReviewImageProvider.h
            include/dvs/ui/Sam2Segmenter.h
            include/dvs/ui/StartupMilestone.h
            include/dvs/ui/StartupSplash.h
            include/dvs/ui/TimingDiagnosticsController.h
            include/dvs/ui/VideoTaskHost.h
            src/image/ByteLruCache.h
            src/comparison/ComparisonExportController.cpp
            src/image/ColorClipboardController.cpp
            src/workspace/DesktopApplication.cpp
            src/workspace/DiagnosticsProbe.cpp
            src/comparison/DirectCompare.cpp
            src/comparison/ComparisonSurface.cpp
            src/image/EditImageProvider.cpp
            src/comparison/GraphicsBackend.cpp
            src/workspace/HoldKeyHandler.cpp
            src/image/ImageColorContract.cpp
            src/image/ImageEditController.cpp
            src/image/ImageEditOperations.cpp
            src/image/ImageHeaderProbe.h
            src/image/ImagePairLoader.cpp
            src/image/ImageReviewController.cpp
            src/image/ImageTaskHost.cpp
            src/playback/JogKeyHandler.cpp
            src/workspace/MainWindowDependencies.cpp
            src/workspace/Module.cpp
            src/workspace/QmlTypeRegistration.cpp
            src/comparison/RenderAckRelay.cpp
            src/comparison/RenderRetry.h
            src/image/ReviewImageProvider.cpp
            src/image/Sam2Segmenter.cpp
            src/workspace/StartupMilestone.cpp
            src/workspace/StartupSplash.cpp
            src/workspace/TimingDiagnosticsController.cpp
            src/playback/VideoTaskHost.cpp
    )
    add_library(dvs::ui_d3d11_bridge ALIAS dvs_ui_d3d11_bridge)

    target_compile_definitions(dvs_ui_d3d11_bridge PRIVATE DVS_PROJECT_VERSION="${PROJECT_VERSION}")

    target_include_directories(
        dvs_ui_d3d11_bridge
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:include>
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_link_libraries(
        dvs_ui_d3d11_bridge
        PUBLIC
            dvs_ui_models
            dvs_graphics_d3d11
            dvs_presentation_contract
            dvs::qt_dependencies
        PRIVATE
            dwmapi
            gdiplus
    )

    # Static assets (icons + branding) stay a plain qrc resource; the QML/JS shell moved to
    # the qt_add_qml_module target below (C2: qmlcachegen bytecode precompilation).
    qt6_add_resources(dvs_ui_qml_resource_sources dvs_ui_qml_resources.qrc)
    target_sources(dvs_ui_d3d11_bridge PRIVATE ${dvs_ui_qml_resource_sources})

    # C2 startup optimization (docs/plans/startup-optimization-2026-11.md §3): migrate the QML
    # shell from runtime-compiled qrc to qt_add_qml_module so qmlcachegen precompiles every file
    # to bytecode. RESOURCE_PREFIX "/" + TARGET_PATH "qml" + a per-file QT_RESOURCE_ALIAS keep
    # every qrc:/qml/<file> URL byte-for-byte (33 references + tests unchanged). The module is a
    # separate STATIC library built WITHOUT the project's -W4 -WX so the qmlcachegen-generated
    # translation unit cannot trip C4702 (Step 2 lesson). Its cache unit is pulled into the exe
    # by an explicit Q_INIT_RESOURCE(qmlcache_dvs_ui_qml_shell) in DesktopApplication.cpp and
    # MainQmlContractTests.cpp - without that the linker discards the payload and the engine
    # silently falls back to source (Step 2's zero-benefit trap; C2 acceptance checks exe size).
    set(dvs_shell_qml_files
        qml/Main.qml
        qml/VcsTheme.js
        qml/StageStates.js
        qml/LayoutMetrics.js
        qml/MediaLabels.js
        qml/ShortcutCatalog.js
        qml/VcsToolTip.qml
        qml/VcsToolButton.qml
        qml/ReviewMessageCatalog.qml
        qml/ApplicationMenuBar.qml
        qml/DropConfirmationDialog.qml
        qml/ReviewActions.qml
        qml/ReviewInputDialogs.qml
        qml/ReviewShortcuts.qml
        qml/ComparisonViewport.qml
        qml/VcsMenuBar.qml
        qml/VcsMenu.qml
        qml/VcsMenuItem.qml
        qml/VcsRadioMenuItem.qml
        qml/VcsMenuSeparator.qml
        qml/VcsMenuShortcut.qml
        qml/ReviewActionButton.qml
        qml/ReviewOffsetSpinBox.qml
        qml/ToolbarCombo.qml
        qml/VcsScrollBar.qml
        qml/TransportBar.qml
        qml/WipeHandle.qml
        qml/PixelGrid.qml
        qml/EmptyReviewView.qml
        qml/ImageWorkspace.qml
        qml/ImageTaskTabs.qml
        qml/VideoTaskTabs.qml
        qml/ImageEditDialogs.qml
        qml/FolderPairSidebar.qml
        qml/VideoFolderSidebar.qml
        qml/ActiveSourceStrip.qml
        qml/CompareModeBar.qml
        qml/RoiTripletStrip.qml
        qml/MetricTimelineLane.qml
        qml/PlayerOsc.qml
        qml/ClipExportDialog.qml
        qml/SampleExportDialog.qml
        qml/FileAssociationDialog.qml
        qml/ReviewContextMenu.qml
        qml/IssueNoteDialog.qml
        qml/NearbyFramesCard.qml
        qml/ShortcutHelpOverlay.qml
        qml/TabbedInspector.qml
        qml/TimelineTracks.qml
        qml/TimelineThumbnailPopup.qml
        qml/TimelineThumbnailCache.qml
    )
    foreach(dvs_shell_file IN LISTS dvs_shell_qml_files)
        get_filename_component(dvs_shell_alias "${dvs_shell_file}" NAME)
        set_source_files_properties("${dvs_shell_file}"
            PROPERTIES QT_RESOURCE_ALIAS "${dvs_shell_alias}")
    endforeach()
    qt_add_qml_module(dvs_ui_qml_shell
        STATIC
        URI "CompareStation.Shell"
        VERSION 1.0
        RESOURCE_PREFIX "/"
        TARGET_PATH "qml"
        # Pure QML/JS module - no C++ Q_OBJECT types to expose, so skip qmltypes/metatype
        # generation (which would otherwise demand AUTOMOC). Dvs.Ui types stay registered by
        # the separate dvs_ui_qml_types target. qmlcachegen bytecode precompilation is
        # unaffected by this flag.
        NO_GENERATE_QMLTYPES
        # The application loads the shell directly by qrc:/qml/<file> URL, never via a module
        # import, so no qmldir is emitted. Emitting one makes the engine treat Main.qml as a
        # typed-module member and try to load the static plugin "dvs_ui_qml_shellplugin",
        # which is not imported - that breaks every direct qrc:/qml/ load. The qmlcachegen
        # bytecode hook is independent of the qmldir and keeps serving qrc:/qml/<file>.
        NO_GENERATE_QMLDIR
        QML_FILES ${dvs_shell_qml_files}
    )
    # Intentionally no dvs_apply_project_warnings: generated qmlcachegen code + /WX = C4702.
    dvs_register_architecture_target(dvs_ui_qml_shell)
    set_target_properties(dvs_ui_qml_shell PROPERTIES FOLDER "Adapters/UI")
    target_link_libraries(dvs_ui_d3d11_bridge PRIVATE dvs_ui_qml_shell)

    set_target_properties(dvs_ui_d3d11_bridge PROPERTIES AUTOMOC ON)
    dvs_apply_project_warnings(dvs_ui_d3d11_bridge)
    dvs_register_architecture_target(dvs_ui_d3d11_bridge)
    set_target_properties(dvs_ui_d3d11_bridge PROPERTIES FOLDER "Adapters/UI")

    # Build-time description of the Dvs.Ui module for QML tooling (qmllint/qmlls). The
    # foreign wrappers live here, the wrapped classes stay in dvs_ui_d3d11_bridge; the
    # generated .qmltypes is consumed through an import path, never linked at runtime.
    # See docs/adr/0006-qml-type-registration.md.
    add_library(
        dvs_ui_qml_types
        STATIC
            qmltypes/DvsQmlTypes.cpp
            qmltypes/DvsQmlTypes.h
    )
    target_include_directories(dvs_ui_qml_types PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/qmltypes")
    target_link_libraries(dvs_ui_qml_types PRIVATE dvs_ui_d3d11_bridge Qt6::Qml)
    set_target_properties(dvs_ui_qml_types PROPERTIES AUTOMOC ON)
    dvs_apply_project_warnings(dvs_ui_qml_types)
    dvs_register_architecture_target(dvs_ui_qml_types)
    set_target_properties(dvs_ui_qml_types PROPERTIES FOLDER "Adapters/UI")

    # qmltyperegistrar reads the wrappers from this target's aggregated moc JSON and the
    # wrapped members from the bridge's; the tooling module is generated, never compiled
    # into a registration function (see the ADR for why the generated C++ is unused).
    qt6_extract_metatypes(dvs_ui_d3d11_bridge)
    qt6_extract_metatypes(dvs_ui_qml_types)

    set(
        DVS_QML_TYPES_IMPORT_DIR
        "${CMAKE_BINARY_DIR}/qml-imports"
        CACHE INTERNAL "Import directory that exposes the generated Dvs.Ui .qmltypes to QML tooling"
    )
    set(dvs_qml_types_module_dir "${DVS_QML_TYPES_IMPORT_DIR}/Dvs/Ui")
    configure_file(qmltypes/Dvs.Ui.qmldir.in "${dvs_qml_types_module_dir}/qmldir" @ONLY)
    add_custom_command(
        OUTPUT "${dvs_qml_types_module_dir}/dvs.qmltypes"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${dvs_qml_types_module_dir}"
        COMMAND
            "$<TARGET_FILE:Qt6::qmltyperegistrar>"
            "--generate-qmltypes" "${dvs_qml_types_module_dir}/dvs.qmltypes.raw"
            "--import-name" "Dvs.Ui"
            "--major-version" "1"
            "--minor-version" "0"
            "--foreign-types"
            "$<TARGET_PROPERTY:dvs_ui_d3d11_bridge,INTERFACE_QT_META_TYPES_BUILD_FILE>"
            "$<TARGET_PROPERTY:dvs_ui_qml_types,INTERFACE_QT_META_TYPES_BUILD_FILE>"
        # moc spells Q_PROPERTY(qreal ...) with the C++ name; QML tooling knows the type as
        # "double". Normalize the generated description and fail loudly if a spelling
        # survives that qmllint could not resolve (see cmake/NormalizeQmlTypes.cmake).
        COMMAND
            "${CMAKE_COMMAND}"
            "-DINPUT=${dvs_qml_types_module_dir}/dvs.qmltypes.raw"
            "-DOUTPUT=${dvs_qml_types_module_dir}/dvs.qmltypes"
            -P
            "${PROJECT_SOURCE_DIR}/cmake/NormalizeQmlTypes.cmake"
        DEPENDS
            dvs_ui_d3d11_bridge
            dvs_ui_qml_types
            "${PROJECT_SOURCE_DIR}/cmake/NormalizeQmlTypes.cmake"
            "$<TARGET_PROPERTY:dvs_ui_d3d11_bridge,INTERFACE_QT_META_TYPES_BUILD_FILE>"
            "$<TARGET_PROPERTY:dvs_ui_qml_types,INTERFACE_QT_META_TYPES_BUILD_FILE>"
        COMMENT "Generating the Dvs.Ui .qmltypes for QML tooling"
        VERBATIM
    )
    add_custom_target(
        dvs_ui_qml_types_generate
        ALL
        DEPENDS "${dvs_qml_types_module_dir}/dvs.qmltypes"
    )
    set_target_properties(dvs_ui_qml_types_generate PROPERTIES FOLDER "Adapters/UI")
endif()

# Stable aggregate consumed by the application and existing tests.
add_library(dvs_ui_qml INTERFACE)
add_library(dvs::ui_qml ALIAS dvs_ui_qml)
target_link_libraries(dvs_ui_qml INTERFACE dvs_ui_models)
if(DVS_BUILD_ADAPTERS)
    target_link_libraries(dvs_ui_qml INTERFACE dvs_ui_d3d11_bridge)
endif()
dvs_register_architecture_target(dvs_ui_qml)
set_target_properties(dvs_ui_qml PROPERTIES FOLDER "Adapters")
