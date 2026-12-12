include_guard(GLOBAL)

function(dvs_register_architecture_target target)
    if(NOT TARGET "${target}")
        message(FATAL_ERROR "Cannot register missing architecture target: ${target}")
    endif()

    get_property(registered GLOBAL PROPERTY DVS_ARCHITECTURE_TARGETS)
    if(target IN_LIST registered)
        message(FATAL_ERROR "Architecture target registered more than once: ${target}")
    endif()

    set_property(GLOBAL APPEND PROPERTY DVS_ARCHITECTURE_TARGETS "${target}")
endfunction()

function(_dvs_allowed_dependencies target outputVariable)
    if(target STREQUAL "dvs_domain")
        set(allowed)
    elseif(target STREQUAL "dvs_application")
        set(allowed dvs_domain)
    elseif(target STREQUAL "dvs_presentation_contract")
        set(allowed)
    elseif(target STREQUAL "dvs_windows_support")
        set(allowed dvs_application)
    elseif(target STREQUAL "dvs_graphics_d3d11")
        set(allowed dvs_application dvs_presentation_contract)
    elseif(target STREQUAL "dvs_platform_windows")
        set(allowed dvs_windows_support dvs_graphics_d3d11)
    elseif(target STREQUAL "dvs_ui_models")
        set(allowed dvs_application dvs_presentation_contract)
    elseif(target STREQUAL "dvs_ui_d3d11_bridge")
        set(
            allowed
            dvs_ui_models
            dvs_graphics_d3d11
            dvs_presentation_contract
        )
    elseif(target STREQUAL "dvs_ui_qml_types")
        # Tooling-only module: the QML_FOREIGN wrappers describe the bridge's types, so the
        # only project edge is the bridge itself. Nothing links this leaf.
        set(allowed dvs_ui_d3d11_bridge)
    elseif(target STREQUAL "dvs_ui_qml")
        set(allowed dvs_ui_models dvs_ui_d3d11_bridge)
    elseif(target STREQUAL "dvs_media_ffmpeg")
        set(
            allowed
            dvs_application
            dvs_windows_support
            dvs_graphics_d3d11
        )
    elseif(target STREQUAL "dvs_persistence_json")
        set(allowed dvs_application dvs_windows_support)
    elseif(target STREQUAL "CompareStationShell")
        set(allowed)
    elseif(target STREQUAL "dvs_shell_registration")
        # Leaf adapter: the per-user Explorer registration depends on nothing else in the project.
        set(allowed)
    elseif(target STREQUAL "dvs_hlsl_header_compiler")
        # Build-time shader bytecode generator: leaf executable with no project dependencies.
        set(allowed)
    elseif(target MATCHES "^CompareStation(Cli)?$")
        set(
            allowed
            dvs_platform_windows
            dvs_windows_support
            dvs_graphics_d3d11
            dvs_media_ffmpeg
            dvs_persistence_json
            dvs_shell_registration
            dvs_ui_qml
            dvs_ui_models
            dvs_ui_d3d11_bridge
        )
    else()
        message(FATAL_ERROR "No architecture rule exists for target: ${target}")
    endif()

    set(${outputVariable} "${allowed}" PARENT_SCOPE)
endfunction()

function(_dvs_reject_forbidden_core_dependency target dependency)
    if(target MATCHES "^dvs_(domain|application|presentation_contract)$" AND
       dependency MATCHES
       "(Qt[0-9]+::|PkgConfig::DVS_FFMPEG|nlohmann_json::|GTest::|ZLIB::ZLIB|dvs(::|_)(qt|qt_core|ffmpeg|json|test)_dependencies|(^|[^A-Za-z0-9_])(avcodec|avformat|avutil|swscale|d3d11|dxgi|d2d1|dwmapi|gdiplus|user32|shell32|advapi32|ole32|psapi|shlwapi|windowscodecs)([^A-Za-z0-9_]|$))")
        message(
            FATAL_ERROR
            "Framework/native dependency is forbidden in ${target}: ${dependency}"
        )
    endif()
    if(target STREQUAL "dvs_ui_models" AND
       dependency MATCHES
       "(Qt[0-9]+::(Quick|Qml|Gui|Widgets|Network|ShaderTools)|dvs(::|_)(qt_dependencies|ffmpeg_dependencies)|(^|[^A-Za-z0-9_])(avcodec|avformat|avutil|swscale|d3d11|dxgi|d2d1|dwmapi|gdiplus|user32|shell32)([^A-Za-z0-9_]|$))")
        message(
            FATAL_ERROR
            "Graphics/Quick/native dependency is forbidden in ${target}: ${dependency}"
        )
    endif()
endfunction()

function(_dvs_verify_all_src_targets_registered directory registered)
    set(srcRoot "${CMAKE_SOURCE_DIR}/src")
    get_directory_property(processedSubdirs DIRECTORY "${directory}" SUBDIRECTORIES)
    foreach(subdir IN LISTS processedSubdirs)
        cmake_path(IS_PREFIX srcRoot "${subdir}" NORMALIZE underSrc)
        if(NOT underSrc)
            continue()
        endif()
        _dvs_verify_all_src_targets_registered("${subdir}" "${registered}")
        get_directory_property(dirTargets DIRECTORY "${subdir}" BUILDSYSTEM_TARGETS)
        if(NOT dirTargets)
            continue()
        endif()
        foreach(dirTarget IN LISTS dirTargets)
            get_target_property(targetType "${dirTarget}" TYPE)
            if(targetType STREQUAL "UTILITY")
                continue()
            endif()
            if(dirTarget MATCHES "_(autogen|qmltyperegistration|qmllint|tooling|resources|qmlcache)" OR
               dirTarget MATCHES "^(qt_|Qt6::)" OR
               dirTarget MATCHES "^dvs_.*_dependencies$")
                continue()
            endif()
            if(NOT dirTarget IN_LIST registered)
                message(
                    FATAL_ERROR
                    "Production target '${dirTarget}' in '${subdir}' was not registered with "
                    "dvs_register_architecture_target(). Every target under src/ must declare "
                    "its allowed dependency edges in cmake/Architecture.cmake."
                )
            endif()
        endforeach()
    endforeach()
endfunction()

function(dvs_validate_architecture)
    get_property(registered GLOBAL PROPERTY DVS_ARCHITECTURE_TARGETS)
    if(NOT registered)
        message(FATAL_ERROR "No production targets were registered for architecture validation.")
    endif()
    _dvs_verify_all_src_targets_registered("${CMAKE_SOURCE_DIR}" "${registered}")

    foreach(target IN LISTS registered)
        _dvs_allowed_dependencies("${target}" allowed)

        # Link interfaces can contain aliases and LINK_ONLY wrappers even when the original
        # call was a plain PRIVATE link. Apply the same edge policy to both representations.
        get_property(direct TARGET "${target}" PROPERTY LINK_LIBRARIES)
        get_property(interface TARGET "${target}" PROPERTY INTERFACE_LINK_LIBRARIES)
        foreach(dependency IN LISTS direct interface)
            _dvs_reject_forbidden_core_dependency("${target}" "${dependency}")
            # Inspect literal target names in every branch of a generator expression.
            string(REGEX MATCHALL "[A-Za-z0-9_.+-]+(::[A-Za-z0-9_.+-]+)*" names "${dependency}")
            foreach(name IN LISTS names)
                if(NOT TARGET "${name}")
                    continue()
                endif()
                get_target_property(resolved "${name}" ALIASED_TARGET)
                if(NOT resolved)
                    set(resolved "${name}")
                endif()
                _dvs_reject_forbidden_core_dependency("${target}" "${resolved}")
                if(resolved IN_LIST registered AND NOT resolved IN_LIST allowed)
                    message(FATAL_ERROR
                        "Forbidden dependency edge: ${target} -> ${resolved} via ${dependency}. "
                        "See cmake/Architecture.cmake for the inward-only allow-list.")
                endif()
            endforeach()
        endforeach()
    endforeach()
endfunction()
