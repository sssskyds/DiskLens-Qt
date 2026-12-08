import React, { useMemo, useState } from 'react';
import {
  ChevronRight,
  Folder,
  Trash2,
  ArrowLeft,
  ExternalLink,
  CheckCircle2,
} from 'lucide-react';
import type { VolumeDrive } from '../types/filesystem';
import {
  analyzeFileTypes,
  buildTreemapLayout,
  findDuplicates,
  findNodeByPath,
  formatBytes,
  getBreadcrumbs,
  getTopLargeFiles,
} from '../engine/fsEngine';

interface AnalyticsViewProps {
  volumes: VolumeDrive[];
  activeDrive: VolumeDrive;
  onDeleteNodes: (driveLetter: string, ids: string[], isPurge?: boolean) => void;
  onRevealInExplorer: (driveLetter: string, folderPath: string) => void;
}

type AnalyticsSubTab = 'treemap' | 'types' | 'large' | 'duplicates';

export const AnalyticsView: React.FC<AnalyticsViewProps> = ({
  volumes,
  activeDrive,
  onDeleteNodes,
  onRevealInExplorer,
}) => {
  const [subTab, setSubTab] = useState<AnalyticsSubTab>('treemap');
  const [treemapPath, setTreemapPath] = useState<string>(activeDrive.root.path);
  const [selectedCategory, setSelectedCategory] = useState<string | null>(null);
  const [selectedDupes, setSelectedDupes] = useState<Map<string, string>>(new Map()); // nodeId -> driveLetter

  const treemapRoot = useMemo(
    () => findNodeByPath(activeDrive.root, treemapPath) ?? activeDrive.root,
    [activeDrive.root, treemapPath]
  );

  const treemapRects = useMemo(() => buildTreemapLayout(treemapRoot, 24), [treemapRoot]);
  const treemapCrumbs = useMemo(() => getBreadcrumbs(treemapRoot.path), [treemapRoot.path]);
  const categories = useMemo(() => analyzeFileTypes(activeDrive.root), [activeDrive.root]);
  const largeFiles = useMemo(() => getTopLargeFiles(activeDrive.root, 30), [activeDrive.root]);
  const duplicateGroups = useMemo(() => findDuplicates(volumes, 'ALL'), [volumes]);

  const totalReclaimable = useMemo(
    () => duplicateGroups.reduce((s, g) => s + g.reclaimableBytes, 0),
    [duplicateGroups]
  );

  const handleSmartSelectDuplicates = () => {
    const map = new Map<string, string>();
    for (const g of duplicateGroups) {
      // Keep the oldest copy, mark all newer duplicates for safe removal
      const sorted = [...g.files].sort(
        (a, b) => new Date(a.node.modified).getTime() - new Date(b.node.modified).getTime()
      );
      for (let i = 1; i < sorted.length; i++) {
        map.set(sorted[i].node.id, sorted[i].driveLetter);
      }
    }
    setSelectedDupes(map);
  };

  const handleReclaimSelectedDuplicates = () => {
    if (selectedDupes.size === 0) return;
    const byDrive = new Map<string, string[]>();
    for (const [nodeId, letter] of selectedDupes.entries()) {
      const list = byDrive.get(letter) ?? [];
      list.push(nodeId);
      byDrive.set(letter, list);
    }
    for (const [letter, ids] of byDrive.entries()) {
      onDeleteNodes(letter, ids);
    }
    setSelectedDupes(new Map());
  };

  return (
    <div className="flex flex-col h-full min-h-0 gap-4">
      {/* Sub-navigation segmented bar + Drive KPI strip */}
      <div className="flex flex-wrap items-center justify-between gap-3">
        <div
          role="tablist"
          aria-label="Storage analytics views"
          className="inline-flex items-center gap-1 p-1 rounded-md bg-slate-100 dark:bg-[#141B26] border border-slate-200 dark:border-[#222C3D]"
        >
          {(
            [
              ['treemap', 'Space Map'],
              ['types', 'File Types'],
              ['large', 'Large Files'],
              ['duplicates', `Duplicates (${duplicateGroups.length})`],
            ] as const
          ).map(([id, label]) => (
            <button
              key={id}
              type="button"
              role="tab"
              aria-selected={subTab === id}
              onClick={() => setSubTab(id)}
              className={`px-3 py-1.5 rounded text-[12.5px] font-medium transition-colors whitespace-nowrap ${
                subTab === id
                  ? 'bg-white dark:bg-[#212C3E] text-slate-900 dark:text-white shadow-xs'
                  : 'text-slate-600 dark:text-slate-400 hover:text-slate-900 dark:hover:text-slate-200'
              }`}
            >
              {label}
            </button>
          ))}
        </div>

        <div className="flex items-center gap-3 text-[12px] font-mono tabular-nums text-slate-600 dark:text-slate-400">
          <span>
            Indexed: <strong className="text-slate-900 dark:text-slate-100">{formatBytes(activeDrive.root.totalSize ?? 0)}</strong>
          </span>
          <span aria-hidden="true">·</span>
          <span>{activeDrive.root.fileCount ?? 0} files</span>
          <span aria-hidden="true">·</span>
          <span>
            Duplicate waste: <strong className="text-amber-600 dark:text-amber-400">{formatBytes(totalReclaimable)}</strong>
          </span>
        </div>
      </div>

      {/* 1. Interactive Space Map Treemap */}
      {subTab === 'treemap' && (
        <div className="flex-1 min-h-[420px] flex flex-col bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg overflow-hidden">
          <div className="flex items-center justify-between gap-2 px-4 py-2.5 border-b border-slate-200 dark:border-[#1E2634] bg-slate-50/70 dark:bg-[#0E131B]">
            <div className="flex items-center gap-1.5 text-[12px] font-mono min-w-0 overflow-x-auto">
              {treemapCrumbs.length > 1 && (
                <button
                  type="button"
                  onClick={() => setTreemapPath(treemapCrumbs[treemapCrumbs.length - 2].path)}
                  aria-label="Zoom out one folder level"
                  className="p-1 rounded hover:bg-slate-200 dark:hover:bg-white/[0.08] mr-1"
                >
                  <ArrowLeft className="w-3.5 h-3.5" />
                </button>
              )}
              {treemapCrumbs.map((c, i) => (
                <React.Fragment key={c.path}>
                  {i > 0 && <ChevronRight className="w-3 h-3 text-slate-400 shrink-0" />}
                  <button
                    type="button"
                    onClick={() => setTreemapPath(c.path)}
                    className={`px-1.5 py-0.5 rounded whitespace-nowrap ${
                      i === treemapCrumbs.length - 1
                        ? 'font-semibold text-slate-900 dark:text-white'
                        : 'text-slate-500 hover:text-slate-900 dark:hover:text-slate-200'
                    }`}
                  >
                    {c.label}
                  </button>
                </React.Fragment>
              ))}
            </div>

            <button
              type="button"
              onClick={() => onRevealInExplorer(activeDrive.letter, treemapRoot.path)}
              className="inline-flex items-center gap-1.5 text-[12px] font-medium text-blue-600 dark:text-blue-400 hover:underline whitespace-nowrap shrink-0"
            >
              <ExternalLink className="w-3.5 h-3.5" />
              <span>Open in Explorer</span>
            </button>
          </div>

          <div className="flex-1 p-3 relative min-h-[360px]" data-testid="treemap-canvas">
            <div className="relative w-full h-full min-h-[340px] rounded bg-slate-100 dark:bg-[#0B0E13] overflow-hidden">
              {treemapRects.map((rect) => {
                const isClickableDir = rect.node.isDir && (rect.node.children?.length ?? 0) > 0;
                const showLabel = rect.width >= 9 && rect.height >= 10;
                return (
                  <button
                    key={rect.node.id}
                    type="button"
                    onClick={() => {
                      if (isClickableDir) setTreemapPath(rect.node.path);
                    }}
                    title={`${rect.node.name} — ${formatBytes(rect.node.totalSize ?? rect.node.size)} (${rect.sharePct.toFixed(1)}%)${isClickableDir ? ' · Click to drill down' : ''}`}
                    className={`absolute p-2 text-left border border-white/80 dark:border-[#0B0E13] transition-opacity overflow-hidden ${
                      isClickableDir ? 'cursor-pointer hover:opacity-90' : 'cursor-default'
                    }`}
                    style={{
                      left: `${rect.x}%`,
                      top: `${rect.y}%`,
                      width: `${rect.width}%`,
                      height: `${rect.height}%`,
                      backgroundColor: rect.color,
                    }}
                  >
                    {showLabel && (
                      <div className="flex flex-col h-full justify-between text-white">
                        <div className="flex items-center gap-1 min-w-0">
                          {rect.node.isDir && <Folder className="w-3.5 h-3.5 shrink-0 opacity-90" />}
                          <span className="text-[12px] font-semibold truncate drop-shadow-xs">
                            {rect.node.name}
                          </span>
                        </div>
                        <div className="font-mono tabular-nums text-[11px] opacity-90 truncate">
                          {formatBytes(rect.node.totalSize ?? rect.node.size)} · {rect.sharePct.toFixed(1)}%
                        </div>
                      </div>
                    )}
                  </button>
                );
              })}
            </div>
          </div>
        </div>
      )}

      {/* 2. File Types Breakdown */}
      {subTab === 'types' && (
        <div className="flex-1 grid grid-cols-1 lg:grid-cols-12 gap-4 min-h-0">
          <div className="lg:col-span-7 bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg p-5 overflow-y-auto">
            <h3 className="text-[14px] font-semibold text-slate-900 dark:text-slate-100 mb-4">
              Storage Distribution by Category ({activeDrive.letter})
            </h3>
            <div className="space-y-3.5">
              {categories.map((cat) => {
                const isSelected = selectedCategory === cat.category;
                return (
                  <button
                    key={cat.category}
                    type="button"
                    onClick={() => setSelectedCategory(isSelected ? null : cat.category)}
                    className={`w-full text-left p-2.5 rounded-md border transition-colors ${
                      isSelected
                        ? 'border-blue-500/50 bg-blue-50/40 dark:bg-blue-950/20'
                        : 'border-transparent hover:bg-slate-50 dark:hover:bg-white/[0.03]'
                    }`}
                  >
                    <div className="flex items-center justify-between text-[13px] mb-1.5">
                      <span className="font-medium text-slate-900 dark:text-slate-100">
                        {cat.category}
                      </span>
                      <span className="font-mono tabular-nums text-[12px] text-slate-700 dark:text-slate-300">
                        {formatBytes(cat.totalBytes)} · {cat.percentage.toFixed(1)}% · {cat.fileCount} files
                      </span>
                    </div>
                    <div className="h-2 w-full rounded-xs bg-slate-200 dark:bg-[#1C2433] overflow-hidden">
                      <div
                        className="h-full rounded-xs"
                        style={{
                          width: `${Math.max(1.5, cat.percentage)}%`,
                          backgroundColor: cat.color,
                        }}
                      />
                    </div>
                  </button>
                );
              })}
            </div>
          </div>

          <div className="lg:col-span-5 bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg p-5 overflow-y-auto">
            <h3 className="text-[14px] font-semibold text-slate-900 dark:text-slate-100 mb-3">
              {selectedCategory ? `Extensions in ${selectedCategory}` : 'Top Extensions (All Categories)'}
            </h3>
            <div className="divide-y divide-slate-100 dark:divide-[#192130]">
              {(selectedCategory
                ? categories.find((c) => c.category === selectedCategory)?.extensions ?? []
                : categories
                    .flatMap((c) => c.extensions)
                    .sort((a, b) => b.bytes - a.bytes)
                    .slice(0, 15)
              ).map((ext) => (
                <div
                  key={ext.ext}
                  className="py-2.5 flex items-center justify-between text-[12.5px]"
                >
                  <span className="font-mono font-semibold text-slate-800 dark:text-slate-200">
                    {ext.ext}
                  </span>
                  <span className="font-mono tabular-nums text-slate-600 dark:text-slate-400">
                    {formatBytes(ext.bytes)} · {ext.count} files
                  </span>
                </div>
              ))}
            </div>
          </div>
        </div>
      )}

      {/* 3. Large Files Top-N */}
      {subTab === 'large' && (
        <div className="flex-1 bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg overflow-auto">
          <table className="w-full text-left border-collapse">
            <thead className="sticky top-0 bg-slate-50 dark:bg-[#0E131B] border-b border-slate-200 dark:border-[#1E2634] text-[11px] font-semibold text-slate-500 dark:text-slate-400">
              <tr>
                <th className="py-2.5 px-4">File</th>
                <th className="py-2.5 px-3">Path</th>
                <th className="py-2.5 px-3">Category</th>
                <th className="py-2.5 px-3 text-right">Size</th>
                <th className="py-2.5 px-4 text-right">Actions</th>
              </tr>
            </thead>
            <tbody className="divide-y divide-slate-100 dark:divide-[#192130] text-[12.5px]">
              {largeFiles.map((file) => {
                const parentDir = file.path.slice(0, file.path.lastIndexOf('\\')) || activeDrive.root.path;
                return (
                  <tr key={file.id} className="hover:bg-slate-50 dark:hover:bg-white/[0.025]">
                    <td className="py-2.5 px-4 font-mono font-medium text-slate-900 dark:text-slate-100 whitespace-nowrap">
                      {file.name}
                    </td>
                    <td className="py-2.5 px-3 font-mono text-[11.5px] text-slate-500 dark:text-slate-400 max-w-md truncate">
                      {file.path}
                    </td>
                    <td className="py-2.5 px-3 text-slate-600 dark:text-slate-300 whitespace-nowrap">
                      {file.category}
                    </td>
                    <td className="py-2.5 px-3 text-right font-mono tabular-nums font-semibold text-slate-900 dark:text-slate-100 whitespace-nowrap">
                      {formatBytes(file.size)}
                    </td>
                    <td className="py-2.5 px-4 text-right whitespace-nowrap">
                      <div className="inline-flex items-center gap-2">
                        <button
                          type="button"
                          onClick={() => onRevealInExplorer(activeDrive.letter, parentDir)}
                          className="text-[12px] text-blue-600 dark:text-blue-400 hover:underline"
                        >
                          Reveal
                        </button>
                        <button
                          type="button"
                          onClick={() => onDeleteNodes(activeDrive.letter, [file.id])}
                          aria-label={`Delete ${file.name}`}
                          className="text-[12px] text-red-600 dark:text-red-400 hover:underline"
                        >
                          Delete
                        </button>
                      </div>
                    </td>
                  </tr>
                );
              })}
            </tbody>
          </table>
        </div>
      )}

      {/* 4. SHA-256 Verified Duplicate Finder */}
      {subTab === 'duplicates' && (
        <div className="flex-1 flex flex-col gap-3 min-h-0">
          <div className="flex flex-wrap items-center justify-between gap-2 px-4 py-3 bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg">
            <div className="text-[12.5px] text-slate-600 dark:text-slate-300">
              Exact two-stage size + full SHA-256 verification across all mounted volumes.{' '}
              <strong className="font-mono tabular-nums text-slate-900 dark:text-white">
                {formatBytes(totalReclaimable)}
              </strong>{' '}
              reclaimable.
            </div>
            <div className="flex items-center gap-2">
              <button
                type="button"
                onClick={handleSmartSelectDuplicates}
                disabled={duplicateGroups.length === 0}
                className="px-3 py-1.5 rounded-md text-[12px] font-medium border border-slate-200 dark:border-[#2A364B] text-slate-700 dark:text-slate-200 hover:bg-slate-100 dark:hover:bg-white/[0.05] disabled:opacity-40 whitespace-nowrap"
              >
                Auto-Select Redundant Copies
              </button>
              <button
                type="button"
                onClick={handleReclaimSelectedDuplicates}
                disabled={selectedDupes.size === 0}
                className="inline-flex items-center gap-1.5 px-3.5 py-1.5 rounded-md text-[12px] font-medium bg-red-600 hover:bg-red-500 text-white disabled:opacity-40 whitespace-nowrap"
              >
                <Trash2 className="w-3.5 h-3.5" />
                <span>Reclaim Selected ({selectedDupes.size})</span>
              </button>
            </div>
          </div>

          <div className="flex-1 overflow-y-auto space-y-3">
            {duplicateGroups.length === 0 ? (
              <div className="p-10 text-center bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg">
                <CheckCircle2 className="w-7 h-7 text-emerald-500 mx-auto mb-2" />
                <p className="text-[14px] font-medium text-slate-900 dark:text-slate-100">
                  Zero SHA-256 duplicates remaining
                </p>
                <p className="text-[12.5px] text-slate-500 dark:text-slate-400 mt-1">
                  All scanned volumes are deduplicated.
                </p>
              </div>
            ) : (
              duplicateGroups.map((group) => (
                <div
                  key={group.sha256}
                  className="bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg overflow-hidden"
                >
                  <div className="flex flex-wrap items-center justify-between gap-2 px-4 py-2.5 bg-slate-50/70 dark:bg-[#0E131B] border-b border-slate-200 dark:border-[#1E2634] text-[12px]">
                    <span className="font-mono text-slate-600 dark:text-slate-300">
                      SHA-256: {group.sha256.slice(0, 16)}…
                    </span>
                    <span className="font-mono tabular-nums text-slate-700 dark:text-slate-300">
                      {group.files.length} identical copies · {formatBytes(group.sizeBytes)} each ·{' '}
                      <strong className="text-amber-600 dark:text-amber-400">
                        {formatBytes(group.reclaimableBytes)} reclaimable
                      </strong>
                    </span>
                  </div>
                  <div className="divide-y divide-slate-100 dark:divide-[#192130]">
                    {group.files.map((item) => {
                      const checked = selectedDupes.has(item.node.id);
                      return (
                        <label
                          key={item.node.id}
                          className="flex items-center justify-between gap-3 px-4 py-2.5 text-[12.5px] hover:bg-slate-50 dark:hover:bg-white/[0.025] cursor-pointer"
                        >
                          <span className="flex items-center gap-3 min-w-0">
                            <input
                              type="checkbox"
                              checked={checked}
                              onChange={(e) => {
                                setSelectedDupes((prev) => {
                                  const next = new Map(prev);
                                  if (e.target.checked) next.set(item.node.id, item.driveLetter);
                                  else next.delete(item.node.id);
                                  return next;
                                });
                              }}
                              className="rounded border-slate-300 dark:border-slate-600"
                            />
                            <span className="font-mono text-slate-800 dark:text-slate-200 truncate">
                              {item.node.path}
                            </span>
                          </span>
                          <span className="font-mono tabular-nums text-[11.5px] text-slate-500 dark:text-slate-400 shrink-0">
                            {item.node.modified.slice(0, 10)}
                          </span>
                        </label>
                      );
                    })}
                  </div>
                </div>
              ))
            )}
          </div>
        </div>
      )}
    </div>
  );
};
