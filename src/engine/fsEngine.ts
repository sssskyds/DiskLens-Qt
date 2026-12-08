import type {
  CategoryBreakdown,
  ConflictResolution,
  DuplicateGroup,
  FileCategory,
  FolderUsageEntry,
  FSNode,
  OrganizeAction,
  OrganizerRule,
  ProjectTemplate,
  SearchFilter,
  SearchResultItem,
  TreemapRect,
  VolumeDrive,
} from '../types/filesystem';

const KB = 1024;
const MB = KB * 1024;
const GB = MB * 1024;
const TB = GB * 1024;

export interface FormattedSizeResult {
  formatted: string;
  value: number;
  unit: 'B' | 'KB' | 'MB' | 'GB' | 'TB';
}

/**
 * Formats byte counts cleanly into the natural magnitude unit:
 * B (< 1 KB), KB (1 KB .. < 1 MB), MB (1 MB .. < 1 GB), GB (1 GB .. < 1 TB), TB (>= 1 TB).
 */
export function formatSmartBytes(bytes: number): FormattedSizeResult {
  const safe = Number.isFinite(bytes) && bytes > 0 ? bytes : 0;
  if (safe < KB) {
    return { formatted: `${Math.round(safe)} B`, value: Math.round(safe), unit: 'B' };
  }
  if (safe < MB) {
    const val = safe / KB;
    const digits = val >= 100 ? 0 : 1;
    return { formatted: `${val.toFixed(digits)} KB`, value: val, unit: 'KB' };
  }
  if (safe < GB) {
    const val = safe / MB;
    const digits = val >= 100 ? 1 : 2;
    return { formatted: `${val.toFixed(digits)} MB`, value: val, unit: 'MB' };
  }
  if (safe < TB) {
    const val = safe / GB;
    const digits = val >= 100 ? 1 : 2;
    return { formatted: `${val.toFixed(digits)} GB`, value: val, unit: 'GB' };
  }
  const val = safe / TB;
  return { formatted: `${val.toFixed(2)} TB`, value: val, unit: 'TB' };
}

export function formatBytes(bytes: number): string {
  return formatSmartBytes(bytes).formatted;
}

export const CATEGORY_COLORS: Record<FileCategory, string> = {
  Code: '#3B82F6',
  'Build Artifacts': '#F59E0B',
  'Containers & VMs': '#8B5CF6',
  Media: '#EC4899',
  Archives: '#14B8A6',
  Documents: '#10B981',
  'Databases & Logs': '#F97316',
  'System & Binaries': '#64748B',
  Other: '#475569',
};

export function classifyExtension(extRaw: string, nameRaw = ''): FileCategory {
  const ext = extRaw.toLowerCase().replace(/^\./, '');
  const name = nameRaw.toLowerCase();

  if (
    ['ts', 'tsx', 'js', 'jsx', 'cpp', 'cc', 'c', 'h', 'hpp', 'rs', 'go', 'py', 'java', 'cs', 'swift', 'kt', 'rb', 'php', 'json', 'yaml', 'yml', 'toml', 'xml', 'html', 'css', 'scss', 'sql', 'sh', 'ps1', 'cmake', 'qss'].includes(ext) ||
    name === 'makefile' ||
    name === 'dockerfile' ||
    name === 'cmakelists.txt'
  ) {
    return 'Code';
  }
  if (['o', 'obj', 'pdb', 'ilk', 'pch', 'lib', 'a', 'rlib', 'rmeta', 'd', 'map', 'wasm', 'pyc', 'class'].includes(ext)) {
    return 'Build Artifacts';
  }
  if (['vhdx', 'vmdk', 'vdi', 'qcow2', 'iso', 'img', 'ova', 'wsl'].includes(ext)) {
    return 'Containers & VMs';
  }
  if (['mp4', 'mkv', 'mov', 'avi', 'webm', 'png', 'jpg', 'jpeg', 'webp', 'svg', 'psd', 'wav', 'flac', 'mp3'].includes(ext)) {
    return 'Media';
  }
  if (['zip', '7z', 'tar', 'gz', 'zst', 'xz', 'rar', 'tgz', 'bz2'].includes(ext)) {
    return 'Archives';
  }
  if (['md', 'pdf', 'docx', 'xlsx', 'pptx', 'txt', 'csv', 'rtf'].includes(ext)) {
    return 'Documents';
  }
  if (['db', 'sqlite', 'sqlite3', 'parquet', 'log', 'jsonl', 'wal', 'dump', 'bak'].includes(ext)) {
    return 'Databases & Logs';
  }
  if (['exe', 'dll', 'sys', 'msi', 'so', 'dylib', 'bin', 'dat', 'pak', 'nupkg'].includes(ext)) {
    return 'System & Binaries';
  }
  return 'Other';
}

/**
 * Recursively computes totalSize, fileCount, and folderCount for every directory node.
 * Returns a fresh cloned tree so state updates stay pure and immutable.
 */
export function computeTreeMetrics(node: FSNode): FSNode {
  if (!node.isDir) {
    return {
      ...node,
      totalSize: node.size,
      fileCount: 1,
      folderCount: 0,
    };
  }

  const children = (node.children ?? []).map(computeTreeMetrics);
  let totalSize = 0;
  let fileCount = 0;
  let folderCount = 0;

  for (const child of children) {
    totalSize += child.totalSize ?? child.size;
    if (child.isDir) {
      folderCount += 1 + (child.folderCount ?? 0);
      fileCount += child.fileCount ?? 0;
    } else {
      fileCount += 1;
    }
  }

  return {
    ...node,
    size: totalSize,
    totalSize,
    fileCount,
    folderCount,
    children,
  };
}

export function findNodeByPath(root: FSNode, targetPath: string): FSNode | null {
  const normTarget = normalizePath(targetPath);
  const normRoot = normalizePath(root.path);
  if (normRoot === normTarget) return root;
  if (!root.children) return null;

  for (const child of root.children) {
    const found = findNodeByPath(child, targetPath);
    if (found) return found;
  }
  return null;
}

export function normalizePath(p: string): string {
  return p.replace(/\//g, '\\').replace(/\\+$/, '') || '\\';
}

export function getBreadcrumbs(pathStr: string): Array<{ label: string; path: string }> {
  const normalized = normalizePath(pathStr);
  const parts = normalized.split('\\').filter(Boolean);
  const crumbs: Array<{ label: string; path: string }> = [];
  let acc = '';
  for (let i = 0; i < parts.length; i++) {
    acc = i === 0 ? `${parts[0]}\\` : `${acc.replace(/\\$/, '')}\\${parts[i]}`;
    crumbs.push({
      label: i === 0 ? `${parts[0]}\\` : parts[i],
      path: acc,
    });
  }
  return crumbs;
}

export type SortKey = 'name' | 'size' | 'modified' | 'type';

/**
 * Computes storage usage bars and smart-scaled units for every entry in a navigated directory.
 */
export function computeFolderUsage(
  folder: FSNode,
  sortKey: SortKey = 'size',
  sortAsc = false,
  filterText = ''
): FolderUsageEntry[] {
  const children = folder.children ?? [];
  const query = filterText.trim().toLowerCase();
  const filtered = query
    ? children.filter(
        (c) =>
          c.name.toLowerCase().includes(query) ||
          c.extension.toLowerCase().includes(query) ||
          c.category.toLowerCase().includes(query)
      )
    : children;

  const parentTotal = Math.max(
    1,
    children.reduce((acc, c) => acc + (c.totalSize ?? c.size), 0)
  );

  const maxSiblingBytes = Math.max(
    1,
    ...filtered.map((c) => c.totalSize ?? c.size)
  );

  const entries: FolderUsageEntry[] = filtered.map((node) => {
    const bytes = node.totalSize ?? node.size;
    const smart = formatSmartBytes(bytes);
    const shareOfParentPct = (bytes / parentTotal) * 100;
    const barWidthPct = bytes > 0 ? Math.max(2, (bytes / maxSiblingBytes) * 100) : 0;
    return {
      node,
      bytes,
      formattedSize: smart.formatted,
      unit: smart.unit,
      shareOfParentPct,
      barWidthPct,
      nestedFiles: node.isDir ? node.fileCount ?? 0 : 1,
      nestedFolders: node.isDir ? node.folderCount ?? 0 : 0,
    };
  });

  entries.sort((a, b) => {
    // When sorting by name/type, keep folders above files unless sorting by size (storage analysis mode puts heaviest first!)
    if (sortKey !== 'size' && a.node.isDir !== b.node.isDir) {
      return a.node.isDir ? -1 : 1;
    }

    let cmp = 0;
    if (sortKey === 'size') {
      cmp = a.bytes - b.bytes;
    } else if (sortKey === 'name') {
      cmp = a.node.name.localeCompare(b.node.name, undefined, { numeric: true, sensitivity: 'base' });
    } else if (sortKey === 'modified') {
      cmp = new Date(a.node.modified).getTime() - new Date(b.node.modified).getTime();
    } else {
      const aType = a.node.isDir ? 'Folder' : a.node.extension || 'File';
      const bType = b.node.isDir ? 'Folder' : b.node.extension || 'File';
      cmp = aType.localeCompare(bType);
    }

    return sortAsc ? cmp : -cmp;
  });

  return entries;
}

export function flattenTree(node: FSNode, includeDirs = true): FSNode[] {
  const result: FSNode[] = [];
  function walk(curr: FSNode) {
    if (includeDirs || !curr.isDir) {
      result.push(curr);
    }
    if (curr.children) {
      for (const c of curr.children) {
        walk(c);
      }
    }
  }
  walk(node);
  return result;
}

function globToRegex(pattern: string): RegExp {
  const escaped = pattern
    .replace(/[.+^${}()|[\]\\]/g, '\\$&')
    .replace(/\*/g, '.*')
    .replace(/\?/g, '.');
  return new RegExp(`^${escaped}$`, 'i');
}

export interface SearchExecutionResult {
  items: SearchResultItem[];
  regexError: string | null;
  scannedNodes: number;
  elapsedMs: number;
}

/**
 * MFT-style flat index search with substring, glob, and safe regex support.
 */
export function searchFileSystem(
  drives: VolumeDrive[],
  selectedDriveLetter: string | 'ALL',
  filter: SearchFilter
): SearchExecutionResult {
  const t0 = performance.now();
  let regex: RegExp | null = null;
  let regexError: string | null = null;

  const trimmed = filter.query.trim();
  if (trimmed && filter.mode === 'regex') {
    try {
      regex = new RegExp(trimmed, 'i');
    } catch (err) {
      regexError = err instanceof Error ? err.message : 'Invalid regular expression';
      return { items: [], regexError, scannedNodes: 0, elapsedMs: performance.now() - t0 };
    }
  } else if (trimmed && filter.mode === 'glob') {
    regex = globToRegex(trimmed);
  }

  const extSet = new Set(filter.extensions.map((e) => e.toLowerCase().replace(/^\./, '')).filter(Boolean));
  const targetDrives =
    selectedDriveLetter === 'ALL'
      ? drives
      : drives.filter((d) => d.letter === selectedDriveLetter);

  const items: SearchResultItem[] = [];
  let scannedNodes = 0;
  const lowerQuery = trimmed.toLowerCase();

  for (const drive of targetDrives) {
    const allNodes = flattenTree(drive.root, true);
    for (const node of allNodes) {
      scannedNodes++;
      if (!filter.includeDirectories && node.isDir) continue;
      if (filter.onlyDevArtifacts && !node.artifactKind) continue;
      if (filter.onlyLongPaths && !node.longPath && node.path.length <= 260) continue;

      const nodeBytes = node.totalSize ?? node.size;
      if (nodeBytes < filter.minSizeBytes) continue;
      if (filter.maxSizeBytes !== null && nodeBytes > filter.maxSizeBytes) continue;

      if (filter.category !== 'All' && node.category !== filter.category) continue;
      if (extSet.size > 0 && !extSet.has(node.extension.toLowerCase())) continue;

      let matchedField: 'name' | 'path' | 'extension' = 'name';
      if (trimmed) {
        if (regex) {
          const hitName = regex.test(node.name);
          const hitPath = !hitName && regex.test(node.path);
          if (!hitName && !hitPath) continue;
          matchedField = hitName ? 'name' : 'path';
        } else {
          const hitName = node.name.toLowerCase().includes(lowerQuery);
          const hitPath = !hitName && node.path.toLowerCase().includes(lowerQuery);
          if (!hitName && !hitPath) continue;
          matchedField = hitName ? 'name' : 'path';
        }
      }

      items.push({ node, driveLetter: drive.letter, matchedField });
    }
  }

  items.sort((a, b) => (b.node.totalSize ?? b.node.size) - (a.node.totalSize ?? a.node.size));

  return {
    items,
    regexError,
    scannedNodes,
    elapsedMs: Math.max(0.2, Number((performance.now() - t0).toFixed(2))),
  };
}

/**
 * Exact two-stage duplicate finder: groups by exact byte size first, then SHA-256 hash.
 * Zero false positives (same size with different SHA-256 will never be grouped).
 */
export function findDuplicates(drives: VolumeDrive[], selectedDriveLetter: string | 'ALL'): DuplicateGroup[] {
  const targetDrives =
    selectedDriveLetter === 'ALL'
      ? drives
      : drives.filter((d) => d.letter === selectedDriveLetter);

  const bySize = new Map<number, Array<{ node: FSNode; driveLetter: string }>>();
  for (const drive of targetDrives) {
    const files = flattenTree(drive.root, false);
    for (const file of files) {
      if (file.size <= 0 || !file.sha256) continue;
      const arr = bySize.get(file.size) ?? [];
      arr.push({ node: file, driveLetter: drive.letter });
      bySize.set(file.size, arr);
    }
  }

  const groups: DuplicateGroup[] = [];
  for (const [sizeBytes, candidates] of bySize.entries()) {
    if (candidates.length < 2) continue;
    const byHash = new Map<string, Array<{ node: FSNode; driveLetter: string }>>();
    for (const item of candidates) {
      const hash = item.node.sha256!;
      const arr = byHash.get(hash) ?? [];
      arr.push(item);
      byHash.set(hash, arr);
    }
    for (const [sha256, matching] of byHash.entries()) {
      if (matching.length >= 2) {
        groups.push({
          sha256,
          sizeBytes,
          reclaimableBytes: sizeBytes * (matching.length - 1),
          files: matching,
        });
      }
    }
  }

  groups.sort((a, b) => b.reclaimableBytes - a.reclaimableBytes);
  return groups;
}

export function analyzeFileTypes(root: FSNode): CategoryBreakdown[] {
  const files = flattenTree(root, false);
  const totalBytes = Math.max(
    1,
    files.reduce((acc, f) => acc + f.size, 0)
  );

  const catMap = new Map<
    FileCategory,
    { bytes: number; count: number; exts: Map<string, { bytes: number; count: number }> }
  >();

  for (const f of files) {
    const entry = catMap.get(f.category) ?? { bytes: 0, count: 0, exts: new Map() };
    entry.bytes += f.size;
    entry.count += 1;
    const extKey = f.extension ? `.${f.extension.toLowerCase()}` : '(no ext)';
    const extStat = entry.exts.get(extKey) ?? { bytes: 0, count: 0 };
    extStat.bytes += f.size;
    extStat.count += 1;
    entry.exts.set(extKey, extStat);
    catMap.set(f.category, entry);
  }

  const result: CategoryBreakdown[] = [];
  for (const [category, data] of catMap.entries()) {
    const extensions = Array.from(data.exts.entries())
      .map(([ext, st]) => ({ ext, bytes: st.bytes, count: st.count }))
      .sort((a, b) => b.bytes - a.bytes);

    result.push({
      category,
      totalBytes: data.bytes,
      fileCount: data.count,
      percentage: (data.bytes / totalBytes) * 100,
      color: CATEGORY_COLORS[category] ?? '#64748B',
      extensions,
    });
  }

  result.sort((a, b) => b.totalBytes - a.totalBytes);
  return result;
}

export function getTopLargeFiles(root: FSNode, limit = 50): FSNode[] {
  const files = flattenTree(root, false);
  return files.sort((a, b) => b.size - a.size).slice(0, limit);
}

/**
 * Slice-and-dice squarified treemap layout normalized to [0..100] x [0..100] percentage space.
 */
export function buildTreemapLayout(folder: FSNode, maxItems = 24): TreemapRect[] {
  const children = (folder.children ?? [])
    .filter((c) => (c.totalSize ?? c.size) > 0)
    .sort((a, b) => (b.totalSize ?? b.size) - (a.totalSize ?? a.size))
    .slice(0, maxItems);

  const total = children.reduce((acc, c) => acc + (c.totalSize ?? c.size), 0);
  if (total <= 0 || children.length === 0) return [];

  const rects: TreemapRect[] = [];
  let x = 0;
  let y = 0;
  let w = 100;
  let h = 100;
  let remaining = total;

  const dirPalette = [
    '#2563EB', // Cobalt
    '#0F766E', // Deep Teal
    '#4F46E5', // Indigo
    '#B45309', // Warm Amber
    '#0369A1', // Steel Blue
    '#6D28D9', // Slate Violet
    '#047857', // Emerald
  ];

  // Recursive binary partition for well-proportioned rectangles
  function partition(items: FSNode[], rx: number, ry: number, rw: number, rh: number, idxOffset = 0) {
    if (items.length === 0) return;
    if (items.length === 1) {
      const node = items[0];
      const sz = node.totalSize ?? node.size;
      const color = node.isDir
        ? node.artifactKind
          ? '#D97706'
          : dirPalette[idxOffset % dirPalette.length]
        : CATEGORY_COLORS[node.category] ?? '#475569';
      rects.push({
        node,
        x: rx,
        y: ry,
        width: rw,
        height: rh,
        sharePct: (sz / total) * 100,
        color,
      });
      return;
    }

    const sum = items.reduce((acc, n) => acc + (n.totalSize ?? n.size), 0);
    let halfSum = 0;
    let splitIdx = 1;
    for (let i = 0; i < items.length - 1; i++) {
      halfSum += items[i].totalSize ?? items[i].size;
      splitIdx = i + 1;
      if (halfSum >= sum * 0.45) break;
    }

    const first = items.slice(0, splitIdx);
    const second = items.slice(splitIdx);
    const firstSum = first.reduce((acc, n) => acc + (n.totalSize ?? n.size), 0);
    const ratio = sum > 0 ? firstSum / sum : 0.5;

    if (rw >= rh) {
      const w1 = rw * ratio;
      partition(first, rx, ry, w1, rh, idxOffset);
      partition(second, rx + w1, ry, rw - w1, rh, idxOffset + splitIdx);
    } else {
      const h1 = rh * ratio;
      partition(first, rx, ry, rw, h1, idxOffset);
      partition(second, rx, ry + h1, rw, rh - h1, idxOffset + splitIdx);
    }
  }

  void x;
  void y;
  void w;
  void h;
  void remaining;
  partition(children, 0, 0, 100, 100);
  return rects;
}

/**
 * Organizer rule engine with dry-run preview and safe extensionless conflict auto-renaming.
 */
export function resolveConflictFilename(
  fileName: string,
  existingNamesLower: Set<string>,
  mode: ConflictResolution
): { resolvedName: string; hasConflict: boolean } {
  const hasConflict = existingNamesLower.has(fileName.toLowerCase());
  if (!hasConflict || mode === 'Overwrite' || mode === 'Skip') {
    return { resolvedName: fileName, hasConflict };
  }

  const lastDot = fileName.lastIndexOf('.');
  const hasExt = lastDot > 0;
  const stem = hasExt ? fileName.slice(0, lastDot) : fileName;
  const ext = hasExt ? fileName.slice(lastDot) : '';

  let counter = 1;
  while (counter < 1000) {
    const candidate = `${stem} (${counter})${ext}`;
    if (!existingNamesLower.has(candidate.toLowerCase())) {
      return { resolvedName: candidate, hasConflict: true };
    }
    counter++;
  }
  return { resolvedName: `${stem}_copy${ext}`, hasConflict: true };
}

function classifySizeTier(bytes: number): string {
  if (bytes < 100 * KB) return '01_Tiny (<100KB)';
  if (bytes < 5 * MB) return '02_Small (100KB-5MB)';
  if (bytes < 100 * MB) return '03_Medium (5MB-100MB)';
  if (bytes < GB) return '04_Large (100MB-1GB)';
  return '05_Huge (>1GB)';
}

export function previewOrganize(
  folder: FSNode,
  rule: OrganizerRule,
  conflictMode: ConflictResolution,
  customGlob = '*.log',
  customFolder = 'Logs'
): OrganizeAction[] {
  const files = (folder.children ?? []).filter((c) => !c.isDir);
  const actions: OrganizeAction[] = [];
  const plannedNamesByDest = new Map<string, Set<string>>();

  // Seed existing filenames inside target subfolders
  for (const sub of folder.children ?? []) {
    if (sub.isDir) {
      plannedNamesByDest.set(
        sub.name.toLowerCase(),
        new Set((sub.children ?? []).map((c) => c.name.toLowerCase()))
      );
    }
  }

  const globRx = rule === 'ByCustomGlob' && customGlob.trim() ? globToRegex(customGlob.trim()) : null;

  for (const file of files) {
    let targetSubfolder = '';
    if (rule === 'ByExtensionCategory') {
      targetSubfolder = file.category.replace(/\s*&\s*/g, '_').replace(/\s+/g, '_');
    } else if (rule === 'ByYearMonth') {
      const d = new Date(file.modified);
      const ym = `${d.getUTCFullYear()}-${String(d.getUTCMonth() + 1).padStart(2, '0')}`;
      targetSubfolder = ym;
    } else if (rule === 'BySizeTier') {
      targetSubfolder = classifySizeTier(file.size);
    } else if (rule === 'ByFirstLetter') {
      const first = file.name.charAt(0).toUpperCase();
      targetSubfolder = /[A-Z]/.test(first) ? first : '#';
    } else if (rule === 'ByCustomGlob') {
      if (!globRx || !globRx.test(file.name)) continue;
      targetSubfolder = customFolder.trim().replace(/[<>:"/\\|?*]/g, '_') || 'Matched';
    }

    const bucketKey = targetSubfolder.toLowerCase();
    const existingSet = plannedNamesByDest.get(bucketKey) ?? new Set<string>();
    const { resolvedName, hasConflict } = resolveConflictFilename(file.name, existingSet, conflictMode);
    existingSet.add(resolvedName.toLowerCase());
    plannedNamesByDest.set(bucketKey, existingSet);

    const base = normalizePath(folder.path);
    actions.push({
      id: `org_${file.id}`,
      sourcePath: file.path,
      sourceName: file.name,
      targetSubfolder,
      destinationPath: `${base}\\${targetSubfolder}\\${resolvedName}`,
      ruleApplied: rule,
      sizeBytes: file.size,
      hasConflict,
      resolvedName,
    });
  }

  return actions;
}

/**
 * Validates Windows-safe project names (rejects traversal, reserved names, invalid chars).
 */
export function validateProjectName(name: string): { valid: boolean; error: string | null } {
  const trimmed = name.trim();
  if (!trimmed) return { valid: false, error: 'Project name is required.' };
  if (trimmed.includes('..') || /[<>:"/\\|?*]/.test(trimmed)) {
    return { valid: false, error: 'Project name contains invalid path characters (<>:"/\\|?* or ..).' };
  }
  const reserved = /^(con|prn|aux|nul|com[1-9]|lpt[1-9])$/i;
  if (reserved.test(trimmed)) {
    return { valid: false, error: `"${trimmed}" is a reserved Windows device name.` };
  }
  return { valid: true, error: null };
}

export const BUILTIN_TEMPLATES: ProjectTemplate[] = [
  {
    id: 'cpp-win32-cmake',
    name: 'Win32 C++20 High-Perf CLI / Engine',
    stack: 'C++20 · CMake · Win32 IOCP',
    description: 'Low-latency native Windows project with CMake presets, Win32 NT API headers, and unit tests.',
    entries: [
      { relativePath: 'CMakeLists.txt', isDir: false, content: 'cmake_minimum_required(VERSION 3.25)\nproject({name} LANGUAGES CXX)\nset(CMAKE_CXX_STANDARD 20)\n' },
      { relativePath: 'src', isDir: true },
      { relativePath: 'src/main.cpp', isDir: false, content: '#include <iostream>\nint main() { std::cout << "{name} ready\\n"; return 0; }\n' },
      { relativePath: 'src/win32_io.hpp', isDir: false, content: '// Direct NtQueryDirectoryFile & IOCP wrappers for {name}\n' },
      { relativePath: 'tests', isDir: true },
      { relativePath: 'tests/bench_io.cpp', isDir: false, content: '// Microbenchmark harness for {name}\n' },
      { relativePath: 'README.md', isDir: false, content: '# {name}\n\nScaffolded with DiskLens Pro.\n' },
    ],
  },
  {
    id: 'rust-systems-workspace',
    name: 'Rust Systems Workspace',
    stack: 'Rust · Cargo Workspace · Rayon',
    description: 'Multi-crate Cargo workspace configured for SIMD hashing and parallel directory traversal.',
    entries: [
      { relativePath: 'Cargo.toml', isDir: false, content: '[workspace]\nmembers = ["crates/core", "crates/cli"]\nresolver = "2"\n' },
      { relativePath: 'crates/core/src', isDir: true },
      { relativePath: 'crates/core/src/lib.rs', isDir: false, content: 'pub fn engine_name() -> &\'static str { "{name}" }\n' },
      { relativePath: 'crates/cli/src', isDir: true },
      { relativePath: 'crates/cli/src/main.rs', isDir: false, content: 'fn main() { println!("Running {name}"); }\n' },
      { relativePath: '.gitignore', isDir: false, content: '/target\n' },
    ],
  },
  {
    id: 'ts-vite-workbench',
    name: 'TypeScript + Vite Workbench',
    stack: 'TypeScript · React · Tailwind',
    description: 'Strict TypeScript SPA scaffold with modular engine and node:test unit suite.',
    entries: [
      { relativePath: 'package.json', isDir: false, content: '{\n  "name": "{name}",\n  "private": true,\n  "type": "module"\n}\n' },
      { relativePath: 'src/engine', isDir: true },
      { relativePath: 'src/engine/index.ts', isDir: false, content: 'export const APP_ID = "{name}";\n' },
      { relativePath: 'src/components', isDir: true },
      { relativePath: 'README.md', isDir: false, content: '# {name}\n' },
    ],
  },
  {
    id: 'python-fastapi-service',
    name: 'Python FastAPI Microservice',
    stack: 'Python 3.12 · FastAPI · Pytest',
    description: 'Clean backend API layout with typed routers, schemas, and Dockerfile.',
    entries: [
      { relativePath: 'pyproject.toml', isDir: false, content: '[project]\nname = "{name}"\nversion = "0.1.0"\n' },
      { relativePath: 'app', isDir: true },
      { relativePath: 'app/main.py', isDir: false, content: 'from fastapi import FastAPI\napp = FastAPI(title="{name}")\n' },
      { relativePath: 'tests', isDir: true },
      { relativePath: 'tests/test_health.py', isDir: false, content: 'def test_ok():\n    assert True\n' },
    ],
  },
];

export function previewTemplatePaths(template: ProjectTemplate, projectName: string): string[] {
  return template.entries.map((entry) => {
    const cleanRel = entry.relativePath.replace(/\//g, '\\').replace(/\{name\}/g, projectName);
    return `${projectName}\\${cleanRel}${entry.isDir ? '\\' : ''}`;
  });
}

/**
 * Pure tree mutation helpers (delete, rename, create folder, copy node, purge dev artifacts).
 */
export function deleteNodesByIds(root: FSNode, idsToDelete: Set<string>): { tree: FSNode; deletedCount: number; freedBytes: number } {
  let deletedCount = 0;
  let freedBytes = 0;

  function strip(node: FSNode): FSNode {
    if (!node.isDir || !node.children) return node;
    const nextChildren: FSNode[] = [];
    for (const child of node.children) {
      if (idsToDelete.has(child.id)) {
        deletedCount += child.isDir ? 1 + (child.fileCount ?? 0) + (child.folderCount ?? 0) : 1;
        freedBytes += child.totalSize ?? child.size;
      } else {
        nextChildren.push(strip(child));
      }
    }
    return { ...node, children: nextChildren };
  }

  const updated = computeTreeMetrics(strip(root));
  return { tree: updated, deletedCount, freedBytes };
}

export function createFolderInPath(root: FSNode, parentPath: string, folderName: string): FSNode {
  const normParent = normalizePath(parentPath);
  const newPath = `${normParent}\\${folderName}`;

  function insert(node: FSNode): FSNode {
    if (normalizePath(node.path) === normParent && node.isDir) {
      const exists = (node.children ?? []).some((c) => c.name.toLowerCase() === folderName.toLowerCase());
      if (exists) return node;
      const newFolder: FSNode = {
        id: `dir_${Date.now()}_${Math.random().toString(36).slice(2, 7)}`,
        name: folderName,
        path: newPath,
        isDir: true,
        size: 0,
        extension: '',
        category: 'Other',
        modified: new Date().toISOString(),
        children: [],
      };
      return { ...node, children: [...(node.children ?? []), newFolder] };
    }
    if (!node.children) return node;
    return { ...node, children: node.children.map(insert) };
  }

  return computeTreeMetrics(insert(root));
}

export function renameNodeById(root: FSNode, nodeId: string, newName: string): FSNode {
  function rewritePaths(node: FSNode, newPath: string): FSNode {
    const ext = node.isDir ? '' : newName.includes('.') ? newName.split('.').pop() ?? '' : '';
    const updated: FSNode = {
      ...node,
      path: newPath,
      ...(node.id === nodeId
        ? {
            name: newName,
            extension: ext,
            category: node.isDir ? node.category : classifyExtension(ext, newName),
          }
        : {}),
    };
    if (node.children) {
      updated.children = node.children.map((c) => rewritePaths(c, `${normalizePath(newPath)}\\${c.name}`));
    }
    return updated;
  }

  function walk(node: FSNode): FSNode {
    if (!node.children) return node;
    return {
      ...node,
      children: node.children.map((child) => {
        if (child.id === nodeId) {
          const parentPath = normalizePath(node.path);
          return rewritePaths(child, `${parentPath}\\${newName}`);
        }
        return walk(child);
      }),
    };
  }

  return computeTreeMetrics(walk(root));
}

function cloneNodeToPath(source: FSNode, destParentPath: string): FSNode {
  const newPath = `${normalizePath(destParentPath)}\\${source.name}`;
  return {
    ...source,
    id: `copy_${Date.now()}_${Math.random().toString(36).slice(2, 7)}`,
    path: newPath,
    modified: new Date().toISOString(),
    children: source.children ? source.children.map((c) => cloneNodeToPath(c, newPath)) : undefined,
  };
}

export function copyNodesIntoPath(root: FSNode, destFolderPath: string, sources: FSNode[]): FSNode {
  const normDest = normalizePath(destFolderPath);

  function insert(node: FSNode): FSNode {
    if (normalizePath(node.path) === normDest && node.isDir) {
      const existingLower = new Set((node.children ?? []).map((c) => c.name.toLowerCase()));
      const additions: FSNode[] = [];
      for (const src of sources) {
        const { resolvedName } = resolveConflictFilename(src.name, existingLower, 'AutoRename');
        existingLower.add(resolvedName.toLowerCase());
        const cloned = cloneNodeToPath({ ...src, name: resolvedName }, normDest);
        additions.push(cloned);
      }
      return { ...node, children: [...(node.children ?? []), ...additions] };
    }
    if (!node.children) return node;
    return { ...node, children: node.children.map(insert) };
  }

  return computeTreeMetrics(insert(root));
}

export function scaffoldTemplateIntoPath(
  root: FSNode,
  destFolderPath: string,
  template: ProjectTemplate,
  projectName: string
): FSNode {
  const normDest = normalizePath(destFolderPath);
  const projectPath = `${normDest}\\${projectName}`;

  const projectRoot: FSNode = {
    id: `proj_${Date.now()}_${Math.random().toString(36).slice(2, 6)}`,
    name: projectName,
    path: projectPath,
    isDir: true,
    size: 0,
    extension: '',
    category: 'Code',
    modified: new Date().toISOString(),
    children: [],
  };

  function ensureDir(curr: FSNode, segments: string[]): FSNode {
    if (segments.length === 0) return curr;
    const [head, ...rest] = segments;
    curr.children = curr.children ?? [];
    let child = curr.children.find((c) => c.isDir && c.name === head);
    if (!child) {
      child = {
        id: `tdir_${Math.random().toString(36).slice(2, 8)}`,
        name: head,
        path: `${normalizePath(curr.path)}\\${head}`,
        isDir: true,
        size: 0,
        extension: '',
        category: 'Code',
        modified: new Date().toISOString(),
        children: [],
      };
      curr.children.push(child);
    }
    return ensureDir(child, rest);
  }

  for (const entry of template.entries) {
    const segs = entry.relativePath.replace(/\\/g, '/').split('/').filter(Boolean);
    if (entry.isDir) {
      ensureDir(projectRoot, segs);
    } else {
      const fileName = segs[segs.length - 1];
      const dirNode = ensureDir(projectRoot, segs.slice(0, -1));
      const content = (entry.content ?? '').replace(/\{name\}/g, projectName);
      const ext = fileName.includes('.') ? fileName.split('.').pop() ?? '' : '';
      dirNode.children = dirNode.children ?? [];
      dirNode.children.push({
        id: `tfile_${Math.random().toString(36).slice(2, 8)}`,
        name: fileName,
        path: `${normalizePath(dirNode.path)}\\${fileName}`,
        isDir: false,
        size: Math.max(128, content.length * 4),
        extension: ext,
        category: classifyExtension(ext, fileName),
        modified: new Date().toISOString(),
        previewText: content,
      });
    }
  }

  function insert(node: FSNode): FSNode {
    if (normalizePath(node.path) === normDest && node.isDir) {
      return { ...node, children: [...(node.children ?? []), projectRoot] };
    }
    if (!node.children) return node;
    return { ...node, children: node.children.map(insert) };
  }

  return computeTreeMetrics(insert(root));
}

export function applyOrganizeActionsToTree(
  root: FSNode,
  folderPath: string,
  actions: OrganizeAction[],
  conflictMode: ConflictResolution
): { tree: FSNode; movedCount: number; skippedCount: number } {
  const normTarget = normalizePath(folderPath);
  let movedCount = 0;
  let skippedCount = 0;

  function transform(node: FSNode): FSNode {
    if (normalizePath(node.path) === normTarget && node.isDir) {
      const actionByPath = new Map(actions.map((a) => [normalizePath(a.sourcePath), a]));
      const nextChildren: FSNode[] = [];
      const subfolderMap = new Map<string, FSNode>();

      // Clone existing subfolders first
      for (const child of node.children ?? []) {
        if (child.isDir) {
          const copy: FSNode = { ...child, children: [...(child.children ?? [])] };
          subfolderMap.set(child.name.toLowerCase(), copy);
          nextChildren.push(copy);
        }
      }

      for (const child of node.children ?? []) {
        if (child.isDir) continue;
        const action = actionByPath.get(normalizePath(child.path));
        if (!action) {
          nextChildren.push(child);
          continue;
        }
        if (action.hasConflict && conflictMode === 'Skip') {
          skippedCount++;
          nextChildren.push(child);
          continue;
        }

        const key = action.targetSubfolder.toLowerCase();
        let bucket = subfolderMap.get(key);
        if (!bucket) {
          bucket = {
            id: `orgdir_${Date.now()}_${Math.random().toString(36).slice(2, 6)}`,
            name: action.targetSubfolder,
            path: `${normTarget}\\${action.targetSubfolder}`,
            isDir: true,
            size: 0,
            extension: '',
            category: 'Other',
            modified: new Date().toISOString(),
            children: [],
          };
          subfolderMap.set(key, bucket);
          nextChildren.push(bucket);
        }

        if (action.hasConflict && conflictMode === 'Overwrite') {
          bucket.children = (bucket.children ?? []).filter(
            (existing) => existing.name.toLowerCase() !== action.resolvedName.toLowerCase()
          );
        }

        bucket.children = bucket.children ?? [];
        bucket.children.push({
          ...child,
          name: action.resolvedName,
          path: action.destinationPath,
        });
        movedCount++;
      }

      return { ...node, children: nextChildren };
    }
    if (!node.children) return node;
    return { ...node, children: node.children.map(transform) };
  }

  return { tree: computeTreeMetrics(transform(root)), movedCount, skippedCount };
}

function escapeCsv(val: string): string {
  if (/[",\n\r]/.test(val)) {
    return `"${val.replace(/"/g, '""')}"`;
  }
  return val;
}

export function generateExportReport(
  drive: VolumeDrive,
  format: 'csv' | 'markdown' | 'json',
  options: { includeCategories: boolean; includeExtensions: boolean; topFilesLimit: number }
): string {
  const categories = analyzeFileTypes(drive.root);
  const topFiles = getTopLargeFiles(drive.root, options.topFilesLimit);

  if (format === 'json') {
    return JSON.stringify(
      {
        generatedAt: new Date().toISOString(),
        drive: {
          letter: drive.letter,
          label: drive.label,
          model: drive.model,
          fileSystem: drive.fileSystem,
          capacityBytes: drive.capacityBytes,
          usedBytes: drive.usedBytes,
          healthScore: drive.healthScore,
        },
        categories: options.includeCategories ? categories : undefined,
        topFiles: topFiles.map((f) => ({
          name: f.name,
          path: f.path,
          sizeBytes: f.size,
          sizeFormatted: formatBytes(f.size),
          category: f.category,
          extension: f.extension,
        })),
      },
      null,
      2
    );
  }

  if (format === 'csv') {
    const lines: string[] = [];
    const header = ['Path', 'Name', 'SizeBytes', 'FormattedSize'];
    if (options.includeCategories) header.push('Category');
    if (options.includeExtensions) header.push('Extension');
    lines.push(header.join(','));

    for (const f of topFiles) {
      const row = [escapeCsv(f.path), escapeCsv(f.name), String(f.size), escapeCsv(formatBytes(f.size))];
      if (options.includeCategories) row.push(escapeCsv(f.category));
      if (options.includeExtensions) row.push(escapeCsv(f.extension ? `.${f.extension}` : ''));
      lines.push(row.join(','));
    }
    return lines.join('\n');
  }

  // Markdown
  const md: string[] = [
    `# DiskLens Pro Storage Report — ${drive.letter} (${drive.label})`,
    '',
    `- **Device**: ${drive.model} (${drive.busType}, ${drive.fileSystem})`,
    `- **Capacity**: ${formatBytes(drive.usedBytes)} used / ${formatBytes(drive.capacityBytes)} total`,
    `- **Drive Health**: ${drive.healthScore}%`,
    '',
  ];

  if (options.includeCategories) {
    md.push('## Storage by Category', '', '| Category | Size | Share | Files |', '| --- | ---: | ---: | ---: |');
    for (const c of categories) {
      md.push(`| ${c.category} | ${formatBytes(c.totalBytes)} | ${c.percentage.toFixed(1)}% | ${c.fileCount} |`);
    }
    md.push('');
  }

  md.push(`## Top ${topFiles.length} Largest Files`, '', '| File | Path | Size |');
  md.push('| --- | --- | ---: |');
  for (const f of topFiles) {
    md.push(`| ${f.name} | \`${f.path}\` | ${formatBytes(f.size)} |`);
  }
  return md.join('\n');
}
