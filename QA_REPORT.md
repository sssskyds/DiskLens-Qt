# DiskLens-Qt v2 — QA Report (static only)

**Date:** 2026-11-28

## v2.2 — folder sizes visible, 2026-11-28 (user ran v2.1 on his PC)

The user ran the v2.1 build (Qt 6.8.3, MSVC 2022) and reported the built
app looks totally different from the web prototype and he cannot
visualise size. Screenshot evidence: every folder Size was "—", the
status bar said "Scan finished: 162463 files, 48847 folders, 258.2 GB"
while the drive card said 889.2 GB used of 953.4 GB, and the whole UI
was light-themed. Four root causes, all verified in the tree before
changing anything; all four fixed here:

1. **Folder sizes hidden in the list** — `BrowserView.cpp`
   `FileTableModel::data()`, SizeColumn DisplayRole, hardcoded
   `node->isDirectory() ? "—" : formatBytes(...)`. But
   `FileSystemNode::addSize()` already propagates file sizes up the
   parent chain during the scan, so a directory's `getSize()` IS the
   sum of its scanned descendants. Fix: show `formatBytes(getSize())`
   for directories too (numeric `Qt::UserRole` sort unchanged).
   `DetailsPane.cpp` already showed folder sizes; it now uses the
   same partial-size convention as the list.
2. **Scan too shallow** — default depth was 4 everywhere
   (`SettingsManager::DEFAULT_SCAN_DEPTH`, `ScanOptions::maxDepth`,
   `MainWindow::kDefaultScanDepth`, network 2–3). Directories deeper
   than 4 levels were kept as size-0 children and never descended
   into, so a C: scan totalled only ~258 GB of ~889 GB used. Fix:
   default depth **4 → 20** (SettingsManager, ScanOptions,
   `ScanService::startScan(path, int)` default), clamp 1..50 kept,
   cancel and worker-thread progress unchanged. Depth is now a
   **visible toolbar control** (Depth spinbox 1..50 + "Hidden"
   checkbox, next to the Scan button), persisted via
   `SettingsManager` (`scan/defaultDepth`, `scan/includeHidden`) and
   read by `MainWindow::startScan()`; both controls are disabled
   while a scan runs. A full-depth C: scan is slower — progress
   stays in the status bar on the worker thread, UI does not freeze.
   **Partial scans are now labelled, never silent:** `ScanWorker`
   marks a depth-pruned directory AND its ancestors
   `partiallyScanned` (new `FileSystemNode` flag); the list shows
   "≥ X" for a partial folder with size > 0 and "not scanned" for a
   pruned folder whose contents were never entered, with a tooltip
   explaining the depth limit; `onScanCompleted()` appends a
   "PARTIAL SCAN: N entries not fully scanned — totals are lower
   bounds" notice to the status bar and `HomeView` shows the same
   notice in its summary line (new `HomeView::setPartialScanNotice()`).
   Known gap, unchanged and documented: a permission-denied
   directory cannot be detected via `QDirIterator` — it looks empty,
   is NOT counted in the skipped total, and is not marked partial.
3. **Visualisation not where he lands** — HomeView (donut, by-type,
   treemap) already existed, but after a scan the centre page stayed
   on the Browser list. Fix: `onScanCompleted()` now calls
   `setCentrePage(0)` after a successful scan, so Home is the first
   thing seen. List / Treemap remain one toolbar click away.
4. **Dark theme never loaded** — `MainWindow::applyTheme()` opened
   `:/styles/dark_theme.qss`, but `resources.qrc` declares
   `<file>styles/dark_theme.qss</file>` under prefix `/styles`, so
   the real resource path is `:/styles/styles/dark_theme.qss` (RCC
   uses the file path as the alias unless `alias=` is given). The
   open failed silently (only a `qDebug` line) and the app ran with
   the default light theme — exactly the screenshot. Fix: added
   `alias="dark_theme.qss"` in `resources.qrc`; `applyTheme()` now
   tries the resource, then disk fallbacks beside the exe
   (`<exe>/styles/dark_theme.qss`, `<exe>/dark_theme.qss`,
   `./styles/dark_theme.qss`), and if all fail shows a VISIBLE
   status-bar warning (15 s) plus `qWarning`, instead of only
   `qDebug`. `build-windows.bat` now also copies
   `styles/dark_theme.qss` to `build/Release/styles/` next to the
   exe so the fallback exists in a local build.
5. Version bumped to **2.2.0** (`CMakeLists.txt`).

## v2.2, continued — drive card, Large Files, and every Tools entry

Three further user reports on the v2.1 build, all verified in the code
before fixing:

6. **Drive card not clickable** — `MainWindow::rebuildDrives()` built
   a QFrame card (name, used/free bar, info line) plus a small "Scan"
   button; only the button was wired, so clicking the card itself did
   nothing. Fix: the card, its name label, bar and info line now carry
   a pointing-hand cursor, a tooltip ("Open C: — click to browse it")
   and an `eventFilter` on MainWindow (installed on the card and its
   non-button children — clicks land on the child under the mouse, not
   the frame) routing to `onDriveCardClicked()`. Clicking a drive that
   is already scanned opens the Browser at that path
   (`onNavigateRequested`); clicking an unscanned drive starts its
   scan (browsing needs a scan tree, and silently doing nothing was
   the bug) with a status-bar message saying so. The Scan button is
   deliberately not filtered — it still just scans. The QSS already
   had a `QFrame.card:hover` state, so the hover highlight now has
   something to highlight.
7. **Large Files Hunter was a dead button** — sidebar / Tools menu /
   ToolsView card all routed `toolRequested("large-files")` →
   `showTool()` → ToolsView again. `LargeFileService::findLargeFiles()`
   only ran inside Run All Checks as one summary line. Fix: new
   `LargeFilesView` (centre page 6) — runs `findLargeFiles()` on the
   scan root and shows the top 100 as a sortable table (Name, Size,
   Path, Modified; raw numbers on `Qt::UserRole`, same convention as
   the Browser), with Open and Delete actions and a Back to Tools
   button. Delete goes through `MainWindow::performDelete`
   (DeleteDialog + guarded `FileOperationService`); the view deletes
   nothing itself. No scan loaded: "Scan a drive first."
8. **Only Cleanup Centre worked in the Tools menu** — `showTool()`
   sent only cleanup → CleanupView (page 4) and organise/templates →
   OrganizerView (page 5); duplicates, large-files, advanced-search,
   old-unused and analyse-folder all landed on the generic ToolsView
   page (page 3), and there was no DuplicatesView, LargeFilesView or
   AdvancedSearchView in `src/ui/views/`. Fix: every entry now opens
   a working dedicated page, reusing the existing services (no engine
   was reimplemented):
   - **Duplicate Finder** → new `DuplicatesView` (page 7): runs
     `DuplicateService` on the scan root (full-file SHA-256, hardlinks
     never grouped), async with progress + Cancel; table grouped by
     group number (files per group, size, wasted space) with Open and
     Delete actions. Summary reminds the user to keep one copy per group.
   - **Advanced Search** → new `AdvancedSearchView` (page 8):
     criteria form (name contains, size min/max in KB, modified
     after/before with date pickers, comma-separated extensions)
     driving `SearchService` (live filesystem search from the scan
     root, worker thread, Cancel); results stream in batches into a
     sortable table with Open/Delete.
   - **Old & Unused** → new `OldFilesView` (page 9): same
     `SearchService` with `modifiedBefore` = now − 180 days (the
     existing `kOldFileDays` rule from Run All Checks), same table +
     actions.
   - **Analyse Any Folder** → no page: `showTool()` opens a
     `QFileDialog` folder picker and scans the chosen folder through
     the normal scan flow (lands on Home with the visualisation).
   - **All Tools** → ToolsView menu page (page 3), unchanged.
   - **Cleanup Centre** → CleanupView (page 4), unchanged.
   - **Organiser / Templates** → OrganizerView (page 5), unchanged
     (verified wired: preview/apply/template CRUD already worked).
   All new views are fed the scan result in `onScanCompleted()`,
   (re-)run their check when opened so numbers are never stale from a
   previous scan, and show "Scan a drive first." with no scan loaded.
   New files (8): `LargeFilesView.h/.cpp`, `DuplicatesView.h/.cpp`,
   `AdvancedSearchView.h/.cpp`, `OldFilesView.h/.cpp` — all listed in
   `CMakeLists.txt`; centre pages are now 0 Home, 1 Browser, 2 Treemap,
   3 Tools, 4 Cleanup, 5 Organiser, 6 Large Files, 7 Duplicates,
   8 Advanced Search, 9 Old & Unused.

**Verification — static only (same caveat as v2.1):** no Qt toolchain
on this VM, so this was NOT compiled or run. Checked by reading the
changed files back: brace/paren balance re-checked on the 8 new view
files plus the changed files (the 3 flagged "unbalanced" files —
`TemplateService.cpp`, `ExportService.cpp`,
`ShellIntegrationService.cpp` — are pre-existing v2.1 files that
compiled clean on MSVC; the crude checker miscounts parens inside
string literals there, and none of the v2.2 files are flagged);
quoted `#include`s all resolve; every `.cpp`/`.h` on disk is listed in
`CMakeLists.txt` (61 entries incl. `resources.qrc`) and every listed
source exists; the removed `kDefaultScanDepth` / `kNetworkScanDepth`
constants have no remaining references; `showTool()` routes every
known tool id to a distinct page; the new views' signals
(`openFileRequested` / `deleteFileRequested` / `backRequested`) are
all connected in `MainWindow::setupUI()`; `performDelete` is the only
delete path used. The user's Windows build is the proof step.

**Verification — static only (same caveat as v2.1):** no Qt toolchain
on this VM, so this was NOT compiled or run. Checked by reading the
changed files back: brace/paren balance re-checked on the 8 changed
C++ files, the new `FileSystemNode::isPartiallyScanned` /
`setPartiallyScanned` API is used consistently in `ScanService.cpp`,
`BrowserView.cpp` and `DetailsPane.cpp`; `HomeView::setPartialScanNotice`
is declared in the header and called from `MainWindow::onScanCompleted`;
`SettingsManager` is included in `MainWindow.cpp` and the removed
`kDefaultScanDepth` / `kNetworkScanDepth` constants have no remaining
references; the `resources.qrc` alias matches the path `applyTheme()`
opens. The user's Windows build is the proof step — run
`build-windows.bat` on the v2.2 zip and confirm: dark theme on launch,
folder sizes in List, Home (donut + treemap) after a scan, and the
Depth spinbox in the toolbar.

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
