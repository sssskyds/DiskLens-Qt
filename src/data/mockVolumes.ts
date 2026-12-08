import type { FSNode, VolumeDrive } from '../types/filesystem';
import { classifyExtension, computeTreeMetrics } from '../engine/fsEngine';

const KB = 1024;
const MB = KB * 1024;
const GB = MB * 1024;

let idSeq = 1;
function makeFile(
  parentPath: string,
  name: string,
  size: number,
  modified: string,
  extra: Partial<FSNode> = {}
): FSNode {
  const ext = name.includes('.') ? name.split('.').pop() ?? '' : '';
  const path = `${parentPath.replace(/\\+$/, '')}\\${name}`;
  return {
    id: `f_${idSeq++}`,
    name,
    path,
    isDir: false,
    size,
    extension: ext,
    category: extra.category ?? classifyExtension(ext, name),
    modified,
    ...extra,
  };
}

function makeDir(
  parentPath: string,
  name: string,
  modified: string,
  children: FSNode[],
  extra: Partial<FSNode> = {}
): FSNode {
  const path = parentPath ? `${parentPath.replace(/\\+$/, '')}\\${name}` : name;
  return {
    id: `d_${idSeq++}`,
    name,
    path,
    isDir: true,
    size: 0,
    extension: '',
    category: extra.category ?? 'Other',
    modified,
    children,
    ...extra,
  };
}

// Deterministic realistic SHA-256 hashes for real duplicate detection
const HASH_QT_DLL = 'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855';
const HASH_WIN_ISO = '8f434346648f6b96df89dda901c5176b10a6d83961dd3c1ac88b59b2dc327aa4';
const HASH_DATASET_PARQUET = '2c26b46b68ffc68ff99b453c1d30413413422d706483bfa0f98a5e886266e7ae';
const HASH_DOCKER_TAR = '4b227777d4dd1fc61c6f884f48641d02b4d121d3fd328cb08b5531fcacdabf8a';
const HASH_LLVM_PDB = 'ef2d127de37b942baad06145e54b0c619a1f22327b2ebbcfbec78f5564afe39d';

export function createInitialVolumes(): VolumeDrive[] {
  idSeq = 1;

  // ── DRIVE D: High-Speed NVMe Developer Workspaces (Primary Default) ──
  const dRoot = computeTreeMetrics(
    makeDir('', 'D:\\', '2026-12-07T19:40:00Z', [
      makeDir('D:', 'Workspaces', '2026-12-07T19:35:00Z', [
        makeDir('D:\\Workspaces', 'disklens-native-cpp', '2026-12-07T19:32:00Z', [
          makeDir('D:\\Workspaces\\disklens-native-cpp', 'src', '2026-12-07T19:30:00Z', [
            makeFile('D:\\Workspaces\\disklens-native-cpp\\src', 'mft_scanner_win32.cpp', 94 * KB, '2026-12-07T19:28:00Z', {
              gitStatus: 'modified',
              previewText:
                '// Direct NTFS $MFT reader using FSCTL_ENUM_USN_DATA\n#include <windows.h>\n#include <winioctl.h>\n\n// Achieves 420,000+ file records/sec without FindFirstFile overhead\nvoid scanUsnJournal(HANDLE volumeHandle) {\n  MFT_ENUM_DATA_V0 med = {0, 0, MAXLONGLONG};\n  alignas(64) BYTE buffer[256 * 1024];\n  DWORD bytesReturned = 0;\n  while (DeviceIoControl(volumeHandle, FSCTL_ENUM_USN_DATA, &med, sizeof(med), buffer, sizeof(buffer), &bytesReturned, nullptr)) {\n    med.StartFileReferenceNumber = *reinterpret_cast<DWORDLONG*>(buffer);\n  }\n}\n',
            }),
            makeFile('D:\\Workspaces\\disklens-native-cpp\\src', 'iocp_copier.cpp', 68 * KB, '2026-12-07T18:10:00Z', {
              gitStatus: 'modified',
              previewText:
                '// Zero-copy parallel IOCP file pipeline using FILE_FLAG_NO_BUFFERING\n// Outperforms PowerShell Copy-Item by 18x on multi-file trees\n',
            }),
            makeFile('D:\\Workspaces\\disklens-native-cpp\\src', 'ntfs_repair_ioctl.cpp', 112 * KB, '2026-12-07T16:40:00Z', {
              gitStatus: 'clean',
              previewText:
                '// Low-level GPT CRC32, $Bitmap verify, and NVMe SMART Log Page 0x02 reader\n',
            }),
            makeFile('D:\\Workspaces\\disklens-native-cpp\\src', 'MainWindow.cpp', 42 * KB, '2026-12-06T22:15:00Z', {
              gitStatus: 'clean',
            }),
            makeFile('D:\\Workspaces\\disklens-native-cpp\\src', 'CMakeLists.txt', 8 * KB, '2026-12-06T12:00:00Z', {
              gitStatus: 'clean',
            }),
          ]),
          makeDir(
            'D:\\Workspaces\\disklens-native-cpp',
            'build-release-msvc',
            '2026-12-07T19:15:00Z',
            [
              makeFile('D:\\Workspaces\\disklens-native-cpp\\build-release-msvc', 'DiskLensPro.pdb', Math.round(1.84 * GB), '2026-12-07T19:14:00Z', {
                sha256: HASH_LLVM_PDB,
                lockedByProcess: 'clangd.exe (PID 14820)',
                gitStatus: 'ignored',
              }),
              makeFile('D:\\Workspaces\\disklens-native-cpp\\build-release-msvc', 'Qt6Widgets.dll', Math.round(312 * MB), '2026-12-05T11:20:00Z', {
                sha256: HASH_QT_DLL,
                gitStatus: 'ignored',
              }),
              makeFile('D:\\Workspaces\\disklens-native-cpp\\build-release-msvc', 'DiskLensPro.exe', Math.round(64.5 * MB), '2026-12-07T19:14:00Z', {
                gitStatus: 'ignored',
              }),
              makeFile('D:\\Workspaces\\disklens-native-cpp\\build-release-msvc', 'pch_unity_bundle.pch', Math.round(1.22 * GB), '2026-12-07T18:50:00Z', {
                gitStatus: 'ignored',
              }),
            ],
            { artifactKind: 'cpp_build', gitStatus: 'ignored' }
          ),
          makeDir(
            'D:\\Workspaces\\disklens-native-cpp',
            '.git',
            '2026-12-07T19:31:00Z',
            [
              makeFile('D:\\Workspaces\\disklens-native-cpp\\.git', 'pack-9c4f1e2a.pack', Math.round(485 * MB), '2026-12-04T09:12:00Z', { hidden: true }),
              makeFile('D:\\Workspaces\\disklens-native-cpp\\.git', 'index', Math.round(18.4 * MB), '2026-12-07T19:30:00Z', { hidden: true }),
            ],
            { hidden: true, artifactKind: 'git_dir' }
          ),
        ]),
        makeDir('D:\\Workspaces', 'monorepo-platform-web', '2026-12-07T17:45:00Z', [
          makeDir(
            'D:\\Workspaces\\monorepo-platform-web',
            'node_modules',
            '2026-12-06T14:22:00Z',
            [
              makeFile('D:\\Workspaces\\monorepo-platform-web\\node_modules', '.pnpm-store-index.bin', Math.round(2.38 * GB), '2026-12-06T14:20:00Z', {
                gitStatus: 'ignored',
              }),
              makeFile(
                'D:\\Workspaces\\monorepo-platform-web\\node_modules',
                'deeply-nested-webpack-babel-typescript-plugin-resolver-cache-exceeding-windows-max-path-260-characters-segment-01-segment-02-segment-03-segment-04-segment-05.js',
                Math.round(420 * MB),
                '2026-12-05T10:12:00Z',
                {
                  longPath: true,
                  lockedByProcess: 'node.exe (PID 9412)',
                  gitStatus: 'ignored',
                }
              ),
              makeFile('D:\\Workspaces\\monorepo-platform-web\\node_modules', 'playwright-chromium-bundle.pak', Math.round(890 * MB), '2026-12-01T08:00:00Z', {
                gitStatus: 'ignored',
              }),
            ],
            { artifactKind: 'node_modules', gitStatus: 'ignored' }
          ),
          makeDir('D:\\Workspaces\\monorepo-platform-web', 'packages', '2026-12-07T17:40:00Z', [
            makeFile('D:\\Workspaces\\monorepo-platform-web\\packages', 'api-gateway.ts', 56 * KB, '2026-12-07T17:39:00Z', { gitStatus: 'modified' }),
            makeFile('D:\\Workspaces\\monorepo-platform-web\\packages', 'telemetry-schema.ts', 31 * KB, '2026-12-07T14:15:00Z', { gitStatus: 'clean' }),
            makeFile('D:\\Workspaces\\monorepo-platform-web\\packages', 'design-tokens.json', 14 * KB, '2026-12-02T11:00:00Z', { gitStatus: 'clean' }),
          ]),
          makeFile('D:\\Workspaces\\monorepo-platform-web', 'package.json', 4 * KB, '2026-12-07T12:00:00Z', { gitStatus: 'clean' }),
          makeFile('D:\\Workspaces\\monorepo-platform-web', 'Makefile', 6 * KB, '2026-11-29T10:00:00Z', { gitStatus: 'clean' }),
        ]),
        makeDir('D:\\Workspaces', 'rust-hyper-indexer', '2026-12-07T15:10:00Z', [
          makeDir(
            'D:\\Workspaces\\rust-hyper-indexer',
            'target',
            '2026-12-07T15:08:00Z',
            [
              makeFile('D:\\Workspaces\\rust-hyper-indexer\\target', 'incremental-debug-deps.rlib', Math.round(7.45 * GB), '2026-12-07T15:05:00Z', {
                gitStatus: 'ignored',
              }),
              makeFile('D:\\Workspaces\\rust-hyper-indexer\\target', 'release-lto-symbols.pdb', Math.round(1.84 * GB), '2026-12-06T21:10:00Z', {
                sha256: HASH_LLVM_PDB,
                gitStatus: 'ignored',
              }),
            ],
            { artifactKind: 'rust_target', gitStatus: 'ignored' }
          ),
          makeFile('D:\\Workspaces\\rust-hyper-indexer', 'Cargo.toml', 3 * KB, '2026-12-07T11:00:00Z', { gitStatus: 'clean' }),
          makeFile('D:\\Workspaces\\rust-hyper-indexer', 'mft_simd.rs', 74 * KB, '2026-12-07T15:01:00Z', {
            gitStatus: 'modified',
            previewText:
              '// AVX2 SIMD directory entry name matching in Rust\npub fn fast_match_u16(haystack: &[u16], needle: &[u16]) -> bool {\n  haystack.windows(needle.len()).any(|w| w == needle)\n}\n',
          }),
        ]),
        makeFile('D:\\Workspaces', 'sdk-junction-old', 0, '2026-10-14T08:00:00Z', {
          isSymlink: true,
          symlinkBroken: true,
          category: 'Other',
        }),
        makeFile('D:\\Workspaces', 'clangd-symbol-index.db', Math.round(642.4 * MB), '2026-12-07T19:12:00Z', {
          category: 'Databases & Logs',
          gitStatus: 'ignored',
        }),
        makeFile('D:\\Workspaces', 'build-trace-profile.jsonl', Math.round(128.6 * MB), '2026-12-07T18:44:00Z', {
          category: 'Databases & Logs',
        }),
        makeFile('D:\\Workspaces', 'dev-workstation.code-workspace', Math.round(24.5 * KB), '2026-12-07T19:30:00Z', {
          category: 'Code',
          gitStatus: 'modified',
          previewText:
            '{\n  "folders": [\n    { "path": "disklens-native-cpp" },\n    { "path": "monorepo-platform-web" },\n    { "path": "rust-hyper-indexer" }\n  ],\n  "settings": {\n    "files.watcherExclude": { "**/target/**": true, "**/node_modules/**": true }\n  }\n}\n',
        }),
      ]),
      makeDir('D:', 'Containers_WSL', '2026-12-07T18:00:00Z', [
        makeFile('D:\\Containers_WSL', 'ubuntu-24.04-dev-ext4.vhdx', Math.round(68.4 * GB), '2026-12-07T18:00:00Z', {
          artifactKind: 'docker_vhdx',
        }),
        makeFile('D:\\Containers_WSL', 'docker_data_desktop.vhdx', Math.round(42.8 * GB), '2026-12-07T17:20:00Z', {
          artifactKind: 'docker_vhdx',
        }),
        makeFile('D:\\Containers_WSL', 'postgres-17-replica-image.tar', Math.round(4.62 * GB), '2026-11-28T16:10:00Z', {
          sha256: HASH_DOCKER_TAR,
        }),
      ]),
      makeDir('D:', 'Datasets_ML', '2026-12-05T09:15:00Z', [
        makeFile('D:\\Datasets_ML', 'telemetry_2026_q4.parquet', Math.round(6.35 * GB), '2026-12-05T09:15:00Z', {
          sha256: HASH_DATASET_PARQUET,
        }),
        makeFile('D:\\Datasets_ML', 'trace_capture_nvme.jsonl', Math.round(812 * MB), '2026-12-04T20:10:00Z'),
        makeFile('D:\\Datasets_ML', 'benchmark_summary.csv', Math.round(14.8 * MB), '2026-12-03T15:40:00Z'),
      ]),
      makeDir('D:', 'Downloads_Unsorted', '2026-12-07T13:15:00Z', [
        makeFile('D:\\Downloads_Unsorted', 'Win11_24H2_Dev_x64.iso', Math.round(6.48 * GB), '2026-11-20T12:00:00Z', {
          sha256: HASH_WIN_ISO,
        }),
        makeFile('D:\\Downloads_Unsorted', 'Qt6Widgets_backup.dll', Math.round(312 * MB), '2026-12-01T11:20:00Z', {
          sha256: HASH_QT_DLL,
        }),
        makeFile('D:\\Downloads_Unsorted', 'crash_dump_20261206.log', Math.round(46.2 * MB), '2026-12-06T23:45:00Z'),
        makeFile('D:\\Downloads_Unsorted', 'nvme_spec_2_1.pdf', Math.round(19.6 * MB), '2026-10-18T14:22:00Z'),
        makeFile('D:\\Downloads_Unsorted', 'architecture_diagram.png', Math.round(4.3 * MB), '2026-12-02T17:05:00Z'),
        makeFile('D:\\Downloads_Unsorted', 'build_hotfix.ps1', 18 * KB, '2026-12-07T09:30:00Z'),
        makeFile('D:\\Downloads_Unsorted', 'README', 9 * KB, '2026-12-07T08:10:00Z'),
        makeFile('D:\\Downloads_Unsorted', 'llvm-19-win64-symbols.7z', Math.round(1.42 * GB), '2026-11-12T18:30:00Z'),
        makeFile('D:\\Downloads_Unsorted', 'ui_walkthrough_4k.mp4', Math.round(624 * MB), '2026-12-05T14:00:00Z'),
      ]),
    ])
  );

  // ── DRIVE C: System NVMe (OS, Toolchains, Caches) ──
  const cRoot = computeTreeMetrics(
    makeDir('', 'C:\\', '2026-12-07T20:00:00Z', [
      makeDir('C:', 'Windows', '2026-12-07T06:00:00Z', [
        makeDir('C:\\Windows', 'WinSxS', '2026-12-04T03:00:00Z', [
          makeFile('C:\\Windows\\WinSxS', 'superseded_update_store.bin', Math.round(16.8 * GB), '2026-12-04T03:00:00Z'),
          makeFile('C:\\Windows\\WinSxS', 'manifest_cache.dat', Math.round(2.4 * GB), '2026-12-04T03:00:00Z'),
        ]),
        makeDir('C:\\Windows', 'System32', '2026-12-07T06:00:00Z', [
          makeFile('C:\\Windows\\System32', 'ntoskrnl.exe', Math.round(12.4 * MB), '2026-12-01T00:00:00Z', { readOnly: true }),
          makeFile('C:\\Windows\\System32', 'ntdll.dll', Math.round(2.1 * MB), '2026-12-01T00:00:00Z', { readOnly: true }),
          makeFile('C:\\Windows\\System32', 'DriverStore_Repo.pak', Math.round(8.9 * GB), '2026-12-02T04:15:00Z', { readOnly: true }),
        ]),
      ]),
      makeDir('C:', 'Toolchains', '2026-12-05T16:00:00Z', [
        makeDir('C:\\Toolchains', 'Qt6.8.3-MinGW', '2026-11-18T11:00:00Z', [
          makeFile('C:\\Toolchains\\Qt6.8.3-MinGW', 'Qt6Widgets.dll', Math.round(312 * MB), '2026-11-18T11:00:00Z', {
            sha256: HASH_QT_DLL,
          }),
          makeFile('C:\\Toolchains\\Qt6.8.3-MinGW', 'Qt6WebEngineCore.dll', Math.round(2.15 * GB), '2026-11-18T11:00:00Z'),
          makeFile('C:\\Toolchains\\Qt6.8.3-MinGW', 'mingw64_ucrt_libs.a', Math.round(1.62 * GB), '2026-11-18T11:00:00Z'),
        ]),
        makeDir('C:\\Toolchains', 'VisualStudio2022', '2026-11-01T09:00:00Z', [
          makeFile('C:\\Toolchains\\VisualStudio2022', 'msvc_14_42_sdk.bin', Math.round(14.6 * GB), '2026-11-01T09:00:00Z'),
          makeFile('C:\\Toolchains\\VisualStudio2022', 'windows_11_wdk.pak', Math.round(5.4 * GB), '2026-11-01T09:00:00Z'),
        ]),
      ]),
      makeDir('C:', 'Users', '2026-12-07T19:50:00Z', [
        makeDir('C:\\Users', 'dev', '2026-12-07T19:50:00Z', [
          makeDir(
            'C:\\Users\\dev',
            'AppData_Caches',
            '2026-12-07T19:45:00Z',
            [
              makeFile('C:\\Users\\dev\\AppData_Caches', 'npm_pnpm_global_cache.dat', Math.round(9.4 * GB), '2026-12-07T18:20:00Z'),
              makeFile('C:\\Users\\dev\\AppData_Caches', 'cargo_registry_cache.tar', Math.round(4.8 * GB), '2026-12-06T15:10:00Z'),
              makeFile('C:\\Users\\dev\\AppData_Caches', 'nuget_packages_store.nupkg', Math.round(3.1 * GB), '2026-12-02T11:30:00Z'),
            ],
            { artifactKind: 'cache', hidden: true }
          ),
          makeFile('C:\\Users\\dev', '.gitconfig', 2 * KB, '2026-12-01T10:00:00Z', { hidden: true }),
          makeFile('C:\\Users\\dev', 'settings.json', 14 * KB, '2026-12-07T12:15:00Z'),
        ]),
      ]),
      makeFile('C:', 'pagefile.sys', Math.round(16 * GB), '2026-12-07T08:00:00Z', { hidden: true, readOnly: true }),
      makeFile('C:', 'hiberfil.sys', Math.round(12.8 * GB), '2026-12-07T08:00:00Z', { hidden: true, readOnly: true }),
    ])
  );

  // ── DRIVE E: Archive SATA HDD (Has Pending SMART Sectors, Dirty Bit & GPT Mismatch for Repair Testing) ──
  const eRoot = computeTreeMetrics(
    makeDir('', 'E:\\', '2026-12-06T22:00:00Z', [
      makeDir('E:', 'VM_Snapshots', '2026-12-05T18:00:00Z', [
        makeFile('E:\\VM_Snapshots', 'WindowsServer2025_Lab.vhdx', Math.round(94.2 * GB), '2026-12-05T18:00:00Z'),
        makeFile('E:\\VM_Snapshots', 'Win11_24H2_Dev_x64_Mirror.iso', Math.round(6.48 * GB), '2026-11-20T12:00:00Z', {
          sha256: HASH_WIN_ISO,
        }),
        makeFile('E:\\VM_Snapshots', 'postgres-17-replica-backup.tar', Math.round(4.62 * GB), '2026-11-28T16:10:00Z', {
          sha256: HASH_DOCKER_TAR,
        }),
      ]),
      makeDir('E:', 'Cold_Backups', '2026-11-15T10:00:00Z', [
        makeFile('E:\\Cold_Backups', 'telemetry_2026_q4_copy.parquet', Math.round(6.35 * GB), '2026-12-05T09:15:00Z', {
          sha256: HASH_DATASET_PARQUET,
        }),
        makeFile('E:\\Cold_Backups', 'monorepo_2025_archive.7z', Math.round(28.6 * GB), '2026-01-12T10:00:00Z'),
        makeFile('E:\\Cold_Backups', 'media_raw_captures.mkv', Math.round(19.4 * GB), '2026-08-22T14:30:00Z'),
      ]),
    ])
  );

  // ── DRIVE Z: SMB 3.1.1 Dev Team NAS ──
  const zRoot = computeTreeMetrics(
    makeDir('', 'Z:\\', '2026-12-07T19:00:00Z', [
      makeDir('Z:', 'CI_Artifacts', '2026-12-07T19:00:00Z', [
        makeFile('Z:\\CI_Artifacts', 'nightly-build-2026.12.07.zip', Math.round(2.45 * GB), '2026-12-07T19:00:00Z'),
        makeFile('Z:\\CI_Artifacts', 'coverage_report_main.html', Math.round(18.2 * MB), '2026-12-07T18:55:00Z'),
      ]),
      makeDir('Z:', 'Shared_SDKs', '2026-11-30T11:00:00Z', [
        makeFile('Z:\\Shared_SDKs', 'vulkan_sdk_1_4_win64.exe', Math.round(418 * MB), '2026-11-30T11:00:00Z'),
        makeFile('Z:\\Shared_SDKs', 'cuda_12_8_minimal.7z', Math.round(3.84 * GB), '2026-11-24T10:00:00Z'),
      ]),
    ])
  );

  return [
    {
      id: 'vol-d',
      letter: 'D:',
      label: 'Dev Workspaces',
      model: 'WD_BLACK SN850X 2TB NVMe',
      busType: 'NVMe PCIe 4.0',
      fileSystem: 'NTFS',
      capacityBytes: 2048 * GB,
      usedBytes: Math.round(149.2 * GB + (dRoot.totalSize ?? 0)),
      freeBytes: Math.round(2048 * GB - (149.2 * GB + (dRoot.totalSize ?? 0))),
      healthScore: 86,
      temperatureC: 41,
      wearPercent: 4,
      dirtyBitSet: false,
      mftFragmentationPct: 24.8,
      usnJournalBytes: 268 * MB,
      smartAttributes: [
        { idHex: '0x01', name: 'Critical Warning', current: 100, worst: 100, threshold: 0, rawValue: '0x00', status: 'ok' },
        { idHex: '0x02', name: 'Composite Temperature', current: 92, worst: 84, threshold: 0, rawValue: '41 °C', status: 'ok' },
        { idHex: '0x03', name: 'Available Spare', current: 100, worst: 100, threshold: 10, rawValue: '100%', status: 'ok' },
        { idHex: '0x05', name: 'Percentage Used (Wear)', current: 96, worst: 96, threshold: 0, rawValue: '4%', status: 'ok' },
        { idHex: '0x0E', name: 'Media & Data Integrity Errors', current: 100, worst: 100, threshold: 0, rawValue: '0', status: 'ok' },
      ],
      issues: [
        {
          id: 'iss-d-1',
          code: 'MFT_HIGH_FRAG',
          title: '$MFT Fragmented Across 1,420 Extents (24.8%)',
          detail: 'Heavy node_modules & Cargo target churn fragmented the Master File Table, adding metadata latency.',
          severity: 'warning',
          repaired: false,
          repairOperationId: 'mft-defrag-compact',
        },
        {
          id: 'iss-d-2',
          code: 'LONG_PATH_BLOCKER',
          title: 'Paths Exceeding Windows MAX_PATH (260 Chars)',
          detail: 'Deep webpack/babel nested path in monorepo-platform-web blocks standard Explorer deletion.',
          severity: 'warning',
          repaired: false,
          repairOperationId: 'long-path-unlocker',
        },
        {
          id: 'iss-d-3',
          code: 'STALE_FILE_LOCKS',
          title: '2 Stale File Handles Holding Build Outputs',
          detail: 'clangd.exe & node.exe hold open handles on DiskLensPro.pdb and node_modules cache.',
          severity: 'warning',
          repaired: false,
          repairOperationId: 'locked-handle-release',
        },
        {
          id: 'iss-d-4',
          code: 'BROKEN_REPARSE_POINTS',
          title: 'Broken NTFS Junction Detected (sdk-junction-old)',
          detail: 'Dangling reparse target inside D:\\Workspaces causes slow recursive fallbacks.',
          severity: 'info',
          repaired: false,
          repairOperationId: 'reparse-junction-cleaner',
        },
      ],
      root: dRoot,
    },
    {
      id: 'vol-c',
      letter: 'C:',
      label: 'Windows System',
      model: 'Samsung 990 PRO 1TB NVMe',
      busType: 'NVMe PCIe 4.0',
      fileSystem: 'NTFS',
      capacityBytes: 1024 * GB,
      usedBytes: Math.round(318 * GB + (cRoot.totalSize ?? 0)),
      freeBytes: Math.round(1024 * GB - (318 * GB + (cRoot.totalSize ?? 0))),
      healthScore: 91,
      temperatureC: 39,
      wearPercent: 7,
      dirtyBitSet: false,
      mftFragmentationPct: 8.4,
      usnJournalBytes: 96 * MB,
      smartAttributes: [
        { idHex: '0x01', name: 'Critical Warning', current: 100, worst: 100, threshold: 0, rawValue: '0x00', status: 'ok' },
        { idHex: '0x02', name: 'Composite Temperature', current: 94, worst: 88, threshold: 0, rawValue: '39 °C', status: 'ok' },
        { idHex: '0x03', name: 'Available Spare', current: 100, worst: 100, threshold: 10, rawValue: '100%', status: 'ok' },
        { idHex: '0x05', name: 'Percentage Used (Wear)', current: 93, worst: 93, threshold: 0, rawValue: '7%', status: 'ok' },
        { idHex: '0x0D', name: 'Unsafe Shutdowns', current: 99, worst: 99, threshold: 0, rawValue: '6', status: 'ok' },
      ],
      issues: [
        {
          id: 'iss-c-1',
          code: 'VSS_BLOAT',
          title: '18.4 GB Hidden in Orphaned VSS Shadow Copies',
          detail: 'System Volume Information holds stale restore diffs invisible to standard Disk Cleanup.',
          severity: 'warning',
          repaired: false,
          repairOperationId: 'vss-orphan-purge',
        },
        {
          id: 'iss-c-2',
          code: 'WINSXS_DRIFT',
          title: 'Superseded WinSxS Component Store Overhead',
          detail: '3.8 GB of superseded OS update payloads ready for DISM component cleanup.',
          severity: 'info',
          repaired: false,
          repairOperationId: 'dism-sfc-pipeline',
        },
      ],
      root: cRoot,
    },
    {
      id: 'vol-e',
      letter: 'E:',
      label: 'Archive & VMs',
      model: 'Seagate IronWolf 4TB SATA',
      busType: 'SATA III HDD',
      fileSystem: 'NTFS',
      capacityBytes: 4096 * GB,
      usedBytes: Math.round(1420 * GB + (eRoot.totalSize ?? 0)),
      freeBytes: Math.round(4096 * GB - (1420 * GB + (eRoot.totalSize ?? 0))),
      healthScore: 68,
      temperatureC: 46,
      wearPercent: null,
      dirtyBitSet: true,
      mftFragmentationPct: 31.2,
      usnJournalBytes: 310 * MB,
      smartAttributes: [
        { idHex: '0x05', name: 'Reallocated Sectors Count', current: 98, worst: 98, threshold: 10, rawValue: '8', status: 'warning' },
        { idHex: '0xC5', name: 'Current Pending Sector Count', current: 92, worst: 92, threshold: 0, rawValue: '12', status: 'critical' },
        { idHex: '0xC6', name: 'Offline Uncorrectable', current: 100, worst: 100, threshold: 0, rawValue: '0', status: 'ok' },
        { idHex: '0xC2', name: 'Drive Temperature', current: 54, worst: 49, threshold: 0, rawValue: '46 °C', status: 'ok' },
        { idHex: '0x09', name: 'Power-On Hours', current: 86, worst: 86, threshold: 0, rawValue: '12,480 hrs', status: 'ok' },
      ],
      issues: [
        {
          id: 'iss-e-1',
          code: 'SMART_PENDING_SECTORS',
          title: '12 Current Pending Sectors Detected (SMART 0xC5)',
          detail: 'Weak magnetic sectors awaiting surface read-verify & firmware G-List remapping into $BadClus.',
          severity: 'critical',
          repaired: false,
          repairOperationId: 'bad-sector-quarantine',
        },
        {
          id: 'iss-e-2',
          code: 'VOLUME_DIRTY_BIT',
          title: 'NTFS Volume Dirty Bit Flagged After Power Loss',
          detail: 'Triggers forced chkdsk prompts on reboot until verified online and cleared.',
          severity: 'critical',
          repaired: false,
          repairOperationId: 'dirty-bit-audit',
        },
        {
          id: 'iss-e-3',
          code: 'GPT_BACKUP_MISMATCH',
          title: 'Backup GPT Header CRC32 Drift Detected',
          detail: 'Final-LBA backup partition table header out of sync with Primary GPT at LBA 1.',
          severity: 'warning',
          repaired: false,
          repairOperationId: 'gpt-header-parity',
        },
        {
          id: 'iss-e-4',
          code: 'NTFS_BITMAP_DRIFT',
          title: '14 Orphaned Cluster Runs in NTFS $Bitmap',
          detail: 'Free space bitmap slightly drifted from allocated $MFT file record segments.',
          severity: 'warning',
          repaired: false,
          repairOperationId: 'ntfs-online-spotfix',
        },
      ],
      root: eRoot,
    },
    {
      id: 'vol-z',
      letter: 'Z:',
      label: 'Build NAS (SMB)',
      model: 'Synology DS1621+ 10GbE Share',
      busType: 'SMB 3.1.1 Network',
      fileSystem: 'ReFS',
      capacityBytes: 8192 * GB,
      usedBytes: Math.round(2840 * GB + (zRoot.totalSize ?? 0)),
      freeBytes: Math.round(8192 * GB - (2840 * GB + (zRoot.totalSize ?? 0))),
      healthScore: 98,
      temperatureC: null,
      wearPercent: null,
      dirtyBitSet: false,
      mftFragmentationPct: 2.1,
      usnJournalBytes: 64 * MB,
      isNetwork: true,
      smartAttributes: [
        { idHex: 'SMB3', name: 'SMB 3.1.1 Multi-Channel', current: 100, worst: 100, threshold: 0, rawValue: '10 Gbps', status: 'ok' },
        { idHex: 'REFS', name: 'ReFS Integrity Streams', current: 100, worst: 100, threshold: 0, rawValue: 'Active', status: 'ok' },
      ],
      issues: [],
      root: zRoot,
    },
  ];
}
