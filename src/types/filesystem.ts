export type FileCategory =
  | 'Code'
  | 'Build Artifacts'
  | 'Containers & VMs'
  | 'Media'
  | 'Archives'
  | 'Documents'
  | 'Databases & Logs'
  | 'System & Binaries'
  | 'Other';

export type DevArtifactKind =
  | 'node_modules'
  | 'rust_target'
  | 'cpp_build'
  | 'git_dir'
  | 'venv'
  | 'cache'
  | 'docker_vhdx'
  | null;

export interface FSNode {
  id: string;
  name: string;
  path: string;
  isDir: boolean;
  /** Direct file size in bytes (for directories, aggregated dynamically by computeTreeSizes) */
  size: number;
  /** Aggregated total size including all descendants */
  totalSize?: number;
  /** Total nested files count (for directories) */
  fileCount?: number;
  /** Total nested folders count (for directories) */
  folderCount?: number;
  extension: string;
  category: FileCategory;
  modified: string; // ISO timestamp
  sha256?: string;
  hidden?: boolean;
  readOnly?: boolean;
  isSymlink?: boolean;
  symlinkBroken?: boolean;
  longPath?: boolean; // Exceeds Windows MAX_PATH (260 chars)
  lockedByProcess?: string;
  gitStatus?: 'clean' | 'modified' | 'untracked' | 'ignored';
  artifactKind?: DevArtifactKind;
  previewText?: string;
  children?: FSNode[];
}

export interface SmartAttribute {
  idHex: string;
  name: string;
  current: number;
  worst: number;
  threshold: number;
  rawValue: string;
  status: 'ok' | 'warning' | 'critical';
}

export interface VolumeIssue {
  id: string;
  code: string;
  title: string;
  detail: string;
  severity: 'info' | 'warning' | 'critical';
  repaired: boolean;
  repairOperationId: string;
}

export interface VolumeDrive {
  id: string;
  letter: string; // e.g., "C:", "D:", "E:", "Z:"
  label: string;
  model: string;
  busType: 'NVMe PCIe 4.0' | 'SATA III HDD' | 'SMB 3.1.1 Network' | 'Local Directory';
  fileSystem: 'NTFS' | 'ReFS' | 'exFAT' | 'Local FS';
  capacityBytes: number;
  usedBytes: number;
  freeBytes: number;
  healthScore: number; // 0-100
  temperatureC: number | null;
  wearPercent: number | null;
  dirtyBitSet: boolean;
  mftFragmentationPct: number;
  usnJournalBytes: number;
  isNetwork?: boolean;
  isRealLocalMount?: boolean;
  smartAttributes: SmartAttribute[];
  issues: VolumeIssue[];
  root: FSNode;
}

export interface FolderUsageEntry {
  node: FSNode;
  bytes: number;
  formattedSize: string;
  unit: 'B' | 'KB' | 'MB' | 'GB' | 'TB';
  shareOfParentPct: number;
  barWidthPct: number; // scaled relative to largest sibling or parent
  nestedFiles: number;
  nestedFolders: number;
}

export interface SearchFilter {
  query: string;
  mode: 'substring' | 'glob' | 'regex';
  extensions: string[];
  category: FileCategory | 'All';
  minSizeBytes: number;
  maxSizeBytes: number | null;
  onlyDevArtifacts: boolean;
  onlyLongPaths: boolean;
  includeDirectories: boolean;
}

export interface SearchResultItem {
  node: FSNode;
  driveLetter: string;
  matchedField: 'name' | 'path' | 'extension';
}

export interface DuplicateGroup {
  sha256: string;
  sizeBytes: number;
  reclaimableBytes: number;
  files: Array<{
    node: FSNode;
    driveLetter: string;
  }>;
}

export interface CategoryBreakdown {
  category: FileCategory;
  totalBytes: number;
  fileCount: number;
  percentage: number;
  color: string;
  extensions: Array<{
    ext: string;
    bytes: number;
    count: number;
  }>;
}

export interface TreemapRect {
  node: FSNode;
  x: number;
  y: number;
  width: number;
  height: number;
  sharePct: number;
  color: string;
}

export type OrganizerRule =
  | 'ByExtensionCategory'
  | 'ByYearMonth'
  | 'BySizeTier'
  | 'ByFirstLetter'
  | 'ByCustomGlob';

export type ConflictResolution = 'Skip' | 'Overwrite' | 'AutoRename';

export interface OrganizeAction {
  id: string;
  sourcePath: string;
  sourceName: string;
  targetSubfolder: string;
  destinationPath: string;
  ruleApplied: OrganizerRule;
  sizeBytes: number;
  hasConflict: boolean;
  resolvedName: string;
}

export interface TemplateEntry {
  relativePath: string;
  isDir: boolean;
  content?: string;
}

export interface ProjectTemplate {
  id: string;
  name: string;
  stack: string;
  description: string;
  entries: TemplateEntry[];
}

export type RepairCategory =
  | 'ntfs_mft'
  | 'partition_boot'
  | 'physical_smart'
  | 'windows_stack';

export type RepairRisk = 'Read-Only' | 'Non-Destructive' | 'Online Spot-Fix' | 'Offline Lock Required';

export interface RepairOperation {
  id: string;
  category: RepairCategory;
  title: string;
  shortTag: string;
  whyNotInWindowsUI: string;
  description: string;
  win32ApiOrIoctl: string;
  risk: RepairRisk;
  requiresAdmin: boolean;
  supportsNetwork: boolean;
  estimatedSeconds: number;
  cliCommandTemplate: string; // Uses {DRIVE} placeholder
  powershellScriptTemplate: string;
  logSteps: string[];
  resolvesIssueCodes: string[];
  healthBoost: number;
}

export interface RepairExecutionRecord {
  id: string;
  operationId: string;
  operationTitle: string;
  driveLetter: string;
  timestamp: string;
  durationMs: number;
  status: 'running' | 'completed' | 'failed';
  logs: string[];
  issuesFixed: string[];
  commandUsed: string;
}

export interface FileOperationLog {
  id: string;
  type: 'copy' | 'move' | 'delete' | 'purge' | 'rename' | 'mkdir' | 'organize' | 'scaffold';
  summary: string;
  itemsAffected: number;
  bytesProcessed: number;
  elapsedMs: number;
  throughputMBs: number;
  vsPowershellSpeedup: string;
  timestamp: string;
}
