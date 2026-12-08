import React, { useMemo, useState } from 'react';
import {
  Search,
  FolderSync,
  FolderPlus,
  AlertCircle,
  CheckCircle2,
  ArrowRight,
  ExternalLink,
} from 'lucide-react';
import type {
  ConflictResolution,
  FileCategory,
  OrganizerRule,
  SearchFilter,
  VolumeDrive,
} from '../types/filesystem';
import {
  BUILTIN_TEMPLATES,
  findNodeByPath,
  flattenTree,
  formatBytes,
  previewOrganize,
  previewTemplatePaths,
  searchFileSystem,
  validateProjectName,
} from '../engine/fsEngine';

interface SearchAndAutoViewProps {
  volumes: VolumeDrive[];
  activeDrive: VolumeDrive;
  onRevealInExplorer: (driveLetter: string, folderPath: string) => void;
  onApplyOrganize: (
    driveLetter: string,
    folderPath: string,
    rule: OrganizerRule,
    conflictMode: ConflictResolution,
    customGlob: string,
    customFolder: string
  ) => { movedCount: number; skippedCount: number };
  onScaffoldTemplate: (
    driveLetter: string,
    destPath: string,
    templateId: string,
    projectName: string
  ) => void;
}

type ToolSubTab = 'search' | 'organizer' | 'templates';

export const SearchAndAutoView: React.FC<SearchAndAutoViewProps> = ({
  volumes,
  activeDrive,
  onRevealInExplorer,
  onApplyOrganize,
  onScaffoldTemplate,
}) => {
  const [subTab, setSubTab] = useState<ToolSubTab>('search');

  // Search state
  const [driveScope, setDriveScope] = useState<string>('ALL');
  const [filter, setFilter] = useState<SearchFilter>({
    query: '',
    mode: 'glob',
    extensions: [],
    category: 'All',
    minSizeBytes: 0,
    maxSizeBytes: null,
    onlyDevArtifacts: false,
    onlyLongPaths: false,
    includeDirectories: true,
  });
  const [minSizeMB, setMinSizeMB] = useState<string>('');

  const searchRes = useMemo(() => {
    const parsedMin = Number(minSizeMB);
    return searchFileSystem(volumes, driveScope, {
      ...filter,
      minSizeBytes: Number.isFinite(parsedMin) && parsedMin > 0 ? parsedMin * 1024 * 1024 : 0,
    });
  }, [volumes, driveScope, filter, minSizeMB]);

  // Organizer state
  const allDirsOnActive = useMemo(
    () => flattenTree(activeDrive.root, true).filter((n) => n.isDir),
    [activeDrive.root]
  );
  const defaultOrgDir =
    allDirsOnActive.find((d) => d.name === 'Downloads_Unsorted')?.path ?? activeDrive.root.path;

  const [orgFolderPath, setOrgFolderPath] = useState<string>(defaultOrgDir);
  const [orgRule, setOrgRule] = useState<OrganizerRule>('ByExtensionCategory');
  const [conflictMode, setConflictMode] = useState<ConflictResolution>('AutoRename');
  const [customGlob, setCustomGlob] = useState<string>('*.log');
  const [customFolder, setCustomFolder] = useState<string>('Logs');
  const [orgFeedback, setOrgFeedback] = useState<string | null>(null);

  const selectedOrgFolder = useMemo(
    () => findNodeByPath(activeDrive.root, orgFolderPath) ?? activeDrive.root,
    [activeDrive.root, orgFolderPath]
  );

  const orgPreview = useMemo(
    () => previewOrganize(selectedOrgFolder, orgRule, conflictMode, customGlob, customFolder),
    [selectedOrgFolder, orgRule, conflictMode, customGlob, customFolder]
  );

  // Templates state
  const [selectedTemplateId, setSelectedTemplateId] = useState<string>(BUILTIN_TEMPLATES[0].id);
  const [projectName, setProjectName] = useState<string>('fast-mft-tool');
  const [templateDestPath, setTemplateDestPath] = useState<string>(
    allDirsOnActive.find((d) => d.name === 'Workspaces')?.path ?? activeDrive.root.path
  );
  const [templateFeedback, setTemplateFeedback] = useState<string | null>(null);

  const selectedTemplate =
    BUILTIN_TEMPLATES.find((t) => t.id === selectedTemplateId) ?? BUILTIN_TEMPLATES[0];
  const projectValidation = validateProjectName(projectName);
  const templatePreviewLines = useMemo(
    () =>
      projectValidation.valid
        ? previewTemplatePaths(selectedTemplate, projectName.trim())
        : [],
    [selectedTemplate, projectName, projectValidation.valid]
  );

  return (
    <div className="flex flex-col h-full min-h-0 gap-4">
      {/* Sub-tabs */}
      <div className="flex flex-wrap items-center justify-between gap-3">
        <div
          role="tablist"
          aria-label="Search and automation tools"
          className="inline-flex items-center gap-1 p-1 rounded-md bg-slate-100 dark:bg-[#141B26] border border-slate-200 dark:border-[#222C3D]"
        >
          {(
            [
              ['search', 'MFT Index Search'],
              ['organizer', 'Rule Organizer'],
              ['templates', 'Project Templates'],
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

        {subTab === 'search' && (
          <div className="text-[12px] font-mono tabular-nums text-slate-500 dark:text-slate-400">
            {searchRes.items.length} matches across {searchRes.scannedNodes} MFT records in{' '}
            <strong className="text-emerald-600 dark:text-emerald-400">{searchRes.elapsedMs} ms</strong>
          </div>
        )}
      </div>

      {/* 1. MFT Instant Index Search */}
      {subTab === 'search' && (
        <div className="flex-1 flex flex-col gap-3 min-h-0">
          <div className="p-4 bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg space-y-3">
            <div className="flex flex-wrap items-center gap-2.5">
              <div className="relative flex-1 min-w-[220px]">
                <Search className="w-4 h-4 text-slate-400 absolute left-3 top-1/2 -translate-y-1/2" />
                <input
                  type="text"
                  aria-label="Search MFT index"
                  value={filter.query}
                  onChange={(e) => setFilter((f) => ({ ...f, query: e.target.value }))}
                  placeholder={
                    filter.mode === 'glob'
                      ? 'Glob query (e.g., *.cpp, *.vhdx, *node_modules*)'
                      : filter.mode === 'regex'
                        ? 'Regex query (e.g., \\.(pdb|dll)$)'
                        : 'Instant substring search across paths...'
                  }
                  className="w-full pl-9 pr-3 py-2 rounded-md text-[13px] font-mono bg-slate-50 dark:bg-[#0D121A] border border-slate-200 dark:border-[#263246] text-slate-900 dark:text-slate-100 focus:outline-none focus:border-blue-500"
                />
              </div>

              <select
                aria-label="Search match mode"
                value={filter.mode}
                onChange={(e) =>
                  setFilter((f) => ({ ...f, mode: e.target.value as SearchFilter['mode'] }))
                }
                className="px-3 py-2 rounded-md text-[12.5px] bg-slate-50 dark:bg-[#0D121A] border border-slate-200 dark:border-[#263246]"
              >
                <option value="glob">Glob (*)</option>
                <option value="substring">Substring</option>
                <option value="regex">Regex (/re/)</option>
              </select>

              <select
                aria-label="Volume scope"
                value={driveScope}
                onChange={(e) => setDriveScope(e.target.value)}
                className="px-3 py-2 rounded-md text-[12.5px] font-mono bg-slate-50 dark:bg-[#0D121A] border border-slate-200 dark:border-[#263246]"
              >
                <option value="ALL">All Volumes</option>
                {volumes.map((v) => (
                  <option key={v.id} value={v.letter}>
                    {v.letter} {v.label}
                  </option>
                ))}
              </select>

              <select
                aria-label="Category filter"
                value={filter.category}
                onChange={(e) =>
                  setFilter((f) => ({ ...f, category: e.target.value as FileCategory | 'All' }))
                }
                className="px-3 py-2 rounded-md text-[12.5px] bg-slate-50 dark:bg-[#0D121A] border border-slate-200 dark:border-[#263246]"
              >
                <option value="All">All Categories</option>
                <option value="Code">Code</option>
                <option value="Build Artifacts">Build Artifacts</option>
                <option value="Containers & VMs">Containers &amp; VMs</option>
                <option value="Archives">Archives</option>
                <option value="Databases & Logs">Databases &amp; Logs</option>
                <option value="System & Binaries">System &amp; Binaries</option>
              </select>

              <input
                type="number"
                min={0}
                value={minSizeMB}
                onChange={(e) => setMinSizeMB(e.target.value)}
                placeholder="Min MB"
                aria-label="Minimum file size in MB"
                className="w-24 px-2.5 py-2 rounded-md text-[12.5px] font-mono bg-slate-50 dark:bg-[#0D121A] border border-slate-200 dark:border-[#263246]"
              />
            </div>

            <div className="flex flex-wrap items-center gap-4 text-[12px] text-slate-600 dark:text-slate-300">
              <label className="inline-flex items-center gap-1.5 cursor-pointer">
                <input
                  type="checkbox"
                  checked={filter.onlyDevArtifacts}
                  onChange={(e) =>
                    setFilter((f) => ({ ...f, onlyDevArtifacts: e.target.checked }))
                  }
                />
                <span>Dev Artifacts Only (node_modules, target, build, vhdx)</span>
              </label>

              <label className="inline-flex items-center gap-1.5 cursor-pointer">
                <input
                  type="checkbox"
                  checked={filter.onlyLongPaths}
                  onChange={(e) => setFilter((f) => ({ ...f, onlyLongPaths: e.target.checked }))}
                />
                <span>Windows MAX_PATH &gt; 260 Blockers</span>
              </label>

              <button
                type="button"
                onClick={() => {
                  setFilter({
                    query: '*.cpp',
                    mode: 'glob',
                    extensions: [],
                    category: 'All',
                    minSizeBytes: 0,
                    maxSizeBytes: null,
                    onlyDevArtifacts: false,
                    onlyLongPaths: false,
                    includeDirectories: true,
                  });
                  setMinSizeMB('');
                }}
                className="text-blue-600 dark:text-blue-400 hover:underline font-mono text-[11.5px]"
              >
                Preset: *.cpp
              </button>
            </div>

            {searchRes.regexError && (
              <div className="flex items-center gap-2 text-[12px] text-red-600 dark:text-red-400">
                <AlertCircle className="w-4 h-4 shrink-0" />
                <span>Invalid regex: {searchRes.regexError}</span>
              </div>
            )}
          </div>

          <div className="flex-1 bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg overflow-auto">
            <table className="w-full text-left border-collapse">
              <thead className="sticky top-0 bg-slate-50 dark:bg-[#0E131B] border-b border-slate-200 dark:border-[#1E2634] text-[11px] font-semibold text-slate-500 dark:text-slate-400">
                <tr>
                  <th className="py-2.5 px-4">Name</th>
                  <th className="py-2.5 px-3">Path</th>
                  <th className="py-2.5 px-3">Category</th>
                  <th className="py-2.5 px-3 text-right">Size</th>
                  <th className="py-2.5 px-4 text-right">Action</th>
                </tr>
              </thead>
              <tbody className="divide-y divide-slate-100 dark:divide-[#192130] text-[12.5px]">
                {searchRes.items.length === 0 ? (
                  <tr>
                    <td colSpan={5} className="py-12 text-center text-slate-500">
                      No matching files or folders. Adjust query or filters above.
                    </td>
                  </tr>
                ) : (
                  searchRes.items.slice(0, 80).map((item) => {
                    const targetDir = item.node.isDir
                      ? item.node.path
                      : item.node.path.slice(0, item.node.path.lastIndexOf('\\')) || `${item.driveLetter}\\`;
                    return (
                      <tr key={item.node.id} className="hover:bg-slate-50 dark:hover:bg-white/[0.025]">
                        <td className="py-2 px-4 font-mono font-medium text-slate-900 dark:text-slate-100 whitespace-nowrap">
                          {item.node.name}
                        </td>
                        <td className="py-2 px-3 font-mono text-[11.5px] text-slate-500 dark:text-slate-400 max-w-md truncate">
                          {item.node.path}
                        </td>
                        <td className="py-2 px-3 text-slate-600 dark:text-slate-300 whitespace-nowrap">
                          {item.node.isDir ? 'Directory' : item.node.category}
                        </td>
                        <td className="py-2 px-3 text-right font-mono tabular-nums font-semibold text-slate-900 dark:text-slate-100 whitespace-nowrap">
                          {formatBytes(item.node.totalSize ?? item.node.size)}
                        </td>
                        <td className="py-2 px-4 text-right whitespace-nowrap">
                          <button
                            type="button"
                            onClick={() => onRevealInExplorer(item.driveLetter, targetDir)}
                            className="inline-flex items-center gap-1 text-[12px] text-blue-600 dark:text-blue-400 hover:underline"
                          >
                            <span>Open</span>
                            <ExternalLink className="w-3 h-3" />
                          </button>
                        </td>
                      </tr>
                    );
                  })
                )}
              </tbody>
            </table>
          </div>
        </div>
      )}

      {/* 2. Rule-Based File Organizer (Dry-Run + Live Apply) */}
      {subTab === 'organizer' && (
        <div className="flex-1 flex flex-col gap-3 min-h-0">
          <div className="p-4 bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg space-y-3">
            <div className="grid grid-cols-1 md:grid-cols-3 gap-3">
              <label className="block space-y-1">
                <span className="text-[11.5px] font-medium text-slate-500 dark:text-slate-400">
                  Target Directory ({activeDrive.letter})
                </span>
                <select
                  value={selectedOrgFolder.path}
                  onChange={(e) => {
                    setOrgFolderPath(e.target.value);
                    setOrgFeedback(null);
                  }}
                  className="w-full px-3 py-2 rounded-md text-[12.5px] font-mono bg-slate-50 dark:bg-[#0D121A] border border-slate-200 dark:border-[#263246]"
                >
                  {allDirsOnActive.map((d) => (
                    <option key={d.id} value={d.path}>
                      {d.path}
                    </option>
                  ))}
                </select>
              </label>

              <label className="block space-y-1">
                <span className="text-[11.5px] font-medium text-slate-500 dark:text-slate-400">
                  Classification Rule
                </span>
                <select
                  value={orgRule}
                  onChange={(e) => setOrgRule(e.target.value as OrganizerRule)}
                  className="w-full px-3 py-2 rounded-md text-[12.5px] bg-slate-50 dark:bg-[#0D121A] border border-slate-200 dark:border-[#263246]"
                >
                  <option value="ByExtensionCategory">By File Category (Code, Archives, Media...)</option>
                  <option value="ByYearMonth">By Modified Year-Month (YYYY-MM)</option>
                  <option value="BySizeTier">By Size Tier (Tiny .. Huge)</option>
                  <option value="ByFirstLetter">By First Letter (A-Z)</option>
                  <option value="ByCustomGlob">By Custom Glob Pattern</option>
                </select>
              </label>

              <label className="block space-y-1">
                <span className="text-[11.5px] font-medium text-slate-500 dark:text-slate-400">
                  Conflict Policy
                </span>
                <select
                  value={conflictMode}
                  onChange={(e) => setConflictMode(e.target.value as ConflictResolution)}
                  className="w-full px-3 py-2 rounded-md text-[12.5px] bg-slate-50 dark:bg-[#0D121A] border border-slate-200 dark:border-[#263246]"
                >
                  <option value="AutoRename">Auto-Rename (safe for extensionless files)</option>
                  <option value="Skip">Skip Existing</option>
                  <option value="Overwrite">Overwrite Target</option>
                </select>
              </label>
            </div>

            {orgRule === 'ByCustomGlob' && (
              <div className="flex flex-wrap items-center gap-3 pt-1">
                <input
                  type="text"
                  value={customGlob}
                  onChange={(e) => setCustomGlob(e.target.value)}
                  placeholder="Glob pattern (e.g. *.log)"
                  className="px-3 py-1.5 rounded-md text-[12.5px] font-mono bg-slate-50 dark:bg-[#0D121A] border border-slate-200 dark:border-[#263246]"
                />
                <input
                  type="text"
                  value={customFolder}
                  onChange={(e) => setCustomFolder(e.target.value)}
                  placeholder="Destination folder name"
                  className="px-3 py-1.5 rounded-md text-[12.5px] font-mono bg-slate-50 dark:bg-[#0D121A] border border-slate-200 dark:border-[#263246]"
                />
              </div>
            )}

            <div className="flex flex-wrap items-center justify-between gap-3 pt-2 border-t border-slate-200 dark:border-[#1E2634]">
              <div className="text-[12.5px] text-slate-600 dark:text-slate-300">
                Dry-run preview: <strong className="font-mono">{orgPreview.length}</strong> file move(s) planned.
                {orgFeedback && (
                  <span className="ml-3 text-emerald-600 dark:text-emerald-400 font-medium">
                    {orgFeedback}
                  </span>
                )}
              </div>

              <button
                type="button"
                disabled={orgPreview.length === 0}
                onClick={() => {
                  const res = onApplyOrganize(
                    activeDrive.letter,
                    selectedOrgFolder.path,
                    orgRule,
                    conflictMode,
                    customGlob,
                    customFolder
                  );
                  setOrgFeedback(
                    `Organized ${res.movedCount} file(s)${res.skippedCount > 0 ? `, skipped ${res.skippedCount}` : ''}.`
                  );
                }}
                className="inline-flex items-center gap-1.5 px-4 py-2 rounded-md text-[12.5px] font-medium bg-blue-600 hover:bg-blue-500 text-white disabled:opacity-40 whitespace-nowrap"
              >
                <FolderSync className="w-4 h-4" />
                <span>Apply Organize Plan</span>
              </button>
            </div>
          </div>

          <div className="flex-1 bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg overflow-auto">
            {orgPreview.length === 0 ? (
              <div className="py-12 text-center text-[13px] text-slate-500">
                No direct files to organize in {selectedOrgFolder.path}. Select a folder with loose files (e.g., D:\Downloads_Unsorted).
              </div>
            ) : (
              <div className="divide-y divide-slate-100 dark:divide-[#192130]">
                {orgPreview.map((act) => (
                  <div
                    key={act.id}
                    className="flex flex-wrap items-center justify-between gap-2 px-4 py-2.5 text-[12px] font-mono"
                  >
                    <div className="flex items-center gap-2 min-w-0">
                      <span className="text-slate-700 dark:text-slate-300 truncate">{act.sourceName}</span>
                      <ArrowRight className="w-3.5 h-3.5 text-slate-400 shrink-0" />
                      <span className="text-blue-600 dark:text-blue-400 truncate">
                        {act.targetSubfolder}\{act.resolvedName}
                      </span>
                    </div>
                    <span className="tabular-nums text-slate-500 dark:text-slate-400 shrink-0">
                      {formatBytes(act.sizeBytes)}
                    </span>
                  </div>
                ))}
              </div>
            )}
          </div>
        </div>
      )}

      {/* 3. Project Templates Scaffolder */}
      {subTab === 'templates' && (
        <div className="flex-1 grid grid-cols-1 lg:grid-cols-12 gap-4 min-h-0">
          <div className="lg:col-span-5 space-y-2.5 overflow-y-auto">
            {BUILTIN_TEMPLATES.map((tpl) => {
              const selected = tpl.id === selectedTemplate.id;
              return (
                <button
                  key={tpl.id}
                  type="button"
                  onClick={() => {
                    setSelectedTemplateId(tpl.id);
                    setTemplateFeedback(null);
                  }}
                  className={`w-full text-left p-4 rounded-lg border transition-colors ${
                    selected
                      ? 'bg-blue-50/60 dark:bg-blue-950/25 border-blue-500/50'
                      : 'bg-white dark:bg-[#11161F] border-slate-200 dark:border-[#1F2837] hover:border-slate-300 dark:hover:border-[#2F3C52]'
                  }`}
                >
                  <div className="font-semibold text-[13.5px] text-slate-900 dark:text-slate-100">
                    {tpl.name}
                  </div>
                  <div className="mt-0.5 text-[11.5px] font-mono text-slate-500 dark:text-slate-400">
                    {tpl.stack}
                  </div>
                  <p className="mt-1.5 text-[12px] text-slate-600 dark:text-slate-400">
                    {tpl.description}
                  </p>
                </button>
              );
            })}
          </div>

          <div className="lg:col-span-7 bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg p-5 flex flex-col gap-4">
            <div className="grid grid-cols-1 sm:grid-cols-2 gap-3">
              <label className="block space-y-1">
                <span className="text-[11.5px] font-medium text-slate-500 dark:text-slate-400">
                  Project Name
                </span>
                <input
                  type="text"
                  value={projectName}
                  onChange={(e) => {
                    setProjectName(e.target.value);
                    setTemplateFeedback(null);
                  }}
                  className="w-full px-3 py-2 rounded-md text-[13px] font-mono bg-slate-50 dark:bg-[#0D121A] border border-slate-200 dark:border-[#263246]"
                />
              </label>

              <label className="block space-y-1">
                <span className="text-[11.5px] font-medium text-slate-500 dark:text-slate-400">
                  Destination Folder ({activeDrive.letter})
                </span>
                <select
                  value={templateDestPath}
                  onChange={(e) => setTemplateDestPath(e.target.value)}
                  className="w-full px-3 py-2 rounded-md text-[12.5px] font-mono bg-slate-50 dark:bg-[#0D121A] border border-slate-200 dark:border-[#263246]"
                >
                  {allDirsOnActive.map((d) => (
                    <option key={d.id} value={d.path}>
                      {d.path}
                    </option>
                  ))}
                </select>
              </label>
            </div>

            {!projectValidation.valid && (
              <div className="flex items-center gap-2 text-[12px] text-red-600 dark:text-red-400">
                <AlertCircle className="w-4 h-4 shrink-0" />
                <span>{projectValidation.error}</span>
              </div>
            )}

            <div className="flex-1 flex flex-col min-h-0">
              <div className="text-[11.5px] font-medium text-slate-500 dark:text-slate-400 mb-1.5">
                Scaffold Structure Preview
              </div>
              <pre className="flex-1 overflow-auto p-3.5 rounded-md bg-slate-50 dark:bg-[#0B0E13] border border-slate-200 dark:border-[#1E2634] font-mono text-[12px] text-slate-700 dark:text-slate-300">
                {templatePreviewLines.length > 0
                  ? templatePreviewLines.join('\n')
                  : 'Enter a valid Windows-safe project name to preview structure.'}
              </pre>
            </div>

            <div className="flex items-center justify-between gap-3 pt-2 border-t border-slate-200 dark:border-[#1E2634]">
              {templateFeedback ? (
                <div className="flex items-center gap-2 text-[12.5px] text-emerald-600 dark:text-emerald-400">
                  <CheckCircle2 className="w-4 h-4 shrink-0" />
                  <span>{templateFeedback}</span>
                </div>
              ) : (
                <span className="text-[12px] text-slate-500">
                  Creates {selectedTemplate.entries.length} pre-populated entries atomically.
                </span>
              )}

              <button
                type="button"
                disabled={!projectValidation.valid}
                onClick={() => {
                  onScaffoldTemplate(
                    activeDrive.letter,
                    templateDestPath,
                    selectedTemplate.id,
                    projectName.trim()
                  );
                  setTemplateFeedback(`Scaffolded ${projectName.trim()} into ${templateDestPath}`);
                }}
                className="inline-flex items-center gap-1.5 px-4 py-2 rounded-md text-[12.5px] font-medium bg-blue-600 hover:bg-blue-500 text-white disabled:opacity-40 whitespace-nowrap"
              >
                <FolderPlus className="w-4 h-4" />
                <span>Create Project</span>
              </button>
            </div>
          </div>
        </div>
      )}
    </div>
  );
};
