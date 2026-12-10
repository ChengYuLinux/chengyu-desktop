add_definitions(-DTRANSLATION_DOMAIN=\"kcm_baloofile\")

kcmutils_add_qml_kcm(kcm_baloofile)

target_sources(kcm_baloofile PRIVATE
    kcm.cpp
    fileexcludefilters.cpp
    filteredfoldermodel.cpp
    baloodata.cpp
)

target_link_libraries(kcm_baloofile PRIVATE
    KF6::CoreAddons
    KF6::KCMUtils
    KF6::I18n
    KF6::Solid
    KF6::Baloo
    KF6::KCMUtilsQuick
    KF6::KIOCore
    Qt::DBus
    Qt::Widgets
    Qt::Qml
)

add_executable(chengyu-baloo-project-scan projectbuildoutputhelper.cpp projectbuildoutputs.cpp)
target_link_libraries(chengyu-baloo-project-scan PRIVATE KF6::Baloo Qt::Core)
# Keep uninstalled KCM builds usable without a system installation of the helper.
set_target_properties(chengyu-baloo-project-scan PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<TARGET_FILE_DIR:kcm_baloofile>")
add_dependencies(kcm_baloofile chengyu-baloo-project-scan)
target_compile_definitions(kcm_baloofile PRIVATE PROJECT_SCAN_HELPER_PATH="${KDE_INSTALL_FULL_LIBEXECDIR}/chengyu-baloo-project-scan")
install(TARGETS chengyu-baloo-project-scan DESTINATION "${KDE_INSTALL_LIBEXECDIR}")
