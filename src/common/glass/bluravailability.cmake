# SPDX-License-Identifier: GPL-2.0-or-later

function(chengyu_use_blur_availability target)
    if(NOT TARGET chengyu_blur_availability)
        find_package(Qt6 REQUIRED COMPONENTS DBus Gui WaylandClient)
        find_package(KF6Config CONFIG REQUIRED)
        find_package(KF6WindowSystem CONFIG REQUIRED)
        find_package(PkgConfig REQUIRED)
        pkg_get_variable(wayland_protocols_dir wayland-protocols pkgdatadir)

        add_library(chengyu_blur_availability STATIC
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/bluravailability.cpp"
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/bluravailability.h"
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/glassprofilewatcher.cpp"
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/glassprofilewatcher.h"
        )
        set_target_properties(chengyu_blur_availability PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)
        target_compile_features(chengyu_blur_availability PRIVATE cxx_std_17)
        target_link_libraries(chengyu_blur_availability PRIVATE Qt6::DBus Qt6::Gui Qt6::WaylandClient KF6::ConfigCore KF6::WindowSystem)
        qt6_generate_wayland_protocol_client_sources(chengyu_blur_availability PRIVATE_CODE
            FILES "${wayland_protocols_dir}/staging/ext-background-effect/ext-background-effect-v1.xml")
    endif()
    target_link_libraries(${target} PRIVATE chengyu_blur_availability)
endfunction()
