# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.20)
project(chengyu-union-preview LANGUAGES CXX)

find_package(Qt6 6.11 REQUIRED COMPONENTS Widgets QuickControls2 QuickWidgets)
find_package(Union 6.8.3 EXACT REQUIRED CONFIG)
add_library(union-preview-audit SHARED audit.cpp)
target_compile_features(union-preview-audit PRIVATE cxx_std_20)
target_link_libraries(union-preview-audit PRIVATE Qt6::Widgets Qt6::QuickControls2 Qt6::QuickWidgets Union::Union)
