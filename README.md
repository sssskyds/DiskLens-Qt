# DiskLens Qt v2 — File Manager

DiskLens v2 is a native C++/Qt 6 storage analyzer redesigned as a file
manager. The main focus is helping the user **understand what is on a
drive** — by folder, by type, by age — and then giving them the tools to
arrange files, remove clutter, and analyse, all in one place.

## What it does

- **Home — Understand Your Drive:** by-type breakdown with a takeaway,
  age/freshness buckets, health/clutter signals, and a Space Map treemap.
  No tools grid on Home — only a small link to Tools.
- **Browser:** a real file manager — drives in the sidebar, breadcrumb
  navigation, back/forward/up, global search, List/Grid/Treemap views,
  sortable file table (numeric sort on size/date, not formatted strings),
  right-click and `...` per-item actions, and a collapsible Details pane
  (size, location, modified, share of folder, Analysis, Actions).
- **Tools (separate menu):** Find Duplicates, Large Files Hunter,
  Auto-Organise, Cleanup Centre, Old & Unused, Analyse Any Folder —
  plus **Run All Checks**, which reports only and moves/deletes nothing.
- **Cleanup Centre:** clutter grouped by safety — Safe to clear /
  Review first / Archive, don't delete.
- **Auto-Organise:** template editor — select, create, duplicate,
  delete, rename templates; edit extension → folder rules
  (e.g. `.pdf` → Documents/Invoices); live preview; files with no rule
  stay put; Apply uses the selected template.
- **Delete dialog:** Cancel / Move to Recycle Bin (default, safe) /
  Delete Permanently (distinct red, warned: skips the Recycle Bin,
  cannot be undone). Permanent delete goes through the guarded
  `FileOperationService::deletePermanently()` only.
- **Export:** text, Markdown, CSV (with formula-injection guard and
  UTF-8 BOM), cancellable, atomic via `QSaveFile`.

## Prerequisites

- CMake 3.21+
- Qt **6.5+** — **6.8 LTS recommended** (Qt 5 is not supported in v2)
- Windows: MSVC 2022 64-bit. Linux: GCC 11+ / Clang 14+.

### Install Qt 6.8 on Windows

1. Download the Qt Online Installer from qt.io/download and run it.
2. Install **Qt 6.8 LTS**, ticking **MSVC 2022 64-bit**.
   Typical path: `C:\Qt\6.8.0\msvc2022_64` — it must contain
   `lib\cmake\Qt6Config.cmake`.
3. No-account alternative: `pip install aqtinstall`, then
   `aqt install-qt windows desktop 6.8.0 win64_msvc2022_64`.

## Build

### Windows

```bat
set QT_DIR=C:\Qt\6.8.0\msvc2022_64
build-windows.bat
```

This configures, builds Release, and runs `windeployqt` if it is on
PATH. The executable is `build\Release\DiskLens.exe`.

Manual equivalent:

```bat
cmake -S . -B build -DCMAKE_PREFIX_PATH=%QT_DIR% -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
windeployqt --release build\Release\DiskLens.exe
```

### Linux

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/DiskLens
```

## Project layout

```
src/main.cpp                    Entry point (QCommandLineParser, --version)
src/app/SettingsManager.*       QSettings, clamped on read and write
src/core/models/                FileSystemNode, VolumeInfo
src/core/services/              Scan, Volume, Duplicate (SHA-256),
                                LargeFile (bounded heap), FileType,
                                Search, Export, Organizer, Template,
                                FileOperation (delete guard)
src/platform/ShellIntegrationService.*  Reveal/open/trash, drive type
src/ui/MainWindow.*             3-pane QSplitter shell, wires Tools/Cleanup/
                                Organizer pages and the Delete/Export dialogs
src/ui/views/                   Home, Browser, Treemap, Tools, Cleanup,
                                Organizer (template editor)
src/ui/widgets/                 DetailsPane, TreemapWidget, DonutChartWidget
src/ui/dialogs/                 DeleteDialog, ExportDialog
styles/dark_theme.qss           Dark theme (cyan/violet, WCAG AA muted text)
```

## P0 fixes applied in v2 (see QA_REPORT.md for file:line)

- Delete guard: symlink removed itself before `exists()`; refuse
  empty/root/drive-root/home/scan-root; `moveToTrash()` on old Qt
  returns false instead of silently permanently deleting.
- Duplicates: full-file SHA-256 only (no MD5, no partial hash),
  hardlink/inode dedupe, atomic cancel, cancelled scan publishes
  no partial groups.
- Organizer: apply-time existence re-check, duplicate-destination
  detection in the batch, self-move skipped, traversal outside the
  source folder rejected, `resolveConflict()` never returns the
  occupied path.
- Export: cancel checked before `commit()` (cancelled = `cancelWriting`
  + `finished(false)`), CSV formula-injection guard, all format
  toggles honoured, null-root guard.
- Search: regex compiled once and validated, directory symlinks not
  followed by default.
- Scan: honours `includeHidden` + `ignoredPaths`, counts only regular
  files, reports skipped count/paths.

## What is NOT verified — read this first

**Review-level / static QA only. This project has NOT been compiled
or run.** There is no Qt toolchain on the machine that built it
(cmake/g++ only, no qmake/Qt libraries), so no compile, link, or
runtime check was possible. The user's Windows Qt 6.8 build
(`build-windows.bat`) is the proof step — see `QA_REPORT.md` for
exactly what was checked statically and what was not.

## Known limitations (honest)

- After a delete, the in-memory scan tree is stale for that path;
  rescan to refresh (the status bar says so after a delete).
- A permission-denied directory cannot be detected via
  `QDirIterator`, so it looks like an empty folder in a scan, not a
  skipped one (documented in `ScanService.h`).
- Non-Windows removable-drive detection is a heuristic
  (`VolumeService` / `ShellIntegrationService`).
- The v1 project-template scaffolding (`captureFromFolder`,
  arbitrary file creation from templates) was removed entirely —
  `TemplateService` now only persists/validates Organizer templates.
- No unit tests yet.
- CI: `.github/workflows/build.yml` builds Windows (Qt 6.8.3,
  MSVC 2022) and Linux (Qt 6.8.3, GCC) on push/PR to
  `master`, `main`, and `v2-filemanager`. Build-only — no
  7-Zip SFX packaging.
