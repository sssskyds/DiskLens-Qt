# DiskLens-Qt v2 — QA Report (static only)

**Date:** 2026-11-28

## v2.1 — real Windows build, 2026-11-28 (MSVC 19.51, Qt 6.8.3)

The first real build on Windows failed to compile with 3 distinct errors
(static QA had missed all three). Fixed in v2.1; not yet re-built:

1. `TemplateService.cpp` — local `QString error;` in `addTemplate()` /
   `updateTemplate()` shadowed the `error()` signal, so `emit error(...)`
   failed with C2064. Renamed the local to `validationError`.
2. `DetailsPane.cpp:126`, `BrowserView.cpp:107` — `Qt::DefaultLocaleShortDate`
   was removed in Qt 6. Replaced with `QLocale().toString(dt, QLocale::ShortFormat)`
   (the documented Qt 6 replacement).
3. `DetailsPane.cpp:182`, `HomeView.cpp:162` — `std::min(5, vec.size())` is
   ambiguous on MSVC because `QVector::size()` is `qsizetype` in Qt 6 vs
   `int` literal. Cast the literal to `qsizetype`.
4. `build-windows.bat` — was LF-only with a Unicode em-dash; rewritten
   CRLF / ASCII only.

The `Could NOT find WrapVulkanHeaders` message during configure is a
harmless warning; configure succeeded.
**Honest caveat up front:** this project was **not compiled, linked, or
run**. There is no Qt toolchain on the build machine (cmake/g++ only,
no qmake/Qt libraries), so no compile or runtime verification was
possible. Everything below is static / read-only checking. The user's
Windows Qt 6.8 build (`build-windows.bat`) is the proof step.

## What was checked — PASSED

| Check | Result |
|---|---|
| Brace/paren/bracket balance, all 52 `.cpp`/`.h` files (comment/string/raw-string aware strip) | **PASS — 52/52 balanced, 0 unbalanced** |
| Quoted `#include "..."` resolves to a file in the tree | **PASS — 0 missing** |
| Every source listed in `CMakeLists.txt` exists on disk | **PASS — 53/53 listed, 0 missing** |
| Every `.cpp`/`.h` on disk is listed in `CMakeLists.txt` | **PASS — 0 unlisted** (one fix during assembly: `RadialGauge` was listed by mistake and removed — it does not exist in v2) |
| CMake variables | **PASS — only `${SOURCES}` and `${PROJECT_VERSION}`, both defined; no undefined `${UI_SOURCES}` etc.** |
| `TODO` / `STUB` / dummy / demo strings | **PASS — 0** (2 hits for the word "fake" are comments saying "no fake results" / "never inject a fake tree row") |
| Emoji in UI strings (`src/`, `styles/`) | **PASS — 0** |
| DuplicateService: SHA-256, no MD5, no partial hash | **PASS — `QCryptographicHash::Sha256` (DuplicateService.cpp ~L182); only "partial" mention is a comment "do not trust a partial hash"** |
| `QTableWidget` in Browser | **PASS — none; Browser uses `QTableView` + model. Only `OrganizerView` uses `QTableWidget` for its small rule table (documented choice)** |
| `Q_OBJECT` present | **24 files with `Q_OBJECT`** |
| Cross-file API calls (spot-checked) | **PASS — `ScanService::startScan(path,int)`, `getScanResult()`, `getFilesCount()`; `DuplicateService::searchCompleted(bool)` / `searchFinished(bool)`; `SearchService::searchFinished(qint64,bool)` / `resultsBatch` / `searchError`; `FileSystemNode::getParent()`; `FileTypeService::analyzeFileTypes()` → `CategoryStat`; `OrganizerService::previewFromTemplate/applyTemplate/isSafeTargetFolder`; `TemplateService::templates/addTemplate/updateTemplate/removeTemplate/duplicateTemplate/templateById`; `DeleteDialog::ask()` / `result()`; `ExportDialog(root,parent)`** |

## Integration fixes made by the coordinator during assembly

The three parallel builders each delivered coherent parts, but
`MainWindow` did not instantiate the Tools pages, so `toolRequested()`
went nowhere. Fixed in `MainWindow.h/.cpp`:

- `ToolsView`, `CleanupView`, `OrganizerView` added as centre pages
  3/4/5; `toolRequested` is self-connected to `onToolRequested()` /
  `showTool()` (`organise`/`templates` → Organizer, `cleanup` →
  Cleanup, everything else → Tools).
- `onScanCompleted()` now also calls `ToolsView::setScanResult()`,
  `CleanupView::setScanResult()`, `OrganizerView::setRootPath()`, and
  sets the protected scan root on `FileOperationService` and
  `ShellIntegrationService`.
- `onExportTriggered()` now actually opens `ExportDialog` (was only
  emitting `exportRequested()`).
- Per-item actions are now handled: `delete` → `DeleteDialog` +
  guarded `FileOperationService`; `rename` → `QInputDialog` +
  `renameFile()`; `organise`/`duplicates`/`cleanup`/`analyse` →
  Tools pages. Details-pane actions share the same handling.
- Cleanup batch delete asks once per path via `DeleteDialog`
  (permanent choice is never taken silently for a batch).

## P0 fixes — where they are (approximate line numbers, read-back)

- `src/core/services/FileOperationService.cpp` ~L115–175
  `deletePermanently()`: symlink-first, refuse empty/root/home/
  protected root; `moveToTrash()` ~L60–110: Qt < 5.15 returns false,
  `FOF_WANTNUKEWARNING`, `fAnyOperationsAborted` checked.
- `src/core/services/DuplicateService.cpp` ~L160, ~L195, ~L225, ~L255:
  SHA-256 64 KB chunks, `sameFileIdentity()` (dev/inode), atomic
  cancel reset only in `startSearch()`, cancel clears results and
  emits `searchFinished(false)`.
- `src/core/services/OrganizerService.cpp`: apply-time re-check
  (`destExistsNow`), duplicate-destination `QSet` in preview/apply,
  canonical self-move skip, `isSafeTargetFolder()` /
  `safeDestinationPath()`, `resolveConflict()` returns empty on
  exhaustion.
- `src/core/services/ExportService.cpp`: atomic cancel, check before
  `commit()` → `cancelWriting()` + `finished(false)`,
  `ExportWorker::csvField()` formula guard, toggles honoured in all
  formats, null-root guard, `maxDepth` clamped 1..50.
- `src/core/services/SearchService.cpp` ~L45–95, ~L150: regexes
  compiled once + `isValid()`, `followSymlinks=false` default,
  cancel checked between files/lines.
- `src/core/services/ScanService.cpp/.h`: `ScanOptions` snapshotted
  from `SettingsManager` on the GUI thread, only `isFile()` counted,
  `getSkippedCount()` / `getSkippedPaths()` (capped 1000), depth
  clamped 0..50, iterative `QDirIterator` traversal.

## What was NOT checked — FAILED / not possible on this VM

- **Compile: NOT CHECKED** — no Qt 6 headers/libs on this VM.
  Possible compile risks a real build may surface: MOC on 24
  `Q_OBJECT` classes, `std::clamp` include in `MainWindow.cpp`
  (uses `<algorithm>`, present), `QPointer` init-capture in tools
  code (C++17, fine in principle), signal/slot signature mismatches
  that only MOC/connect-time checks catch, and any Qt 6.5 vs 6.8
  API drift.
- **Run / runtime behaviour: NOT CHECKED** — no binary was produced.
- **No unit tests** in the tree; none were run.
- **No CI** in this tree.

## Known limitations (carried from the builders, not hidden)

1. After a delete, the in-memory scan tree is stale for that path;
   rescan to refresh (status bar says so after a delete).
2. A permission-denied directory cannot be detected via
   `QDirIterator` — it looks like an empty folder, not a skipped
   one (`ScanService.h` documents this).
3. Non-Windows removable-drive detection remains a heuristic.
4. `ExportService` destructor waits without timeout after
   cancelling — deliberate (never destroy a running `QThread`), but
   it can block shutdown if a worker is stuck.
5. `HomeView` duplicate figure is an **estimate** (same size +
   extension groups), explicitly labelled as such — not a hash result.
6. Treemap cells below the 4 px minimum are drawn small rather than
   merged (merge-into-Other applies at depth/count pruning).
7. Quick Access / breadcrumb navigation to a path outside the
   current scan tree is a no-op in the browser until that path is
   scanned.
8. `MainWindow` uses plain `QSettings("DiskLens","DiskLens")` for
   geometry/last-path instead of `SettingsManager`; scan depth is
   hardcoded 4 (2 for network) in `MainWindow`, not read from
   `SettingsManager` there (the scan itself honours the settings
   snapshot via `ScanService::startScan(path, int)`).
9. The v1 project-template scaffolding was removed entirely
   (`TemplateService` is Organizer-templates only).

## Counts (`wc -l`, final tree)

- Files: 59 total
- C++ files: 52 (26 `.cpp` + 26 `.h`), **9,834 lines**
- `dark_theme.qss`: 667 lines; `resources.qrc`: 5 lines
- CMakeLists.txt 113, README.md 140, QA_REPORT.md 121,
  build-windows.bat 26 lines
