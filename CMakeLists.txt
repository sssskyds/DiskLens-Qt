cmake_minimum_required(VERSION 3.20)

project(DiskLens VERSION 1.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Widgets Gui Concurrent)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Widgets Gui Concurrent)

if (QT_VERSION_MAJOR EQUAL 6)
    message(STATUS "Found Qt ${Qt6_VERSION}")
else()
    message(STATUS "Found Qt ${Qt5_VERSION}")
endif()

set(SOURCES
    src/main.cpp

    src/app/SettingsManager.h
    src/app/SettingsManager.cpp

    src/core/models/VolumeInfo.h
    src/core/models/FileSystemNode.h
    src/core/models/FileSystemNode.cpp

    src/core/services/VolumeService.h
    src/core/services/VolumeService.cpp
    src/core/services/ScanService.h
    src/core/services/ScanService.cpp
    src/core/services/LargeFileService.h
    src/core/services/LargeFileService.cpp
    src/core/services/FileTypeService.h
    src/core/services/FileTypeService.cpp
    src/core/services/DuplicateService.h
    src/core/services/DuplicateService.cpp
    src/core/services/FileOperationService.h
    src/core/services/FileOperationService.cpp
    src/core/services/SearchService.h
    src/core/services/SearchService.cpp
    src/core/services/ExportService.h
    src/core/services/ExportService.cpp
    src/core/services/OrganizerService.h
    src/core/services/OrganizerService.cpp
    src/core/services/TemplateService.h
    src/core/services/TemplateService.cpp

    src/platform/ShellIntegrationService.h
    src/platform/ShellIntegrationService.cpp

    src/ui/MainWindow.h
    src/ui/MainWindow.cpp

    src/ui/widgets/RadialGauge.h
    src/ui/widgets/RadialGauge.cpp
    src/ui/widgets/TreemapWidget.h
    src/ui/widgets/TreemapWidget.cpp
    src/ui/widgets/DonutChartWidget.h
    src/ui/widgets/DonutChartWidget.cpp

    src/ui/views/DashboardView.h
    src/ui/views/DashboardView.cpp
    src/ui/views/TreemapView.h
    src/ui/views/TreemapView.cpp
    src/ui/views/LargeFilesView.h
    src/ui/views/LargeFilesView.cpp
    src/ui/views/FileTypesView.h
    src/ui/views/FileTypesView.cpp
    src/ui/views/DuplicatesView.h
    src/ui/views/DuplicatesView.cpp
    src/ui/views/SearchOrganizerView.h
    src/ui/views/SearchOrganizerView.cpp
    src/ui/views/AdvancedSearchView.h
    src/ui/views/AdvancedSearchView.cpp
    src/ui/views/OrganizerView.h
    src/ui/views/OrganizerView.cpp
    src/ui/views/TemplatesView.h
    src/ui/views/TemplatesView.cpp

    src/ui/dialogs/ExportDialog.h
    src/ui/dialogs/ExportDialog.cpp

    resources.qrc
)

add_executable(DiskLens ${SOURCES})

target_include_directories(DiskLens PRIVATE src)

target_link_libraries(DiskLens PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Concurrent
)

if (WIN32)
    target_link_libraries(DiskLens PRIVATE Shell32 Ole32)
endif()

if (MINGW)
    target_link_options(DiskLens PRIVATE "-mwindows")
    set_target_properties(DiskLens PROPERTIES QT_NO_ENTRYPOINT TRUE)
endif()

if (MSVC)
    target_compile_options(DiskLens PRIVATE /W4 /permissive-)
else()
    target_compile_options(DiskLens PRIVATE -Wall -Wextra -Wpedantic)
endif()

install(TARGETS DiskLens DESTINATION bin)
