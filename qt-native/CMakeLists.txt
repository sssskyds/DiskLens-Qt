cmake_minimum_required(VERSION 3.22)
project(DiskLensPro VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# ── Pure C++20 Core Library (zero Qt GUI dependency, testable anywhere) ──
add_library(disklens_core STATIC
    src/core/ByteFormatter.h
    src/core/FileSystemNode.h
    src/core/Win32FastIO.h
    src/core/Win32FastIO.cpp
    src/core/DuplicateAndSearchEngine.h
    src/core/DuplicateAndSearchEngine.cpp
    src/core/OrganizerAndTemplateEngine.h
    src/core/OrganizerAndTemplateEngine.cpp
    src/core/DiskRepairEngine.h
    src/core/DiskRepairEngine.cpp
)

target_include_directories(disklens_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if (MSVC)
    target_compile_options(disklens_core PRIVATE /W4 /utf-8 /O2)
    target_compile_definitions(disklens_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
else()
    target_compile_options(disklens_core PRIVATE -Wall -Wextra -Wpedantic)
    if (WIN32)
        target_compile_definitions(disklens_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
    endif()
endif()

if (WIN32)
    target_link_libraries(disklens_core PUBLIC
        advapi32
        shell32
        rstrtmgr
        bcrypt
        ole32
        shlwapi
    )
endif()

# ── C++20 Core Unit Tests ──
option(DISKLENS_BUILD_TESTS "Build pure C++20 core unit tests" ON)
if (DISKLENS_BUILD_TESTS)
    enable_testing()
    add_executable(disklens_core_tests tests/core_tests.cpp)
    target_link_libraries(disklens_core_tests PRIVATE disklens_core)
    add_test(NAME DiskLensCoreTests COMMAND disklens_core_tests)
endif()

# ── Native Qt 6 Desktop Application ──
option(DISKLENS_BUILD_GUI "Build Qt6 Widgets GUI executable" ON)
if (DISKLENS_BUILD_GUI)
    find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Concurrent)
    message(STATUS "Building DiskLens Pro with Qt ${Qt6_VERSION}")

    set(GUI_SOURCES
        src/main.cpp
        src/ui/MainWindow.h
        src/ui/MainWindow.cpp
        src/ui/models/FolderUsageModel.h
        src/ui/models/FolderUsageModel.cpp
        src/ui/delegates/DiskUsageBarDelegate.h
        src/ui/delegates/DiskUsageBarDelegate.cpp
        src/ui/widgets/ExplorerPaneWidget.h
        src/ui/widgets/ExplorerPaneWidget.cpp
        src/ui/widgets/TreemapWidget.h
        src/ui/widgets/TreemapWidget.cpp
        src/ui/views/ExplorerView.h
        src/ui/views/ExplorerView.cpp
        src/ui/views/StorageAnalyticsView.h
        src/ui/views/StorageAnalyticsView.cpp
        src/ui/views/SearchAutomateView.h
        src/ui/views/SearchAutomateView.cpp
        src/ui/views/DriveRepairView.h
        src/ui/views/DriveRepairView.cpp
        resources.qrc
    )

    add_executable(DiskLensPro ${GUI_SOURCES})

    target_include_directories(DiskLensPro PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    )

    if (MINGW)
        # Hide console window cleanly without triggering Qt6EntryPoint UCRT linker bugs
        target_link_options(DiskLensPro PRIVATE "-mwindows")
        set_target_properties(DiskLensPro PROPERTIES QT_NO_ENTRYPOINT TRUE)
    elseif (MSVC)
        set_target_properties(DiskLensPro PROPERTIES WIN32_EXECUTABLE TRUE)
        target_compile_options(DiskLensPro PRIVATE /W4 /utf-8 /O2)
    endif()

    target_link_libraries(DiskLensPro PRIVATE
        disklens_core
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Concurrent
    )
endif()
