# DiskLens Pro — Native Qt 6 C++20 Windows Edition

A high-performance **Qt 6 / C++20** developer file manager, inline storage usage analyzer, and low-level Windows disk repair workstation engineered to outperform `cmd.exe`, PowerShell, and Windows Explorer.

## Key Capabilities

- **Raw Win32 Speed Engine (`Win32FastIO`)**:
  - Direct NTFS Master File Table (`$MFT`) enumeration via `FSCTL_ENUM_USN_DATA` (with automatic fallback to multi-threaded `FindFirstFileExW` using `FindExInfoBasic | FIND_FIRST_EX_LARGE_FETCH`).
  - Parallel POSIX-semantics permanent deletion (`FILE_DISPOSITION_INFO_EX` with `FILE_DISPOSITION_FLAG_POSIX_SEMANTICS | FILE_DISPOSITION_FLAG_IGNORE_READONLY_ATTRIBUTE`) over native `\\?\` NT 32,767-character long paths.
  - Multi-threaded unbuffered copying via `CopyFile2` (`COPY_FILE_NO_BUFFERING`).
- **Toggleable Storage Usage Analysis Mode (`Alt+S`)**:
  - Whenever enabled, every navigated folder computes parallel cumulative folder sizes and renders inline proportional disk usage bars (`DiskUsageBarDelegate`) + smart magnitude-scaled units (`B`, `KB`, `MB`, `GB`, `TB`) inside a virtualized `QAbstractTableModel` (`FolderUsageModel`).
- **Dual-Pane Developer Workspace (`Alt+D`)**:
  - Instant drive switcher, clickable breadcrumbs, inline filter, one-click dev artifact purge (`node_modules`, `target`, `build`, `.venv` — protecting `.git`), and live Windows Restart Manager (`RmStartSession` / `RmGetList`) locked-handle inspector.
- **Storage Analytics & Exact SHA-256 Duplicates (`Alt+2`)**:
  - Interactive squarified `TreemapWidget` with drill-down, file type breakdown, top large files, and two-stage byte-size + FIPS 180-4 SHA-256 duplicate finder.
- **Search, Rule Organizer & Project Templates (`Alt+3`)**:
  - Substring, glob, and safe regex search, dev artifact & `>260 MAX_PATH` filters, dry-run folder organizer with extensionless conflict safety, and hardened project template scaffolder.
- **15 Low-Level Windows Disk & Drive Repair Tools (`Alt+4`)**:
  - NTFS & `$MFT` internals, GPT/EFI/BCD boot recovery, NVMe SMART & forced TRIM/ReTrim, and Windows stack fixes (Long-Path registry policy, Restart Manager lock lookup, broken junction audit, VSS shadow storage cap, DISM+SFC pipeline) with UAC elevation (`ShellExecuteExW "runas"`) and `.ps1` script export.

## Building on Windows (Qt 6.8+ MinGW or MSVC)

### Quick Build via PowerShell
```powershell
cd qt-native
.\build_windows.ps1 -QtDir "C:\Qt\6.8.3\mingw_64"
```

### Manual CMake Build
```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="C:\Qt\6.8.3\mingw_64"
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### Automated Windows Binary via GitHub Actions
Push this folder to GitHub to run `.github/workflows/build-windows.yml`, which compiles, tests, runs `windeployqt`, and uploads a portable Windows x64 `DiskLensPro-Windows-x64.zip` artifact.

## Running Pure C++20 Core Unit Tests Anywhere (Linux / macOS / Windows)
```bash
g++ -std=c++20 -Wall -Wextra -Werror -pthread -Isrc \
  src/core/Win32FastIO.cpp \
  src/core/DuplicateAndSearchEngine.cpp \
  src/core/OrganizerAndTemplateEngine.cpp \
  src/core/DiskRepairEngine.cpp \
  tests/core_tests.cpp -o core_tests && ./core_tests
```
