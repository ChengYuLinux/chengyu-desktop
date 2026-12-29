# SPDX-License-Identifier: GPL-2.0-or-later
add_definitions(-DTRANSLATION_DOMAIN=\"kcm_chengyupanels\")
kcmutils_add_qml_kcm(kcm_chengyupanels SOURCES chengyupanels.cpp)
target_link_libraries(kcm_chengyupanels PRIVATE KF6::KCMUtilsQuick KF6::ConfigCore KF6::I18n Qt::DBus Qt::Widgets Qt::Qml)
