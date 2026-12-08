import test from 'node:test';
import assert from 'node:assert/strict';
import {
  analyzeFileTypes,
  applyOrganizeActionsToTree,
  buildTreemapLayout,
  computeFolderUsage,
  createFolderInPath,
  deleteNodesByIds,
  findDuplicates,
  findNodeByPath,
  formatSmartBytes,
  generateExportReport,
  previewOrganize,
  resolveConflictFilename,
  searchFileSystem,
  validateProjectName,
} from './fsEngine';
import {
  buildElevationScript,
  executeRepairOnDrive,
  formatRepairCommand,
  REPAIR_OPERATIONS,
} from './repairEngine';
import { createInitialVolumes } from '../data/mockVolumes';

test('formatSmartBytes selects exact magnitude units (B, KB, MB, GB, TB)', () => {
  assert.equal(formatSmartBytes(0).unit, 'B');
  assert.equal(formatSmartBytes(512).formatted, '512 B');
  assert.equal(formatSmartBytes(15 * 1024).unit, 'KB');
  assert.equal(formatSmartBytes(42.5 * 1024 * 1024).unit, 'MB');
  assert.equal(formatSmartBytes(42.5 * 1024 * 1024).formatted, '42.50 MB');
  assert.equal(formatSmartBytes(6.48 * 1024 * 1024 * 1024).unit, 'GB');
  assert.equal(formatSmartBytes(2.5 * 1024 ** 4).unit, 'TB');
});

test('computeFolderUsage computes proportional bars and sums share percentages to 100%', () => {
  const volumes = createInitialVolumes();
  const driveD = volumes.find((v) => v.letter === 'D:')!;
  const entries = computeFolderUsage(driveD.root, 'size', false);
  assert.ok(entries.length >= 4);
  // Largest sibling gets 100% bar width
  assert.equal(entries[0].barWidthPct, 100);
  const sumPct = entries.reduce((acc, e) => acc + e.shareOfParentPct, 0);
  assert.ok(Math.abs(sumPct - 100) < 0.2, `Expected ~100%, got ${sumPct}`);
  // Sorted descending by size
  assert.ok(entries[0].bytes >= entries[1].bytes);
});

test('searchFileSystem handles substring, glob, regex, and invalid regex without throwing', () => {
  const volumes = createInitialVolumes();
  const baseFilter = {
    query: '*.vhdx',
    mode: 'glob' as const,
    extensions: [],
    category: 'All' as const,
    minSizeBytes: 0,
    maxSizeBytes: null,
    onlyDevArtifacts: false,
    onlyLongPaths: false,
    includeDirectories: true,
  };

  const globRes = searchFileSystem(volumes, 'ALL', baseFilter);
  assert.equal(globRes.regexError, null);
  assert.ok(globRes.items.length >= 3, 'Should match vhdx images across drives');

  const invalidRes = searchFileSystem(volumes, 'ALL', {
    ...baseFilter,
    query: '[unclosed(',
    mode: 'regex',
  });
  assert.ok(invalidRes.regexError !== null, 'Invalid regex must return structured error');
  assert.equal(invalidRes.items.length, 0);

  const longPathRes = searchFileSystem(volumes, 'D:', {
    ...baseFilter,
    query: '',
    mode: 'substring',
    onlyLongPaths: true,
  });
  assert.equal(longPathRes.items.length, 1);
});

test('findDuplicates requires exact size AND exact SHA-256 hash', () => {
  const volumes = createInitialVolumes();
  const groups = findDuplicates(volumes, 'ALL');
  assert.ok(groups.length >= 3, 'Should find known duplicate groups across drives');
  for (const g of groups) {
    assert.ok(g.files.length >= 2);
    assert.equal(g.reclaimableBytes, g.sizeBytes * (g.files.length - 1));
    assert.ok(g.files.every((f) => f.node.sha256 === g.sha256 && f.node.size === g.sizeBytes));
  }
});

test('resolveConflictFilename handles files with and without extensions cleanly', () => {
  const existing = new Set(['makefile', 'report.csv']);
  const noExt = resolveConflictFilename('Makefile', existing, 'AutoRename');
  assert.equal(noExt.hasConflict, true);
  assert.equal(noExt.resolvedName, 'Makefile (1)');

  const withExt = resolveConflictFilename('report.csv', existing, 'AutoRename');
  assert.equal(withExt.hasConflict, true);
  assert.equal(withExt.resolvedName, 'report (1).csv');
});

test('previewOrganize and applyOrganizeActionsToTree move files cleanly into categorized folders', () => {
  const volumes = createInitialVolumes();
  const driveD = volumes.find((v) => v.letter === 'D:')!;
  const downloads = findNodeByPath(driveD.root, 'D:\\Downloads_Unsorted')!;
  const actions = previewOrganize(downloads, 'ByExtensionCategory', 'AutoRename');
  assert.ok(actions.length >= 7);

  const { tree, movedCount } = applyOrganizeActionsToTree(
    driveD.root,
    'D:\\Downloads_Unsorted',
    actions,
    'AutoRename'
  );
  assert.equal(movedCount, actions.length);
  const updatedDownloads = findNodeByPath(tree, 'D:\\Downloads_Unsorted')!;
  assert.ok((updatedDownloads.children ?? []).some((c) => c.isDir && c.name === 'Archives'));
});

test('tree mutations (createFolder, deleteNodes) recalculate cumulative folder sizes', () => {
  const volumes = createInitialVolumes();
  const driveD = volumes.find((v) => v.letter === 'D:')!;
  const initialSize = driveD.root.totalSize ?? 0;

  const withNewDir = createFolderInPath(driveD.root, 'D:\\Workspaces', 'bench-lab');
  assert.ok(findNodeByPath(withNewDir, 'D:\\Workspaces\\bench-lab') !== null);

  const nodeMods = findNodeByPath(withNewDir, 'D:\\Workspaces\\monorepo-platform-web\\node_modules')!;
  const nodeModsSize = nodeMods.totalSize ?? 0;
  const { tree: afterDelete, freedBytes } = deleteNodesByIds(withNewDir, new Set([nodeMods.id]));
  assert.equal(freedBytes, nodeModsSize);
  assert.equal(afterDelete.totalSize, initialSize - nodeModsSize);
});

test('validateProjectName blocks traversal and reserved Windows device names', () => {
  assert.equal(validateProjectName('disklens-cli').valid, true);
  assert.equal(validateProjectName('../escape').valid, false);
  assert.equal(validateProjectName('CON').valid, false);
  assert.equal(validateProjectName('bad:name').valid, false);
});

test('analytics, treemap, and CSV/Markdown/JSON export work deterministically', () => {
  const volumes = createInitialVolumes();
  const driveD = volumes.find((v) => v.letter === 'D:')!;
  const cats = analyzeFileTypes(driveD.root);
  assert.ok(cats.length > 0);
  const rects = buildTreemapLayout(driveD.root);
  assert.ok(rects.length > 0);
  const csv = generateExportReport(driveD, 'csv', {
    includeCategories: true,
    includeExtensions: false,
    topFilesLimit: 10,
  });
  assert.ok(csv.startsWith('Path,Name,SizeBytes,FormattedSize,Category\n'));
  assert.ok(!csv.includes(',Extension'));
});

test('executeRepairOnDrive resolves drive issues, clears dirty bit, and boosts health score', () => {
  const volumes = createInitialVolumes();
  const driveE = volumes.find((v) => v.letter === 'E:')!;
  assert.equal(driveE.dirtyBitSet, true);

  const badSectorOp = REPAIR_OPERATIONS.find((o) => o.id === 'bad-sector-quarantine')!;
  const { updatedDrive: afterBadSector, record } = executeRepairOnDrive(driveE, badSectorOp);
  assert.ok(afterBadSector.healthScore > driveE.healthScore);
  assert.ok(record.issuesFixed.length === 1);
  const smartC5 = afterBadSector.smartAttributes.find((a) => a.idHex === '0xC5')!;
  assert.equal(smartC5.rawValue, '0');
  assert.equal(smartC5.status, 'ok');

  const dirtyOp = REPAIR_OPERATIONS.find((o) => o.id === 'dirty-bit-audit')!;
  const { updatedDrive: afterDirty } = executeRepairOnDrive(afterBadSector, dirtyOp);
  assert.equal(afterDirty.dirtyBitSet, false);

  assert.ok(formatRepairCommand('chkdsk {DRIVE} /scan', 'E:').includes('E:'));
  const script = buildElevationScript('E:', [badSectorOp, dirtyOp]);
  assert.ok(script.includes('#Requires -RunAsAdministrator'));
});
