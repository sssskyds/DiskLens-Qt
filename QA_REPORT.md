# DiskLens-Qt v2 — QA Report (static only)

**Date:** 2026-11-28

## v2.3 — colour, auto-fit, progress bar, scroll, batch tick/select, right-click menus, 2026-11-28 (user ran v2.2 on his PC)

The user ran the v2.2 build (maximised window, screenshot ~09:55 IST) and
reported: UI components don't fit; UI colour wrong; UI should auto-fit to
the window; keep a progress bar at the bottom showing the amount/action.
Three further reports arrived for the same version: "tick and select
option is not there for batch option" (batch operations impossible —
single-select everywhere), "right click options are not there" (no
context menu outside the Browser), and the auto-fit follow-up: auto-fit
must not shrink/clip content — scrollbars must stay where content can
exceed the space. All five were verified in the tree before changing
anything; all five are fixed here. Version bumped to **2.3.0**
(`CMakeLists.txt`).

### 1. Colour — light text on white panels

**Root cause (verified):** `styles/dark_theme.qss` set
`QMainWindow, QWidget { color: #e2e8f0; }` with NO background-color for
plain QWidget, so plain QWidgets kept the OS WHITE background with light
text. Screenshot: right Details pane white with washed-out text; the
System (C:/) drive card a white box with faint text (`QFrame.card` is
`rgba(255,255,255,0.02)` over a white QScrollArea viewport / drives
container). Sidebar/centre were fine (explicit dark backgrounds).

**Fix — `styles/dark_theme.qss`:**

- Base rule now also sets `background-color: #060a13` on
  `QMainWindow, QWidget`. More specific rules still win for buttons /
  inputs / tables (same specificity, later in the file, or higher via
  class/ID selectors) — verified by reading the file order, not assumed.
- New `QLabel { background-color: transparent; }` so labels never paint
  a solid block over their parent (e.g. card labels).
- New `QScrollArea` + `QScrollArea > QWidget` (viewport) rules,
  `#060a13`, so short content never shows OS white at the edges.
- New sidebar rules: `QWidget#sidebarFrame QScrollArea > QWidget` and
  `QWidget#drivesContainer` → `#0a0f1d` (matches the sidebar).
- New Details-pane rules: `QWidget#detailsPane` → `#0a0f1d` with a
  left border, its scroll viewport → `#0a0f1d`,
  `QWidget#detailsPaneContent` → `#0a0f1d`.
- Bar: body `#e2e8f0`, muted `#94a3b8` only on dark
  `#060a13` / `#0a0f1d` / `#0f172a`; no white panels anywhere.
  Audited every panel (MainWindow / DetailsPane / HomeView / ToolsView /
  CleanupView / OrganizerView / Duplicates / LargeFiles / AdvancedSearch /
  OldFiles / dialogs): the only backgrounds are the QSS rules above plus
  the pre-existing per-widget rules (cards, tables, inputs, group boxes),
  all dark.

**Fix — logo clipping (`src/ui/MainWindow.cpp`):** the "DISKLENS" logo
(`QLabel#logoLabel`, 20 px bold, 15 px QSS padding) had its top cut off
in the screenshot — its height collapsed below font line height +
padding (~57 px). Now `logoLabel->setMinimumHeight(58)` with a Fixed
vertical size policy.

**Files:** `styles/dark_theme.qss`, `src/ui/MainWindow.cpp`
(logo height, `detailsPane` / `drivesContainer` objectNames),
`src/ui/widgets/DetailsPane.cpp` (`detailsPaneContent` objectName).

### 2. Auto-fit — components fit the window, maximised and at 1280x800

**Verified before changing:** sidebar min width 200
(`kSidebarMinWidth`), details min width 220 (`kDetailsMinWidth`),
centre min width 320 (`kCentreMinWidth`), splitter stretch 0/1/0,
details collapsible — all kept (sensible minimums, no hard-coded window
size; initial `resize(1100, 700)` + `setMinimumSize(760, 480)` unchanged).
Depth `QSpinBox` had NO minimum width and showed "(" instead of "20".

**Fix:**

- `src/ui/MainWindow.cpp`: depth spinbox `setMinimumWidth(64)` — fits
  "50" + the 16 px up/down buttons from the QSS. Breadcrumb bar and
  global search now `QSizePolicy::Expanding`, so the toolbar takes the
  slack instead of pushing Search/Scan out on a narrow window.
- `src/ui/views/BrowserView.cpp`: header modes — Name `Stretch`,
  Size / Type / Modified `ResizeToContents`. The old
  `setStretchLastSection(true)` stretched Modified (a date) instead of
  Name; `setColumnWidth` values kept as initial widths.
- Same header treatment in the result views (Name + Path stretch,
  Size / Modified to contents; Duplicates: Group / Size / Modified to
  contents, Name + Path stretch) — `LargeFilesView.cpp`,
  `DuplicatesView.cpp`, `OldFilesView.cpp`, `AdvancedSearchView.cpp`.
- `CleanupView.cpp`: Size column `ResizeToContents` (Item stretches,
  "Why this group" keeps the stretch-last-section). OrganizerView tables
  already stretched sensibly (columns 0/1 `Stretch` + stretch-last) —
  left alone.

### 3. Bottom progress bar — determinate, with the amount

**Before:** `m_scanProgressBar` was `setRange(0, 0)` (indeterminate),
`setMaximumWidth(220)`, hidden on completion; `onScanProgress()` only
updated the text label.

**Fix — `src/ui/MainWindow.h` / `src/ui/MainWindow.cpp`:**

- `startScan()` looks up the drive total for the scan root from
  `VolumeService` (longest matching mount wins, so a subfolder scan
  still gets its drive's total; `m_scanTotalBytes`, 0 = unknown).
- Bar is now determinate, range 0..1000, value =
  `bytesScanned / totalBytes` (clamped), while a scan runs. Text shows
  the amount, e.g. `37.1 GB of 953.4 GB (3.9%) • 327,500 files`
  (reuses `formatBytes`; file count via `QLocale` thousands separators).
  Falls back to indeterminate only when no total is known (e.g. a
  network path with no matching volume).
- Bar is readable: `setMinimumWidth(300)`, the 220 px max width removed,
  added to the status bar with stretch 1.
- On completion the bar stays visible, full, with
  `Scan finished: N files, M folders, X GB`, then hides after 5 s via
  `QTimer::singleShot` — the lambda checks `isScanning()` so a new scan
  started inside those 5 s is never hidden mid-scan. On failure / no
  result it hides immediately, as before.
- Not reused for duplicate search / organiser apply: those views own
  their own in-page progress bars (`DuplicatesView`,
  `AdvancedSearchView`, `OldFilesView`, `ToolsView`,
  `OrganizerView::onApplyProgress`); wiring them to the status bar
  would need new signals through MainWindow for no user-visible gain.
  Left alone, noted here.

### 4. Scroll is kept — auto-fit never clips content

Auto-fit means the layout flexes; wherever content can exceed the space
it still scrolls (`ScrollBarAsNeeded`, no `ScrollBarAlwaysOff` on a
content scrollbar anywhere — verified by grep: no `setFixedHeight` /
`setFixedSize` / `setMaximumHeight` / `ScrollBarAlwaysOff` on content
anywhere in `src/`). Areas checked:

- **File list/table (BrowserView):** `QTableView` + `QListView` (grid)
  are `QAbstractScrollArea`s — vertical scrollbar as needed; columns
  now stretch/fit so horizontal scrolling is rarely needed, but the
  horizontal bar is still enabled.
- **Sidebar:** the drives list already scrolled, but Quick Access /
  Tools were a fixed button stack that clipped at short heights. The
  whole sidebar is now wrapped in a vertical `QScrollArea`
  (`MainWindow.cpp` — outer scroll, drives area still scrolls
  independently inside it). Horizontal scrolling off (sidebar is
  narrow by design).
- **Details pane:** already a `QScrollArea` (`widgetResizable`); now
  dark (see §1). Scrolls vertically.
- **Result tables** (Large Files / Duplicates / Advanced Search / Old
  Files): `QTableView`s with stretch-1 in the layout — they absorb
  shrinking and scroll internally. Cleanup tree (`QTreeWidget`) same.
- **Home summary:** already a `QScrollArea` over the whole page.
- **ToolsView / OrganizerView:** NEW — both pages are now wrapped in a
  `QScrollArea` (same pattern as HomeView). Their fixed groups keep
  their sizes; the stretch widgets (Tools summary label, Organizer
  preview table) still grow into spare space, and the page scroll only
  engages when the content is taller than the page. Organizer's two
  tables keep their own internal scrollbars.
- **TreemapView:** the treemap widget fills the space and scales; no
  scroll needed (it paints to its size, nothing clips).
- **Dialogs (Export / Delete):** both resizable with minimum sizes
  (500x480 / 480x260); content fits those minimums, no scroll needed.
  Left alone.
- **Known limitation:** at the absolute minimum window size (760x480)
  the new batch row in the four result views (Select All / None +
  count + Trash / Delete Selected, ~435 px minimum) is wider than the
  ~320 px centre pane, so its rightmost button can clip. It fits at
  1280x800 and maximised (the bar the user asked for); fixing it at
  760 px would need wrapping the row or shortening the labels, which
  was not done here.

### 5. Batch tick-and-select — the four result views

**Verified before changing:** only CleanupView had tick checkboxes
(`QTreeWidget` rows `Qt::ItemIsUserCheckable` + group checkboxes, batch
Trash/Delete over checked rows). The four v2.2 result views and
BrowserView all used `SingleSelection`; Open/Delete acted on
`selectedPath()` = the first selected row only. No checkbox column, no
Select All / None, no multi-select anywhere — batch operations were
impossible.

**Fix — per view (Large Files, Duplicates, Old & Unused, Advanced
Search):** `LargeFilesView`, `DuplicatesView`, `OldFilesView`,
`AdvancedSearchView` (`.h` + `.cpp` each):

- **Tick column:** the first column's item is now checkable
  (`setCheckable(true)`, unchecked by default) — Name in Large Files /
  Old Files / Advanced Search, Group in Duplicates. Check state travels
  with the item when the table is sorted. No column indexes shifted.
- **Select All / Select None** buttons in a new batch row under the
  action bar, next to a live count label (`N selected (X GB)`).
  Bulk set blocks the model's `itemChanged` signal during the loop
  (otherwise the count recomputes once per row — O(n²) on a large
  table), then refreshes once.
- **Batch actions:** "Trash Selected" and "Delete Selected" buttons in
  the same row, enabled only when at least one row is checked AND a
  scan is loaded; with no scan the label reads
  `No files selected — scan a drive first.` and the buttons stay
  disabled. The count label + button state refresh on every check
  change (`itemChanged`) and on every table refresh
  (`onSelectionChanged` → `updateBatchState`), so they can never stay
  enabled on stale rows.
- **One confirmation, then a summary:** the views emit
  `batchTrashRequested` / `batchDeleteRequested` (QStringList);
  `MainWindow::performBatchDelete()` shows ONE
  `DeleteDialog::askBatch()` dialog for the whole batch (count, total
  size from the live filesystem, first 5 paths + "…and N more"; Trash
  is the safe default batch action — Cancel is the default button, so
  Enter/Escape never confirms a batch, and the permanent path is only
  reached by deliberately choosing "Delete Selected" and then the red
  confirm button), then runs the guarded `FileOperationService`
  (`moveToTrash` / `deletePermanently`, P0 guard per file — never raw
  `removeRecursively`), then a summary in the status bar and status
  label, e.g. `Moved 12 file(s) to Recycle Bin, 1 failed — <first
  error>`. After a batch the tree is stale until rescan (same known
  limitation as single deletes; the summary says so).
- **Duplicates special case:** `DuplicatesView::checkedBatch()` enforces
  keep-one-copy-per-group in the view that knows the groups — if every
  row of a group is checked, the first row of that group (table order)
  is left out of the batch, so a batch delete can never remove a file
  entirely. The count label says so, e.g.
  `12 checked (3.4 GB) — 10 will be deleted, 1 copy kept in each of 2
  fully-checked group(s)`. Single-row Delete (and the menu's Delete) is
  unchanged: deleting one copy of a group was always allowed.
- **BrowserView left single-select, deliberately:** its
  `FileTableModel` is shared between the table and the grid (`QListView`
  icon mode, Name column only) — a checkable column would render
  checkboxes on the grid icons too — and its context menu, double-click
  and Details pane all assume a single current item. Adding the same
  tick column there would conflict with those; the four result views
  cover the batch need.

**CleanupView batch (unchanged):** its batch Trash/Delete buttons and
checked-row logic are v2.2 behaviour and were not touched — note its
permanent batch still confirms once per file via
`MainWindow::onCleanupDeleteRequested` (one `DeleteDialog` per path),
unlike the four result views which now confirm once per batch. That
inconsistency is pre-existing and out of this change's scope.

### 6. Right-click menus — everywhere a file or folder is shown

**Verified before changing:** BrowserView DOES have a menu
(`onCustomContextMenu`: Open / Analyse / Find Duplicates / Organise /
Rename / Delete, `customContextMenuRequested` on table and grid,
`indexAt(pos)` row, QMenu styled dark in the QSS). Its wiring was
re-checked and is correct — nothing swallows the right-click (no event
filter on the views; `setContextMenuPolicy(Qt::CustomContextMenu)` is
set on both). It was NOT rebuilt. No other view had any context menu
(grep for `customContextMenu` / `QMenu` in the other views: nothing).

**Fix — what each view's right-click menu now offers**
(all menus act on the row/cell under the cursor via `indexAt(pos)` /
`itemAt(pos)` / `TreemapWidget::nodeAt(pos)`, never on a stale
selection; row menus first select the row under the cursor, like the
Browser menu):

- **Large Files / Duplicates / Old & Unused / Advanced Search**
  (`LargeFilesView.cpp` etc.): on a row — Open, Analyse, Find
  Duplicates, Organise, Rename, Delete (single, via new
  `itemActionRequested` → `MainWindow::onBrowserItemAction`, same as
  the Browser menu), then Move Checked to Recycle Bin / Delete Checked
  Permanently (the batch actions; disabled when nothing is checked),
  then Select All / Select None. On empty space — Select All, Select
  None, Refresh (re-runs the results: `showResults()` for Large Files /
  Duplicates / Old Files; re-runs the search with the current criteria
  for Advanced Search — a safe no-op with no scan loaded).
- **CleanupView** (`CleanupView.cpp`): on a row — Open (shell-open; a
  folder opens in Explorer), Analyse, Find Duplicates, Organise,
  Rename, Delete; Archive rows ("Archive, don't delete") are disabled
  and offer only the inspect actions (Rename/Delete disabled, matching
  the view's own rule that those rows are not actionable). Then Move
  Checked to Recycle Bin / Delete Checked Permanently (the view's
  existing batch, over checked actionable rows), then Select All /
  Select None (check/uncheck the Safe + Review groups). On empty space
  or a group header — Select All, Select None, Refresh (re-classify
  from the current scan root; safe no-op with no scan).
- **TreemapView** (`TreemapView.cpp`, new `TreemapWidget::nodeAt()`):
  on a cell — Open Folder / Open (folder navigates in-app, file opens),
  Analyse, Find Duplicates, Organise, Rename, Delete. Empty space and
  synthetic "Other (N items)" cells get no menu — see below.
- **HomeView treemap** (`HomeView.cpp`): same menu as TreemapView on a
  cell (Open Folder / Open, Analyse, Find Duplicates, Organise, Rename,
  Delete). The donut gets NO menu: no file or folder is ever under the
  cursor there, only a category aggregate, and there is no per-category
  action in the app; hovering already shows the category in the type
  label.
- **BrowserView:** unchanged (menu verified, see above).

**Safety details:**

- `TreemapWidget::nodeAt(pos)` returns `nullptr` for empty space AND
  for synthetic "Other (N items)" cells — those aggregate pruned
  children and carry their PARENT's path, so a file action on one could
  have deleted the parent folder. They get no menu.
- `TreemapWidget::mousePressEvent` / `mouseDoubleClickEvent` now act on
  the left button only. A right press previously fired `nodeClicked`,
  and in HomeView a click on a directory fires
  `analyseFolderRequested` — so right-clicking a folder cell in Home
  used to pop the "Analyse Folder" picker before the menu appeared.
  The menu hit-tests the position itself; TreemapView's menu re-selects
  the cell (`nodeSelected`) so the Details pane still follows a
  right-click, and HomeView's menu updates the hover label.

**Files changed (v2.3):**

- `styles/dark_theme.qss` — base QWidget background, transparent
  labels, scroll-area / sidebar / Details-pane rules (§1).
- `CMakeLists.txt` — version 2.2.0 → 2.3.0.
- `src/ui/MainWindow.h` / `src/ui/MainWindow.cpp` — sidebar scroll
  wrap, logo min height, `detailsPane` / `drivesContainer` objectNames,
  depth spinbox min width, toolbar size policies, determinate progress
  bar + drive-total lookup + delayed hide, batch slots +
  `performBatchDelete`, connections for every new signal (see below).
- `src/ui/widgets/DetailsPane.cpp` — `detailsPaneContent` objectName.
- `src/ui/views/BrowserView.cpp` — header resize modes (menu verified,
  untouched).
- `src/ui/views/LargeFilesView.h` / `.cpp`, `DuplicatesView.h` / `.cpp`
  (incl. keep-one `checkedBatch()`), `OldFilesView.h` / `.cpp`,
  `AdvancedSearchView.h` / `.cpp` — tick column, Select All/None,
  checked count, batch buttons + signals, header modes, context menu.
- `src/ui/views/CleanupView.h` / `.cpp` — Size column to contents,
  context menu + `openFileRequested` / `itemActionRequested` signals.
- `src/ui/views/ToolsView.cpp`, `src/ui/views/OrganizerView.cpp` —
  pages wrapped in `QScrollArea`.
- `src/ui/views/TreemapView.h` / `.cpp`, `src/ui/views/HomeView.h` /
  `.cpp` — treemap context menus + signals.
- `src/ui/widgets/TreemapWidget.h` / `.cpp` — `nodeAt()`, left-button
  gating of press / double-click.
- `src/ui/dialogs/DeleteDialog.h` / `.cpp` — `askBatch()` (one dialog
  for a whole batch).
- `QA_REPORT.md` — this section.

**Signal wiring (all new signals connected in `MainWindow::setupUI`,
verified by grep):** the four result views'
`itemActionRequested` → `onBrowserItemAction`,
`batchTrashRequested` → `onBatchTrashRequested`,
`batchDeleteRequested` → `onBatchDeleteRequested`; CleanupView's
`openFileRequested` → `onOpenFileRequested`,
`itemActionRequested` → `onBrowserItemAction`; TreemapView's
`itemActionRequested` → `onBrowserItemAction`; HomeView's
`openFileRequested` → `onOpenFileRequested`,
`navigateRequested` → `onNavigateRequested`,
`itemActionRequested` → `onBrowserItemAction`.

**Static verification run for v2.3 (this VM, no Qt toolchain):**

- Brace/paren/bracket balance (comment- and string-stripped) over all
  60 `.cpp`/`.h` + `dark_theme.qss`: OK. (One real defect caught and
  fixed by this check: a duplicated closing brace at the end of
  `OldFilesView.cpp`.)
- Every `#include "..."` resolves to a file under `src/`: none missing.
- `CMakeLists.txt` SOURCES lists every `.cpp` / `.h` on disk and
  `resources.qrc`: no gaps. (A checker false positive on the bare
  `resources.qrc` entry was confirmed against the file itself — it IS
  listed.)
- Cross-check script: every new slot/method declared in a header is
  defined in its `.cpp`; every new signal emitted is declared; every
  new signal is connected in `MainWindow.cpp` — no misses.
- `setStretchLastSection` now remains only in comments (the four result
  views + BrowserView) and in CleanupView / OrganizerView, where it is
  deliberate (see §2). `setMaximumWidth(220)` on the progress bar is
  gone.

**What was NOT checked for v2.3 — FAILED / not possible on this VM:**

- **Compile: NOT CHECKED** — no Qt 6 headers/libs on this VM. Same
  standing risks as v2.2, plus the new ones a real build may surface:
  MOC on the new signals/slots, `QMenu`/`QAction` includes in the view
  files, `QMap`/`QSet` in `DuplicatesView.cpp`, the `QTimer` single-shot
  lambda capture in `MainWindow.cpp`, and `QStandardItemModel::
  itemChanged` connect signatures.
- **Run / runtime behaviour: NOT CHECKED** — no binary was produced.
  In particular NOT verified live: the dark-theme rendering on Windows
  (the QSS specificity reasoning in §1 is static only), the logo
  no longer clipping, the depth spinbox showing "20", the determinate
  bar text fitting at 300 px, the sidebar scrolling at short heights,
  checkbox toggling / Select All performance on a large table, the
  keep-one rule on a real duplicate group, and every context menu
  appearing on right-click.
- **No unit tests** in the tree; none were run. **No CI** in this tree.

**Counts (`wc -l`, v2.3 tree):**

- C++ files: 60 (30 `.cpp` + 30 `.h`), **12,890 lines**
- `dark_theme.qss`: 716 lines; `CMakeLists.txt`: 121 lines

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
