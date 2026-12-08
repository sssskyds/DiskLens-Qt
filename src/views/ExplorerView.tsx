import React, { useMemo, useState } from 'react';
import {
  Folder,
  FileCode2,
  FileArchive,
  FileText,
  File,
  Database,
  Box,
  ChevronRight,
  ArrowUp,
  BarChart3,
  Columns2,
  FolderPlus,
  Trash2,
  Copy,
  Pencil,
  Flame,
  Lock,
  AlertTriangle,
  Link2Off,
  Check,
  Search,
  Wrench,
  ArrowUpDown,
} from 'lucide-react';
import type {
  FileOperationLog,
  FSNode,
  VolumeDrive,
} from '../types/filesystem';
import {
  CATEGORY_COLORS,
  computeFolderUsage,
  findNodeByPath,
  formatBytes,
  getBreadcrumbs,
  normalizePath,
  type SortKey,
} from '../engine/fsEngine';

interface ExplorerViewProps {
  volumes: VolumeDrive[];
  activeDriveLetter: string;
  currentPath: string;
  onSelectDrive: (letter: string) => void;
  onNavigatePath: (path: string) => void;
  analyzeStorage: boolean;
  onToggleAnalyzeStorage: () => void;
  dualPane: boolean;
  onToggleDualPane: () => void;
  onDeleteNodes: (driveLetter: string, ids: string[], isPurge?: boolean) => void;
  onCreateFolder: (driveLetter: string, parentPath: string, name: string) => void;
  onRenameNode: (driveLetter: string, nodeId: string, newName: string) => void;
  onCopyNodes: (sourceDriveLetter: string, destDriveLetter: string, destPath: string, nodes: FSNode[]) => void;
  onJumpToRepair: (driveLetter: string) => void;
  recentOps: FileOperationLog[];
}

function getFileIcon(node: FSNode) {
  if (node.isDir) return Folder;
  if (node.category === 'Code') return FileCode2;
  if (node.category === 'Archives') return FileArchive;
  if (node.category === 'Databases & Logs') return Database;
  if (node.category === 'Containers & VMs') return Box;
  if (node.category === 'Documents') return FileText;
  return File;
}

function formatShortDate(iso: string): string {
  const d = new Date(iso);
  if (Number.isNaN(d.getTime())) return '—';
  return d.toISOString().slice(0, 16).replace('T', ' ');
}

interface PaneProps {
  paneId: 'left' | 'right';
  volumes: VolumeDrive[];
  driveLetter: string;
  path: string;
  onChangeDrive: (letter: string) => void;
  onNavigate: (path: string) => void;
  analyzeStorage: boolean;
  selectedIds: Set<string>;
  onToggleSelect: (id: string) => void;
  onSelectAll: (ids: string[]) => void;
  onClearSelect: () => void;
  focusedNode: FSNode | null;
  onFocusNode: (node: FSNode) => void;
  onDeleteSelected: () => void;
  onCreateFolder: (name: string) => void;
  onRenameNode: (nodeId: string, newName: string) => void;
  onCopyToOtherPane?: () => void;
  otherPaneLabel?: string;
  onPurgeArtifacts: () => void;
  onJumpToRepair: (driveLetter: string) => void;
  compact: boolean;
}

const ExplorerPane: React.FC<PaneProps> = ({
  paneId,
  volumes,
  driveLetter,
  path,
  onChangeDrive,
  onNavigate,
  analyzeStorage,
  selectedIds,
  onToggleSelect,
  onSelectAll,
  onClearSelect,
  focusedNode,
  onFocusNode,
  onDeleteSelected,
  onCreateFolder,
  onRenameNode,
  onCopyToOtherPane,
  otherPaneLabel,
  onPurgeArtifacts,
  onJumpToRepair,
  compact,
}) => {
  const [filterText, setFilterText] = useState('');
  const [sortKey, setSortKey] = useState<SortKey>(analyzeStorage ? 'size' : 'name');
  const [sortAsc, setSortAsc] = useState(false);
  const [showNewFolder, setShowNewFolder] = useState(false);
  const [newFolderName, setNewFolderName] = useState('');
  const [renamingId, setRenamingId] = useState<string | null>(null);
  const [renameValue, setRenameValue] = useState('');

  const drive = volumes.find((v) => v.letter === driveLetter) ?? volumes[0];
  const currentFolder = useMemo(
    () => findNodeByPath(drive.root, path) ?? drive.root,
    [drive.root, path]
  );

  // When storage analysis toggles on, default sort by size descending for instant insight
  const effectiveSortKey: SortKey = sortKey;

  const entries = useMemo(
    () => computeFolderUsage(currentFolder, effectiveSortKey, sortAsc, filterText),
    [currentFolder, effectiveSortKey, sortAsc, filterText]
  );

  const breadcrumbs = useMemo(() => getBreadcrumbs(currentFolder.path), [currentFolder.path]);

  const artifactNodes = useMemo(
    () => (currentFolder.children ?? []).filter((c) => Boolean(c.artifactKind)),
    [currentFolder.children]
  );

  const canGoUp = breadcrumbs.length > 1;
  const goUp = () => {
    if (canGoUp) {
      onNavigate(breadcrumbs[breadcrumbs.length - 2].path);
      onClearSelect();
    }
  };

  const handleSort = (key: SortKey) => {
    if (sortKey === key) {
      setSortAsc((prev) => !prev);
    } else {
      setSortKey(key);
      setSortAsc(key === 'name' || key === 'type');
    }
  };

  const handleCreateSubmit = (e: React.FormEvent) => {
    e.preventDefault();
    const cleaned = newFolderName.trim();
    if (!cleaned || /[<>:"/\\|?*]/.test(cleaned)) return;
    onCreateFolder(cleaned);
    setNewFolderName('');
    setShowNewFolder(false);
  };

  const handleRenameSubmit = (e: React.FormEvent, nodeId: string) => {
    e.preventDefault();
    const cleaned = renameValue.trim();
    if (!cleaned || /[<>:"/\\|?*]/.test(cleaned)) return;
    onRenameNode(nodeId, cleaned);
    setRenamingId(null);
    setRenameValue('');
  };

  const folderTotalBytes = currentFolder.totalSize ?? currentFolder.size;

  return (
    <section
      aria-label={paneId === 'left' ? 'Primary file explorer pane' : 'Secondary file explorer pane'}
      className="flex flex-col flex-1 min-w-0 bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg overflow-hidden"
    >
      {/* Pane Header: Drive switch + Breadcrumbs + Inline Filter */}
      <div className="flex flex-wrap items-center justify-between gap-2 px-3 py-2.5 border-b border-slate-200 dark:border-[#1E2634] bg-slate-50/70 dark:bg-[#0E131B]">
        <div className="flex items-center gap-1.5 min-w-0 flex-1">
          <select
            aria-label={`Volume selector for ${paneId} pane`}
            value={drive.letter}
            onChange={(e) => {
              onChangeDrive(e.target.value);
              onClearSelect();
            }}
            className="px-2 py-1 rounded text-[12px] font-mono font-semibold bg-white dark:bg-[#161D2A] border border-slate-200 dark:border-[#273246] text-slate-900 dark:text-slate-100 shrink-0"
          >
            {volumes.map((v) => (
              <option key={v.id} value={v.letter}>
                {v.letter} {v.label}
              </option>
            ))}
          </select>

          <button
            type="button"
            onClick={goUp}
            disabled={!canGoUp}
            aria-label="Go to parent folder"
            className="p-1.5 rounded text-slate-600 dark:text-slate-300 hover:bg-slate-200/70 dark:hover:bg-white/[0.06] disabled:opacity-35 shrink-0"
          >
            <ArrowUp className="w-3.5 h-3.5" />
          </button>

          {/* Breadcrumb Trail */}
          <nav
            aria-label="Folder breadcrumb"
            className="flex items-center gap-0.5 overflow-x-auto text-[12px] font-mono min-w-0"
          >
            {breadcrumbs.map((crumb, idx) => {
              const isLast = idx === breadcrumbs.length - 1;
              return (
                <React.Fragment key={crumb.path}>
                  {idx > 0 && (
                    <ChevronRight className="w-3 h-3 text-slate-400 shrink-0" />
                  )}
                  <button
                    type="button"
                    onClick={() => {
                      onNavigate(crumb.path);
                      onClearSelect();
                    }}
                    className={`px-1.5 py-0.5 rounded whitespace-nowrap transition-colors ${
                      isLast
                        ? 'font-semibold text-slate-900 dark:text-white bg-slate-200/70 dark:bg-white/[0.07]'
                        : 'text-slate-600 dark:text-slate-400 hover:text-slate-900 dark:hover:text-slate-100'
                    }`}
                  >
                    {crumb.label}
                  </button>
                </React.Fragment>
              );
            })}
          </nav>
        </div>

        {/* Fast live directory filter */}
        <div className="relative w-full sm:w-44 shrink-0">
          <Search className="w-3.5 h-3.5 text-slate-400 absolute left-2.5 top-1/2 -translate-y-1/2 pointer-events-none" />
          <input
            type="text"
            value={filterText}
            onChange={(e) => setFilterText(e.target.value)}
            aria-label={`Filter items in ${currentFolder.name}`}
            placeholder="Filter folder..."
            className="w-full pl-8 pr-2.5 py-1 rounded text-[12px] bg-white dark:bg-[#161D2A] border border-slate-200 dark:border-[#273246] text-slate-900 dark:text-slate-100 placeholder-slate-400 focus:outline-none focus:border-blue-500"
          />
        </div>
      </div>

      {/* Storage Usage Mode Summary Bar — visible whenever Analyze Storage is ON */}
      {analyzeStorage && (
        <div
          data-testid={`storage-summary-${paneId}`}
          className="flex flex-wrap items-center justify-between gap-2 px-3.5 py-2 border-b border-slate-200 dark:border-[#1E2634] bg-blue-50/60 dark:bg-blue-950/20 text-[12px]"
        >
          <div className="flex items-center gap-2 text-slate-700 dark:text-slate-200">
            <BarChart3 className="w-3.5 h-3.5 text-blue-600 dark:text-blue-400 shrink-0" />
            <span className="font-medium">Folder Storage Usage</span>
            <span aria-hidden="true" className="text-slate-400">·</span>
            <span className="font-mono tabular-nums font-semibold text-slate-900 dark:text-white">
              {formatBytes(folderTotalBytes)}
            </span>
            <span aria-hidden="true" className="text-slate-400">·</span>
            <span className="font-mono tabular-nums text-slate-500 dark:text-slate-400">
              {currentFolder.folderCount ?? 0} folders, {currentFolder.fileCount ?? 0} files
            </span>
          </div>
          {entries.length > 0 && (
            <div className="text-[11px] font-mono tabular-nums text-slate-600 dark:text-slate-400 truncate">
              Heaviest: <span className="text-slate-900 dark:text-slate-200 font-medium">{entries[0].node.name}</span> ({entries[0].formattedSize} · {entries[0].shareOfParentPct.toFixed(1)}%)
            </div>
          )}
        </div>
      )}

      {/* Contextual Action Bar */}
      <div className="flex flex-wrap items-center justify-between gap-2 px-3 py-1.5 border-b border-slate-200 dark:border-[#1E2634] text-[12px]">
        <div className="flex items-center gap-1.5 flex-wrap">
          <button
            type="button"
            onClick={() => setShowNewFolder((v) => !v)}
            className="flex items-center gap-1 px-2 py-1 rounded text-slate-700 dark:text-slate-300 hover:bg-slate-100 dark:hover:bg-white/[0.06] whitespace-nowrap"
          >
            <FolderPlus className="w-3.5 h-3.5" />
            <span>New Folder</span>
          </button>

          {selectedIds.size === 1 && (
            <button
              type="button"
              onClick={() => {
                const onlyId = Array.from(selectedIds)[0];
                const found = entries.find((e) => e.node.id === onlyId);
                if (found) {
                  setRenamingId(found.node.id);
                  setRenameValue(found.node.name);
                }
              }}
              className="flex items-center gap-1 px-2 py-1 rounded text-slate-700 dark:text-slate-300 hover:bg-slate-100 dark:hover:bg-white/[0.06] whitespace-nowrap"
            >
              <Pencil className="w-3.5 h-3.5" />
              <span>Rename</span>
            </button>
          )}

          {selectedIds.size > 0 && onCopyToOtherPane && (
            <button
              type="button"
              onClick={onCopyToOtherPane}
              className="flex items-center gap-1 px-2.5 py-1 rounded font-medium bg-blue-600/12 text-blue-700 dark:bg-blue-500/15 dark:text-blue-300 hover:bg-blue-600/20 whitespace-nowrap"
            >
              <Copy className="w-3.5 h-3.5" />
              <span>IOCP Copy ({selectedIds.size}) to {otherPaneLabel}</span>
            </button>
          )}

          {selectedIds.size > 0 && (
            <button
              type="button"
              onClick={onDeleteSelected}
              className="flex items-center gap-1 px-2.5 py-1 rounded font-medium bg-red-500/10 text-red-700 dark:text-red-400 hover:bg-red-500/20 whitespace-nowrap"
            >
              <Trash2 className="w-3.5 h-3.5" />
              <span>Fast Delete ({selectedIds.size})</span>
            </button>
          )}

          {artifactNodes.length > 0 && (
            <button
              type="button"
              onClick={onPurgeArtifacts}
              className="flex items-center gap-1 px-2.5 py-1 rounded font-medium text-amber-700 dark:text-amber-400 hover:bg-amber-500/10 whitespace-nowrap"
            >
              <Flame className="w-3.5 h-3.5" />
              <span>
                Purge Dev Artifacts ({formatBytes(artifactNodes.reduce((s, n) => s + (n.totalSize ?? n.size), 0))})
              </span>
            </button>
          )}
        </div>

        <div className="text-[11px] font-mono tabular-nums text-slate-500 dark:text-slate-400 whitespace-nowrap">
          {selectedIds.size > 0 ? `${selectedIds.size} selected · ` : ''}
          {entries.length} items
        </div>
      </div>

      {/* Inline New Folder Row */}
      {showNewFolder && (
        <form
          onSubmit={handleCreateSubmit}
          className="flex items-center gap-2 px-3 py-2 border-b border-slate-200 dark:border-[#1E2634] bg-slate-50 dark:bg-[#0D121B]"
        >
          <FolderPlus className="w-4 h-4 text-blue-500 shrink-0" />
          <input
            type="text"
            value={newFolderName}
            onChange={(e) => setNewFolderName(e.target.value)}
            placeholder="Enter new folder name..."
            autoFocus
            className="flex-1 px-2.5 py-1 rounded text-[12px] bg-white dark:bg-[#161D2A] border border-slate-300 dark:border-[#2C3A52] text-slate-900 dark:text-slate-100 focus:outline-none focus:border-blue-500"
          />
          <button
            type="submit"
            className="px-3 py-1 rounded text-[12px] font-medium bg-blue-600 text-white hover:bg-blue-500 whitespace-nowrap"
          >
            Create
          </button>
          <button
            type="button"
            onClick={() => setShowNewFolder(false)}
            className="px-2.5 py-1 rounded text-[12px] text-slate-600 dark:text-slate-400 hover:bg-slate-200 dark:hover:bg-white/[0.06]"
          >
            Cancel
          </button>
        </form>
      )}

      {/* High-Density Data Table */}
      <div className="flex-1 overflow-auto">
        <table className="w-full text-left border-collapse">
          <thead className="sticky top-0 z-10 bg-slate-50 dark:bg-[#0E131B] border-b border-slate-200 dark:border-[#1E2634] text-[11px] font-semibold text-slate-500 dark:text-slate-400">
            <tr>
              <th className="w-9 py-2 pl-3 pr-1">
                <input
                  type="checkbox"
                  aria-label="Select all items in folder"
                  checked={entries.length > 0 && selectedIds.size === entries.length}
                  onChange={(e) =>
                    e.target.checked
                      ? onSelectAll(entries.map((x) => x.node.id))
                      : onClearSelect()
                  }
                  className="rounded border-slate-300 dark:border-slate-600"
                />
              </th>
              <th className="py-2 px-2">
                <button
                  type="button"
                  onClick={() => handleSort('name')}
                  className="inline-flex items-center gap-1 hover:text-slate-900 dark:hover:text-slate-200"
                >
                  <span>Name</span>
                  <ArrowUpDown className="w-3 h-3 opacity-60" />
                </button>
              </th>

              {analyzeStorage && (
                <th className="py-2 px-2 w-[210px] sm:w-[250px]">
                  <button
                    type="button"
                    onClick={() => handleSort('size')}
                    className="inline-flex items-center gap-1 hover:text-slate-900 dark:hover:text-slate-200"
                  >
                    <span>Disk Usage Bar</span>
                    <ArrowUpDown className="w-3 h-3 opacity-60" />
                  </button>
                </th>
              )}

              <th className="py-2 px-2 text-right w-28">
                <button
                  type="button"
                  onClick={() => handleSort('size')}
                  className="inline-flex items-center gap-1 hover:text-slate-900 dark:hover:text-slate-200 ml-auto"
                >
                  <span>Size</span>
                  <ArrowUpDown className="w-3 h-3 opacity-60" />
                </button>
              </th>

              {!compact && (
                <th className="hidden md:table-cell py-2 px-2 w-28">
                  <button
                    type="button"
                    onClick={() => handleSort('type')}
                    className="inline-flex items-center gap-1 hover:text-slate-900 dark:hover:text-slate-200"
                  >
                    <span>Kind</span>
                    <ArrowUpDown className="w-3 h-3 opacity-60" />
                  </button>
                </th>
              )}

              {!compact && (
                <th className="hidden xl:table-cell py-2 px-3 text-right w-36">
                  <button
                    type="button"
                    onClick={() => handleSort('modified')}
                    className="inline-flex items-center gap-1 hover:text-slate-900 dark:hover:text-slate-200 ml-auto"
                  >
                    <span>Modified</span>
                    <ArrowUpDown className="w-3 h-3 opacity-60" />
                  </button>
                </th>
              )}
            </tr>
          </thead>

          <tbody className="divide-y divide-slate-100 dark:divide-[#192130] text-[13px]">
            {entries.length === 0 ? (
              <tr>
                <td colSpan={6} className="py-12 text-center text-slate-500 dark:text-slate-400">
                  {filterText
                    ? `No items match "${filterText}" in this directory.`
                    : 'This folder is empty.'}
                </td>
              </tr>
            ) : (
              entries.map((entry) => {
                const { node } = entry;
                const Icon = getFileIcon(node);
                const isSelected = selectedIds.has(node.id);
                const isFocused = focusedNode?.id === node.id;

                const barColor = node.artifactKind
                  ? '#D97706'
                  : node.isDir
                    ? '#3B82F6'
                    : CATEGORY_COLORS[node.category] ?? '#64748B';

                return (
                  <tr
                    key={node.id}
                    onClick={() => onFocusNode(node)}
                    className={`group transition-colors ${
                      isSelected
                        ? 'bg-blue-50/90 dark:bg-blue-500/12'
                        : isFocused
                          ? 'bg-slate-100/80 dark:bg-white/[0.04]'
                          : 'hover:bg-slate-50 dark:hover:bg-white/[0.025]'
                    }`}
                  >
                    <td className="py-2 pl-3 pr-1 align-middle" onClick={(e) => e.stopPropagation()}>
                      <input
                        type="checkbox"
                        aria-label={`Select ${node.name}`}
                        checked={isSelected}
                        onChange={() => onToggleSelect(node.id)}
                        className="rounded border-slate-300 dark:border-slate-600"
                      />
                    </td>

                    <td className="py-2 px-2 align-middle min-w-0 max-w-[320px]">
                      {renamingId === node.id ? (
                        <form
                          onSubmit={(e) => handleRenameSubmit(e, node.id)}
                          onClick={(e) => e.stopPropagation()}
                          className="flex items-center gap-1.5"
                        >
                          <input
                            type="text"
                            value={renameValue}
                            onChange={(e) => setRenameValue(e.target.value)}
                            autoFocus
                            className="flex-1 px-2 py-0.5 rounded text-[12px] font-mono bg-white dark:bg-[#0D121A] border border-blue-500 text-slate-900 dark:text-slate-100 focus:outline-none"
                          />
                          <button
                            type="submit"
                            aria-label="Confirm rename"
                            className="p-1 rounded bg-blue-600 text-white"
                          >
                            <Check className="w-3 h-3" />
                          </button>
                        </form>
                      ) : (
                        <div className="flex items-center gap-2 min-w-0">
                          <Icon
                            className={`w-4 h-4 shrink-0 ${
                              node.isDir
                                ? node.artifactKind
                                  ? 'text-amber-500'
                                  : 'text-blue-500'
                                : 'text-slate-400 dark:text-slate-500'
                            }`}
                          />

                          {node.isDir ? (
                            <button
                              type="button"
                              onClick={(e) => {
                                e.stopPropagation();
                                onNavigate(node.path);
                                onClearSelect();
                              }}
                              className="text-left font-medium text-slate-900 dark:text-slate-100 hover:text-blue-600 dark:hover:text-blue-400 truncate"
                            >
                              {node.name}
                            </button>
                          ) : (
                            <span className="font-mono text-[12.5px] text-slate-800 dark:text-slate-200 truncate">
                              {node.name}
                            </span>
                          )}

                          {/* Quiet unboxed developer metadata flags */}
                          <span className="flex items-center gap-1.5 text-[11px] shrink-0">
                            {node.gitStatus === 'modified' && (
                              <span className="font-mono font-semibold text-amber-600 dark:text-amber-400" title="Git modified">
                                M
                              </span>
                            )}
                            {node.artifactKind && (
                              <span className="text-amber-600 dark:text-amber-400 font-medium">
                                artifact
                              </span>
                            )}
                            {node.longPath && (
                              <button
                                type="button"
                                onClick={(e) => {
                                  e.stopPropagation();
                                  onJumpToRepair(drive.letter);
                                }}
                                title="Path exceeds 260-char Windows MAX_PATH — click to unlock in Drive Repair"
                                className="inline-flex items-center gap-0.5 text-red-600 dark:text-red-400 hover:underline font-mono"
                              >
                                <AlertTriangle className="w-3 h-3" />
                                <span>&gt;260</span>
                              </button>
                            )}
                            {node.lockedByProcess && (
                              <button
                                type="button"
                                onClick={(e) => {
                                  e.stopPropagation();
                                  onJumpToRepair(drive.letter);
                                }}
                                title={`Locked by ${node.lockedByProcess} — click to release in Drive Repair`}
                                className="inline-flex items-center gap-0.5 text-amber-600 dark:text-amber-400 hover:underline"
                              >
                                <Lock className="w-3 h-3" />
                                <span className="hidden sm:inline">locked</span>
                              </button>
                            )}
                            {node.symlinkBroken && (
                              <span
                                title="Broken NTFS junction/symlink"
                                className="inline-flex items-center gap-0.5 text-red-500"
                              >
                                <Link2Off className="w-3 h-3" />
                              </span>
                            )}
                          </span>
                        </div>
                      )}
                    </td>

                    {/* Inline Proportional Disk Usage Bar — shown when Analyze Storage is ON */}
                    {analyzeStorage && (
                      <td className="py-2 px-2 align-middle">
                        <div className="flex items-center gap-2.5">
                          <div className="flex-1 h-2 rounded-xs bg-slate-200/90 dark:bg-[#1C2433] overflow-hidden">
                            <div
                              data-testid={`usage-bar-${node.name}`}
                              className="h-full rounded-xs transition-[width] duration-150"
                              style={{
                                width: `${entry.barWidthPct.toFixed(1)}%`,
                                backgroundColor: barColor,
                              }}
                            />
                          </div>
                          <span className="w-11 text-right font-mono tabular-nums text-[11px] text-slate-500 dark:text-slate-400 shrink-0">
                            {entry.shareOfParentPct >= 0.1
                              ? `${entry.shareOfParentPct.toFixed(1)}%`
                              : '<0.1%'}
                          </span>
                        </div>
                      </td>
                    )}

                    {/* Auto-scaled smart byte size (B / KB / MB / GB / TB) */}
                    <td className="py-2 px-2 text-right align-middle font-mono tabular-nums text-[12px] whitespace-nowrap">
                      <span
                        className={
                          entry.unit === 'GB' || entry.unit === 'TB'
                            ? 'font-semibold text-slate-900 dark:text-slate-50'
                            : 'text-slate-700 dark:text-slate-300'
                        }
                      >
                        {entry.formattedSize}
                      </span>
                    </td>

                    {!compact && (
                      <td className="hidden md:table-cell py-2 px-2 align-middle text-[12px] text-slate-500 dark:text-slate-400 whitespace-nowrap">
                        {node.isDir
                          ? `${entry.nestedFiles} files`
                          : node.extension
                            ? `.${node.extension.toLowerCase()}`
                            : 'file'}
                      </td>
                    )}

                    {!compact && (
                      <td className="hidden xl:table-cell py-2 px-3 text-right align-middle font-mono tabular-nums text-[11.5px] text-slate-500 dark:text-slate-400 whitespace-nowrap">
                        {formatShortDate(node.modified)}
                      </td>
                    )}
                  </tr>
                );
              })
            )}
          </tbody>
        </table>
      </div>
    </section>
  );
};

export const ExplorerView: React.FC<ExplorerViewProps> = ({
  volumes,
  activeDriveLetter,
  currentPath,
  onSelectDrive,
  onNavigatePath,
  analyzeStorage,
  onToggleAnalyzeStorage,
  dualPane,
  onToggleDualPane,
  onDeleteNodes,
  onCreateFolder,
  onRenameNode,
  onCopyNodes,
  onJumpToRepair,
  recentOps,
}) => {
  const [leftSelected, setLeftSelected] = useState<Set<string>>(new Set());
  const [rightDriveLetter, setRightDriveLetter] = useState<string>('E:');
  const [rightPath, setRightPath] = useState<string>('E:\\');
  const [rightSelected, setRightSelected] = useState<Set<string>>(new Set());
  const [focusedNode, setFocusedNode] = useState<FSNode | null>(null);
  const [copiedPathFeedback, setCopiedPathFeedback] = useState(false);

  const leftDrive = volumes.find((v) => v.letter === activeDriveLetter) ?? volumes[0];
  const rightDrive = volumes.find((v) => v.letter === rightDriveLetter) ?? volumes[0];

  const leftFolder = useMemo(
    () => findNodeByPath(leftDrive.root, currentPath) ?? leftDrive.root,
    [leftDrive.root, currentPath]
  );
  const rightFolder = useMemo(
    () => findNodeByPath(rightDrive.root, rightPath) ?? rightDrive.root,
    [rightDrive.root, rightPath]
  );

  const inspectedNode = useMemo(() => {
    if (focusedNode) return focusedNode;
    const kids = leftFolder.children ?? [];
    if (kids.length === 0) return leftFolder;
    return [...kids].sort((a, b) => (b.totalSize ?? b.size) - (a.totalSize ?? a.size))[0];
  }, [focusedNode, leftFolder]);

  const toggleSetItem = (
    setter: React.Dispatch<React.SetStateAction<Set<string>>>,
    id: string
  ) => {
    setter((prev) => {
      const next = new Set(prev);
      if (next.has(id)) next.delete(id);
      else next.add(id);
      return next;
    });
  };

  const handleCopyLeftToRight = () => {
    const sources = (leftFolder.children ?? []).filter((c) => leftSelected.has(c.id));
    if (sources.length === 0) return;
    onCopyNodes(leftDrive.letter, rightDrive.letter, rightFolder.path, sources);
    setLeftSelected(new Set());
  };

  const handleCopyRightToLeft = () => {
    const sources = (rightFolder.children ?? []).filter((c) => rightSelected.has(c.id));
    if (sources.length === 0) return;
    onCopyNodes(rightDrive.letter, leftDrive.letter, leftFolder.path, sources);
    setRightSelected(new Set());
  };

  const handleCopyWin32Path = async (p: string) => {
    try {
      await navigator.clipboard.writeText(p);
      setCopiedPathFeedback(true);
      setTimeout(() => setCopiedPathFeedback(false), 1500);
    } catch {
      // Ignore if clipboard blocked
    }
  };

  const latestOp = recentOps[0] ?? null;

  return (
    <div className="flex flex-col h-full min-h-0 gap-3.5">
      {/* Primary Workspace Mode Bar */}
      <div className="flex flex-wrap items-center justify-between gap-3">
        <div className="flex flex-wrap items-center gap-2">
          {/* Storage Usage Analysis Mode Toggle (Core User Requirement) */}
          <button
            type="button"
            role="switch"
            aria-checked={analyzeStorage}
            onClick={onToggleAnalyzeStorage}
            className={`inline-flex items-center gap-2 px-3.5 py-2 rounded-md text-[12.5px] font-semibold border transition-colors whitespace-nowrap ${
              analyzeStorage
                ? 'bg-blue-600 text-white border-blue-600 hover:bg-blue-500'
                : 'bg-white dark:bg-[#141B26] text-slate-700 dark:text-slate-200 border-slate-200 dark:border-[#273246] hover:border-blue-500/50'
            }`}
          >
            <BarChart3 className="w-4 h-4 shrink-0" />
            <span>Analyze Storage: {analyzeStorage ? 'ON' : 'OFF'}</span>
            <span
              className={`font-mono text-[11px] ${
                analyzeStorage ? 'text-blue-100' : 'text-slate-400 dark:text-slate-500'
              }`}
            >
              Alt+S
            </span>
          </button>

          {/* Dual Pane Mode Toggle */}
          <button
            type="button"
            role="switch"
            aria-checked={dualPane}
            onClick={onToggleDualPane}
            className={`inline-flex items-center gap-2 px-3.5 py-2 rounded-md text-[12.5px] font-medium border transition-colors whitespace-nowrap ${
              dualPane
                ? 'bg-slate-900 dark:bg-slate-100 text-white dark:text-slate-900 border-slate-900 dark:border-slate-100'
                : 'bg-white dark:bg-[#141B26] text-slate-700 dark:text-slate-200 border-slate-200 dark:border-[#273246] hover:border-slate-400'
            }`}
          >
            <Columns2 className="w-4 h-4 shrink-0" />
            <span>Dual Pane</span>
            <span className="font-mono text-[11px] opacity-60">Alt+D</span>
          </button>
        </div>

        {/* Last completed fast file operation benchmark feedback */}
        {latestOp ? (
          <div className="flex items-center gap-2 text-[12px] text-slate-600 dark:text-slate-300 font-mono tabular-nums">
            <span className="text-emerald-600 dark:text-emerald-400 font-semibold">
              {latestOp.summary}
            </span>
            <span aria-hidden="true" className="text-slate-400">·</span>
            <span>{latestOp.elapsedMs.toFixed(1)} ms</span>
            <span aria-hidden="true" className="text-slate-400">·</span>
            <span>{latestOp.vsPowershellSpeedup} vs PowerShell</span>
          </div>
        ) : (
          <div className="text-[12px] text-slate-500 dark:text-slate-400">
            NTFS MFT direct index · {leftDrive.model} · {leftDrive.busType}
          </div>
        )}
      </div>

      {/* Main Split Area: Single Pane + Inspector OR Dual Pane */}
      <div className="flex-1 min-h-0 flex flex-col lg:flex-row gap-3.5">
        <ExplorerPane
          paneId="left"
          volumes={volumes}
          driveLetter={leftDrive.letter}
          path={leftFolder.path}
          onChangeDrive={(letter) => {
            onSelectDrive(letter);
            const target = volumes.find((v) => v.letter === letter);
            if (target) onNavigatePath(target.root.path);
          }}
          onNavigate={onNavigatePath}
          analyzeStorage={analyzeStorage}
          selectedIds={leftSelected}
          onToggleSelect={(id) => toggleSetItem(setLeftSelected, id)}
          onSelectAll={(ids) => setLeftSelected(new Set(ids))}
          onClearSelect={() => setLeftSelected(new Set())}
          focusedNode={focusedNode}
          onFocusNode={setFocusedNode}
          onDeleteSelected={() => {
            onDeleteNodes(leftDrive.letter, Array.from(leftSelected));
            setLeftSelected(new Set());
          }}
          onCreateFolder={(name) => onCreateFolder(leftDrive.letter, leftFolder.path, name)}
          onRenameNode={(nodeId, newName) => onRenameNode(leftDrive.letter, nodeId, newName)}
          onCopyToOtherPane={dualPane ? handleCopyLeftToRight : undefined}
          otherPaneLabel={rightDrive.letter}
          onPurgeArtifacts={() => {
            const ids = (leftFolder.children ?? [])
              .filter((c) => Boolean(c.artifactKind))
              .map((c) => c.id);
            if (ids.length > 0) {
              onDeleteNodes(leftDrive.letter, ids, true);
              setLeftSelected(new Set());
            }
          }}
          onJumpToRepair={onJumpToRepair}
          compact={dualPane}
        />

        {dualPane ? (
          <ExplorerPane
            paneId="right"
            volumes={volumes}
            driveLetter={rightDrive.letter}
            path={rightFolder.path}
            onChangeDrive={(letter) => {
              setRightDriveLetter(letter);
              const target = volumes.find((v) => v.letter === letter);
              if (target) setRightPath(target.root.path);
            }}
            onNavigate={setRightPath}
            analyzeStorage={analyzeStorage}
            selectedIds={rightSelected}
            onToggleSelect={(id) => toggleSetItem(setRightSelected, id)}
            onSelectAll={(ids) => setRightSelected(new Set(ids))}
            onClearSelect={() => setRightSelected(new Set())}
            focusedNode={focusedNode}
            onFocusNode={setFocusedNode}
            onDeleteSelected={() => {
              onDeleteNodes(rightDrive.letter, Array.from(rightSelected));
              setRightSelected(new Set());
            }}
            onCreateFolder={(name) => onCreateFolder(rightDrive.letter, rightFolder.path, name)}
            onRenameNode={(nodeId, newName) => onRenameNode(rightDrive.letter, nodeId, newName)}
            onCopyToOtherPane={handleCopyRightToLeft}
            otherPaneLabel={leftDrive.letter}
            onPurgeArtifacts={() => {
              const ids = (rightFolder.children ?? [])
                .filter((c) => Boolean(c.artifactKind))
                .map((c) => c.id);
              if (ids.length > 0) {
                onDeleteNodes(rightDrive.letter, ids, true);
                setRightSelected(new Set());
              }
            }}
            onJumpToRepair={onJumpToRepair}
            compact
          />
        ) : (
          /* Single-Pane Side Inspector Panel */
          <aside className="w-full lg:w-[300px] xl:w-[320px] shrink-0 flex flex-col bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg overflow-hidden">
            <div className="px-4 py-2.5 border-b border-slate-200 dark:border-[#1E2634] bg-slate-50/70 dark:bg-[#0E131B] flex items-center justify-between">
              <span className="text-[12px] font-semibold text-slate-700 dark:text-slate-200">
                Node Inspector
              </span>
              {inspectedNode && (
                <button
                  type="button"
                  onClick={() => handleCopyWin32Path(inspectedNode.path)}
                  className="text-[11px] font-medium text-blue-600 dark:text-blue-400 hover:underline whitespace-nowrap"
                >
                  {copiedPathFeedback ? 'Path Copied' : 'Copy Path'}
                </button>
              )}
            </div>

            {inspectedNode ? (
              <div className="p-4 space-y-4 overflow-y-auto flex-1 text-[12.5px]">
                <div>
                  <h3 className="font-semibold text-slate-900 dark:text-slate-50 break-all leading-snug">
                    {inspectedNode.name}
                  </h3>
                  <p className="mt-1 font-mono text-[11px] text-slate-500 dark:text-slate-400 break-all">
                    \\?\{normalizePath(inspectedNode.path)}
                  </p>
                </div>

                <dl className="grid grid-cols-2 gap-y-2.5 gap-x-3 pt-3 border-t border-slate-200 dark:border-[#1E2634]">
                  <div>
                    <dt className="text-[11px] text-slate-500 dark:text-slate-400">Size</dt>
                    <dd className="font-mono tabular-nums font-semibold text-slate-900 dark:text-slate-100">
                      {formatBytes(inspectedNode.totalSize ?? inspectedNode.size)}
                    </dd>
                  </div>
                  <div>
                    <dt className="text-[11px] text-slate-500 dark:text-slate-400">Category</dt>
                    <dd className="text-slate-800 dark:text-slate-200">{inspectedNode.category}</dd>
                  </div>
                  <div>
                    <dt className="text-[11px] text-slate-500 dark:text-slate-400">Modified</dt>
                    <dd className="font-mono tabular-nums text-[11.5px] text-slate-700 dark:text-slate-300">
                      {formatShortDate(inspectedNode.modified)}
                    </dd>
                  </div>
                  <div>
                    <dt className="text-[11px] text-slate-500 dark:text-slate-400">Structure</dt>
                    <dd className="font-mono tabular-nums text-slate-700 dark:text-slate-300">
                      {inspectedNode.isDir
                        ? `${inspectedNode.folderCount ?? 0}d / ${inspectedNode.fileCount ?? 0}f`
                        : inspectedNode.extension
                          ? `.${inspectedNode.extension}`
                          : 'binary'}
                    </dd>
                  </div>
                </dl>

                {inspectedNode.isDir && (inspectedNode.children?.length ?? 0) > 0 && (
                  <div className="pt-3 border-t border-slate-200 dark:border-[#1E2634] space-y-2">
                    <div className="flex items-center justify-between text-[11px] text-slate-500 dark:text-slate-400">
                      <span>Top Consumers Inside</span>
                      <button
                        type="button"
                        onClick={() => onNavigatePath(inspectedNode.path)}
                        className="text-blue-600 dark:text-blue-400 hover:underline font-medium"
                      >
                        Open Folder
                      </button>
                    </div>
                    <div className="space-y-2">
                      {[...(inspectedNode.children ?? [])]
                        .sort((a, b) => (b.totalSize ?? b.size) - (a.totalSize ?? a.size))
                        .slice(0, 4)
                        .map((child) => {
                          const cBytes = child.totalSize ?? child.size;
                          const pct =
                            (cBytes / Math.max(1, inspectedNode.totalSize ?? inspectedNode.size)) *
                            100;
                          return (
                            <div key={child.id} className="space-y-1">
                              <div className="flex items-center justify-between gap-2 text-[11.5px]">
                                <span className="font-mono text-slate-700 dark:text-slate-300 truncate">
                                  {child.name}
                                </span>
                                <span className="font-mono tabular-nums text-slate-500 dark:text-slate-400 shrink-0">
                                  {formatBytes(cBytes)}
                                </span>
                              </div>
                              <div className="h-1.5 w-full rounded-xs bg-slate-200 dark:bg-[#1C2433] overflow-hidden">
                                <div
                                  className={`h-full rounded-xs ${
                                    child.artifactKind ? 'bg-amber-500' : 'bg-blue-500'
                                  }`}
                                  style={{ width: `${Math.max(2, pct)}%` }}
                                />
                              </div>
                            </div>
                          );
                        })}
                    </div>
                  </div>
                )}

                {inspectedNode.sha256 && (
                  <div className="pt-3 border-t border-slate-200 dark:border-[#1E2634]">
                    <div className="text-[11px] text-slate-500 dark:text-slate-400 mb-1">
                      SHA-256 Digest
                    </div>
                    <div className="font-mono text-[11px] text-slate-600 dark:text-slate-300 break-all bg-slate-50 dark:bg-[#0B0E13] p-2 rounded border border-slate-200 dark:border-[#1E2634]">
                      {inspectedNode.sha256}
                    </div>
                  </div>
                )}

                {(inspectedNode.lockedByProcess || inspectedNode.longPath || inspectedNode.symlinkBroken) && (
                  <div className="pt-3 border-t border-slate-200 dark:border-[#1E2634] space-y-2">
                    <div className="text-[11px] font-semibold text-amber-600 dark:text-amber-400">
                      Windows OS Blocker Detected
                    </div>
                    {inspectedNode.lockedByProcess && (
                      <p className="text-[12px] text-slate-600 dark:text-slate-300">
                        Held open by <span className="font-mono">{inspectedNode.lockedByProcess}</span>.
                      </p>
                    )}
                    {inspectedNode.longPath && (
                      <p className="text-[12px] text-slate-600 dark:text-slate-300">
                        Path length ({inspectedNode.path.length} chars) exceeds Win32 MAX_PATH (260).
                      </p>
                    )}
                    {inspectedNode.symlinkBroken && (
                      <p className="text-[12px] text-slate-600 dark:text-slate-300">
                        Dangling NTFS reparse junction pointing to a removed directory.
                      </p>
                    )}
                    <button
                      type="button"
                      onClick={() => onJumpToRepair(leftDrive.letter)}
                      className="inline-flex items-center gap-1.5 px-3 py-1.5 rounded-md text-[12px] font-medium bg-amber-600 hover:bg-amber-500 text-white transition-colors whitespace-nowrap"
                    >
                      <Wrench className="w-3.5 h-3.5" />
                      <span>Fix in Drive Repair</span>
                    </button>
                  </div>
                )}

                {inspectedNode.previewText && (
                  <div className="pt-3 border-t border-slate-200 dark:border-[#1E2634]">
                    <div className="text-[11px] text-slate-500 dark:text-slate-400 mb-1.5">
                      Quick Source Preview
                    </div>
                    <pre className="p-2.5 rounded bg-slate-50 dark:bg-[#0B0E13] border border-slate-200 dark:border-[#1E2634] font-mono text-[11px] text-slate-700 dark:text-slate-300 overflow-x-auto max-h-48 whitespace-pre-wrap">
                      {inspectedNode.previewText}
                    </pre>
                  </div>
                )}
              </div>
            ) : (
              <div className="p-5 flex-1 flex flex-col justify-center text-center text-[12.5px] text-slate-500 dark:text-slate-400 space-y-2">
                <p>Select any folder or file to inspect its NTFS path, SHA-256 hash, lock status, or source preview.</p>
              </div>
            )}
          </aside>
        )}
      </div>
    </div>
  );
};
