# SPDX-FileCopyrightText: 2026 Pascal Klose
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.25)

project(istar-wheelstar VERSION 0.1 LANGUAGES CXX)

set(QT_MIN_VERSION 6.8.0)
set(KF_MIN_VERSION 6.8.0)

# What every Istarlabs KDE application starts with: https://github.com/Istarlabs/istar-common
# The third version number is the git height, counted as Scripts/rpm.py counts it; then ECM, the KDE settings and
# C++26.
include(external/istar-common/cmake/IstarProject.cmake)
istar_git_version()
istar_kde_defaults(${KF_MIN_VERSION})

# KDECompilerSettings turns exceptions off; std::jthread and the standard containers expect them.
kde_enable_exceptions()

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Concurrent Gui Network Sql Widgets Qml Quick QuickControls2 Test)
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS
    I18n
    CoreAddons
    Config
    Crash
    DBusAddons
    GlobalAccel
    Notifications
    StatusNotifierItem
    WindowSystem
    Kirigami
)

# Loaded only at run time (the QML modules), but a build that cannot find it would produce a program whose window fails.
find_package(KF6KirigamiAddons REQUIRED)
find_package(KF6QuickCharts ${KF_MIN_VERSION} REQUIRED)

# Profiles and preferences are TOML.
find_package(tomlplusplus 3 REQUIRED)

find_package(PkgConfig REQUIRED)
pkg_check_modules(UDEV REQUIRED IMPORTED_TARGET libudev)

# Istar::Kirigami: the Quick Controls style, Vulkan, the About data, raising the window. Istar::Quick: the shared QML
# parts. Before istar-truckdata,
# which adds istar-common as well but without the Kirigami part: only the first add counts.
set(ISTAR_COMMON_KIRIGAMI ON)
add_subdirectory(external/istar-common)

# Reads the save games and the game archives: https://github.com/Istarlabs/istar-truckdata
add_subdirectory(external/istar-truckdata)
add_subdirectory(external/istar-acdata)
add_subdirectory(src)
add_subdirectory(data)

ki18n_install(po)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)
