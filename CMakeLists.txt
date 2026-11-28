cmake_minimum_required(VERSION 3.21)
project(DiskLens VERSION 2.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Qt 6.5+ required (6.8 LTS recommended). Qt 5 is NOT supported in v2.
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Gui Concurrent)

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

    src/ui/widgets/TreemapWidget.h
    src/ui/widgets/TreemapWidget.cpp
    src/ui/widgets/DonutChartWidget.h
    src/ui/widgets/DonutChartWidget.cpp
    src/ui/widgets/DetailsPane.h
    src/ui/widgets/DetailsPane.cpp

    src/ui/views/HomeView.h
    src/ui/views/HomeView.cpp
    src/ui/views/TreemapView.h
    src/ui/views/TreemapView.cpp
    src/ui/views/BrowserView.h
    src/ui/views/BrowserView.cpp
    src/ui/views/ToolsView.h
    src/ui/views/ToolsView.cpp
    src/ui/views/LargeFilesView.h
    src/ui/views/LargeFilesView.cpp
    src/ui/views/DuplicatesView.h
    src/ui/views/DuplicatesView.cpp
    src/ui/views/AdvancedSearchView.h
    src/ui/views/AdvancedSearchView.cpp
    src/ui/views/OldFilesView.h
    src/ui/views/OldFilesView.cpp
    src/ui/views/CleanupView.h
    src/ui/views/CleanupView.cpp
    src/ui/views/OrganizerView.h
    src/ui/views/OrganizerView.cpp

    src/ui/dialogs/ExportDialog.h
    src/ui/dialogs/ExportDialog.cpp
    src/ui/dialogs/DeleteDialog.h
    src/ui/dialogs/DeleteDialog.cpp

    resources.qrc
)

add_executable(DiskLens ${SOURCES})

# GUI app on Windows for every compiler (MSVC and MinGW alike).
# Do NOT add -mwindows / QT_NO_ENTRYPOINT: the two together produced
# WinMain link failures on MinGW-UCRT in v1.
if(WIN32)
    set_target_properties(DiskLens PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

target_include_directories(DiskLens PRIVATE src)

target_compile_definitions(DiskLens PRIVATE
    DISKLENS_VERSION="${PROJECT_VERSION}"
)

if(MSVC)
    target_compile_options(DiskLens PRIVATE /W4)
else()
    target_compile_options(DiskLens PRIVATE -Wall -Wextra -Wpedantic)
endif()

target_link_libraries(DiskLens PRIVATE
    Qt6::Core
    Qt6::Widgets
    Qt6::Gui
    Qt6::Concurrent
)

if(WIN32)
    target_link_libraries(DiskLens PRIVATE Shell32 Ole32)
endif()

install(TARGETS DiskLens DESTINATION bin)
