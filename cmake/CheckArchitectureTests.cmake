cmake_minimum_required(VERSION 4.4)

# Configure actual dependency graphs without a compiler or the desktop dependencies.
function(check_graph name source extra expected)
    set(root "${DVS_TEST_ROOT}/${name}")
    file(MAKE_DIRECTORY "${root}/src/module/nested")
    file(WRITE "${root}/CMakeLists.txt"
        "cmake_minimum_required(VERSION 4.4)\nproject(Probe NONE)\n"
        "include([[${DVS_ARCHITECTURE}]])\nadd_subdirectory(src/module)\n"
        "dvs_validate_architecture()\n")
    file(WRITE "${root}/src/module/CMakeLists.txt" [=[
        add_library(dvs_domain INTERFACE)
        add_library(dvs_application INTERFACE)
        add_library(dvs::domain ALIAS dvs_domain)
        add_library(dvs::application ALIAS dvs_application)
        add_library(dvs_qt_core_dependencies INTERFACE)
        add_library(dvs::qt_core_dependencies ALIAS dvs_qt_core_dependencies)
        dvs_register_architecture_target(dvs_domain)
        dvs_register_architecture_target(dvs_application)
        add_subdirectory(nested)
    ]=] "\n${source}\n")
    file(WRITE "${root}/src/module/nested/CMakeLists.txt" "${extra}\n")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -G "${DVS_GENERATOR}" -S "${root}" -B "${root}/build"
        RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err
    )
    if(expected STREQUAL "pass")
        if(status EQUAL 0)
            return()
        endif()
    elseif(NOT status EQUAL 0 AND err MATCHES "${expected}")
        return()
    endif()
    message(SEND_ERROR "${name}: expected ${expected}, got ${status}\n${out}\n${err}")
endfunction()

check_graph(inward "target_link_libraries(dvs_application INTERFACE dvs::domain)" "" pass)
check_graph(conditional "target_link_libraries(dvs_application INTERFACE $<BUILD_INTERFACE:dvs_domain>)" "" pass)
check_graph(direct "set_property(TARGET dvs_application PROPERTY LINK_LIBRARIES $<BUILD_INTERFACE:dvs_domain>)" "" pass)
check_graph(reverse "set_property(TARGET dvs_domain PROPERTY LINK_LIBRARIES dvs::application)" "" "Forbidden .*dependency edge")
check_graph(outward "target_link_libraries(dvs_domain INTERFACE dvs_application)" "" "Forbidden .*dependency edge")
check_graph(alias "target_link_libraries(dvs_domain INTERFACE dvs::application)" "" "Forbidden .*dependency edge")
check_graph(wrapped "target_link_libraries(dvs_domain INTERFACE $<LINK_ONLY:dvs::application>)" "" "Forbidden .*dependency edge")
check_graph(qt "target_link_libraries(dvs_domain INTERFACE dvs::qt_core_dependencies)" "" "Framework/native dependency")
check_graph(nested "" "add_library(Unregistered INTERFACE)" "Production target 'Unregistered'")
check_graph("checkout (copy)" "add_library(Unregistered INTERFACE)" "" "Production target 'Unregistered'")
