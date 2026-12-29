# SPDX-License-Identifier: BSD-3-Clause
add_executable(chengyu-welcome main.cpp ../../common/settings/themepreviewwatcher.h)
target_link_libraries(chengyu-welcome PRIVATE Qt::DBus Qt::Quick KF6::ConfigCore KF6::WindowSystem)
set(glass_surface "${CMAKE_CURRENT_SOURCE_DIR}/../../workspace/components/containmentlayoutmanager/qml/ChengyuGlassSurface.qml")
set_source_files_properties("${glass_surface}" PROPERTIES QT_RESOURCE_ALIAS ChengyuGlassSurface.qml)
qt_add_resources(chengyu-welcome "welcome" PREFIX "/welcome" FILES Welcome.qml "${glass_surface}")
include(../../common/glass/bluravailability.cmake)
chengyu_use_blur_availability(chengyu-welcome)

install(TARGETS chengyu-welcome DESTINATION ${KDE_INSTALL_BINDIR})
