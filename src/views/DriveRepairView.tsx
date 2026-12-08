import React, { useMemo, useState } from 'react';
import {
  ShieldCheck,
  AlertTriangle,
  Play,
  Copy,
  Check,
  Download,
  Terminal,
  Cpu,
  CheckCircle2,
  HardDrive,
} from 'lucide-react';
import type {
  RepairCategory,
  RepairExecutionRecord,
  RepairOperation,
  VolumeDrive,
} from '../types/filesystem';
import {
  buildElevationScript,
  formatRepairCommand,
  REPAIR_CATEGORY_META,
  REPAIR_OPERATIONS,
} from '../engine/repairEngine';
import { formatBytes } from '../engine/fsEngine';

interface DriveRepairViewProps {
  volumes: VolumeDrive[];
  activeDrive: VolumeDrive;
  onSelectDrive: (letter: string) => void;
  onRunRepair: (driveLetter: string, operation: RepairOperation) => RepairExecutionRecord;
  repairHistory: RepairExecutionRecord[];
}

export const DriveRepairView: React.FC<DriveRepairViewProps> = ({
  volumes,
  activeDrive,
  onSelectDrive,
  onRunRepair,
  repairHistory,
}) => {
  const [categoryFilter, setCategoryFilter] = useState<RepairCategory | 'all'>('all');
  const [selectedOpId, setSelectedOpId] = useState<string>(REPAIR_OPERATIONS[0].id);
  const [copiedId, setCopiedId] = useState<string | null>(null);
  const [scriptCopied, setScriptCopied] = useState(false);

  const openIssues = useMemo(
    () => activeDrive.issues.filter((i) => !i.repaired),
    [activeDrive.issues]
  );

  const visibleOps = useMemo(() => {
    return REPAIR_OPERATIONS.filter((op) => {
      if (categoryFilter !== 'all' && op.category !== categoryFilter) return false;
      return true;
    });
  }, [categoryFilter]);

  const driveHistory = useMemo(
    () => repairHistory.filter((r) => r.driveLetter === activeDrive.letter),
    [repairHistory, activeDrive.letter]
  );

  const latestRecord = driveHistory[0] ?? null;

  const recommendedOps = useMemo(() => {
    const neededIds = new Set(openIssues.map((i) => i.repairOperationId));
    return REPAIR_OPERATIONS.filter((o) => neededIds.has(o.id));
  }, [openIssues]);

  const elevationScript = useMemo(() => {
    const opsToExport =
      recommendedOps.length > 0
        ? recommendedOps
        : REPAIR_OPERATIONS.filter((o) => o.id === selectedOpId);
    return buildElevationScript(activeDrive.letter, opsToExport);
  }, [activeDrive.letter, recommendedOps, selectedOpId]);

  const handleCopyCommand = async (id: string, cmd: string) => {
    try {
      await navigator.clipboard.writeText(cmd);
      setCopiedId(id);
      setTimeout(() => setCopiedId(null), 1600);
    } catch {
      // Ignore clipboard failure in restricted contexts
    }
  };

  const handleDownloadScript = () => {
    const blob = new Blob([elevationScript], { type: 'text/plain;charset=utf-8' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `DiskLens_Repair_${activeDrive.letter.replace(':', '')}.ps1`;
    a.click();
    URL.revokeObjectURL(url);
  };

  const handleCopyScript = async () => {
    try {
      await navigator.clipboard.writeText(elevationScript);
      setScriptCopied(true);
      setTimeout(() => setScriptCopied(false), 1600);
    } catch {
      // Ignore
    }
  };

  const handleRepairAllOpen = () => {
    for (const op of recommendedOps) {
      onRunRepair(activeDrive.letter, op);
    }
  };

  const healthColor =
    activeDrive.healthScore >= 90
      ? 'text-emerald-600 dark:text-emerald-400'
      : activeDrive.healthScore >= 75
        ? 'text-amber-600 dark:text-amber-400'
        : 'text-red-600 dark:text-red-400';

  return (
    <div className="flex flex-col gap-4 pb-6">
      {/* Top Drive Selector & Health Telemetry Strip */}
      <div className="bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg p-4 space-y-4">
        <div className="flex flex-wrap items-center justify-between gap-3">
          <div className="flex flex-wrap items-center gap-2">
            {volumes.map((v) => {
              const count = v.issues.filter((i) => !i.repaired).length;
              const selected = v.letter === activeDrive.letter;
              return (
                <button
                  key={v.id}
                  type="button"
                  onClick={() => onSelectDrive(v.letter)}
                  className={`inline-flex items-center gap-2 px-3 py-1.5 rounded-md text-[12.5px] font-medium border transition-colors whitespace-nowrap ${
                    selected
                      ? 'bg-blue-600 text-white border-blue-600'
                      : 'bg-slate-50 dark:bg-[#161D2A] text-slate-700 dark:text-slate-300 border-slate-200 dark:border-[#263246] hover:border-slate-400'
                  }`}
                >
                  <HardDrive className="w-3.5 h-3.5" />
                  <span className="font-mono font-semibold">{v.letter}</span>
                  <span>{v.label}</span>
                  {count > 0 && (
                    <span
                      className={`font-mono text-[11px] font-semibold ${
                        selected ? 'text-amber-200' : 'text-amber-600 dark:text-amber-400'
                      }`}
                    >
                      ({count})
                    </span>
                  )}
                </button>
              );
            })}
          </div>

          {recommendedOps.length > 0 && (
            <button
              type="button"
              onClick={handleRepairAllOpen}
              className="inline-flex items-center gap-1.5 px-3.5 py-2 rounded-md text-[12.5px] font-semibold bg-amber-600 hover:bg-amber-500 text-white transition-colors whitespace-nowrap"
            >
              <Play className="w-3.5 h-3.5" />
              <span>Auto-Repair All ({openIssues.length} Issues)</span>
            </button>
          )}
        </div>

        {/* 5-metric Hardware & Filesystem Health Grid */}
        <div className="grid grid-cols-2 sm:grid-cols-3 lg:grid-cols-5 gap-3 pt-3 border-t border-slate-200 dark:border-[#1E2634]">
          <div>
            <div className="text-[11px] text-slate-500 dark:text-slate-400">Volume Health Score</div>
            <div className={`mt-0.5 text-[20px] font-mono tabular-nums font-bold ${healthColor}`} data-testid="drive-health-score">
              {activeDrive.healthScore}%
            </div>
            <div className="text-[11px] text-slate-500 dark:text-slate-400 truncate">
              {activeDrive.model}
            </div>
          </div>

          <div>
            <div className="text-[11px] text-slate-500 dark:text-slate-400">NTFS Dirty Bit</div>
            <div
              className={`mt-0.5 text-[16px] font-mono font-semibold ${
                activeDrive.dirtyBitSet
                  ? 'text-red-600 dark:text-red-400'
                  : 'text-emerald-600 dark:text-emerald-400'
              }`}
              data-testid="drive-dirty-bit"
            >
              {activeDrive.dirtyBitSet ? 'FLAGGED' : 'CLEAN'}
            </div>
            <div className="text-[11px] text-slate-500 dark:text-slate-400">
              {activeDrive.fileSystem} · {activeDrive.busType}
            </div>
          </div>

          <div>
            <div className="text-[11px] text-slate-500 dark:text-slate-400">$MFT Fragmentation</div>
            <div className="mt-0.5 text-[16px] font-mono tabular-nums font-semibold text-slate-900 dark:text-slate-100">
              {activeDrive.mftFragmentationPct}%
            </div>
            <div className="text-[11px] text-slate-500 dark:text-slate-400">
              {activeDrive.mftFragmentationPct > 15 ? 'Recommended: compact' : 'Nominal'}
            </div>
          </div>

          <div>
            <div className="text-[11px] text-slate-500 dark:text-slate-400">$UsnJrnl Allocation</div>
            <div className="mt-0.5 text-[16px] font-mono tabular-nums font-semibold text-slate-900 dark:text-slate-100">
              {formatBytes(activeDrive.usnJournalBytes)}
            </div>
            <div className="text-[11px] text-slate-500 dark:text-slate-400">
              Target ring: 64 MB
            </div>
          </div>

          <div>
            <div className="text-[11px] text-slate-500 dark:text-slate-400">Thermal / Wear</div>
            <div className="mt-0.5 text-[16px] font-mono tabular-nums font-semibold text-slate-900 dark:text-slate-100">
              {activeDrive.temperatureC !== null ? `${activeDrive.temperatureC} °C` : 'N/A'}
              {activeDrive.wearPercent !== null ? ` · ${activeDrive.wearPercent}%` : ''}
            </div>
            <div className="text-[11px] text-slate-500 dark:text-slate-400">
              {openIssues.length === 0 ? '0 open diagnostics' : `${openIssues.length} open diagnostic(s)`}
            </div>
          </div>
        </div>
      </div>

      {/* Detected Volume Diagnostics Panel */}
      {activeDrive.issues.length > 0 && (
        <div className="bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg overflow-hidden">
          <div className="px-4 py-2.5 border-b border-slate-200 dark:border-[#1E2634] bg-slate-50/70 dark:bg-[#0E131B] flex items-center justify-between">
            <h2 className="text-[13px] font-semibold text-slate-900 dark:text-slate-100">
              Active Diagnostics on {activeDrive.letter} ({openIssues.length} open · {activeDrive.issues.length - openIssues.length} repaired)
            </h2>
          </div>

          <div className="divide-y divide-slate-100 dark:divide-[#192130]">
            {activeDrive.issues.map((issue) => {
              const matchingOp = REPAIR_OPERATIONS.find((o) => o.id === issue.repairOperationId);
              return (
                <div
                  key={issue.id}
                  className="flex flex-wrap items-center justify-between gap-3 px-4 py-3 text-[12.5px]"
                >
                  <div className="flex items-start gap-2.5 min-w-0 flex-1">
                    {issue.repaired ? (
                      <CheckCircle2 className="w-4 h-4 text-emerald-500 mt-0.5 shrink-0" />
                    ) : (
                      <AlertTriangle
                        className={`w-4 h-4 mt-0.5 shrink-0 ${
                          issue.severity === 'critical' ? 'text-red-500' : 'text-amber-500'
                        }`}
                      />
                    )}
                    <div className="min-w-0">
                      <div className="flex flex-wrap items-center gap-2">
                        <span
                          className={`font-semibold ${
                            issue.repaired
                              ? 'line-through text-slate-400 dark:text-slate-500'
                              : 'text-slate-900 dark:text-slate-100'
                          }`}
                        >
                          {issue.title}
                        </span>
                        <span className="font-mono text-[11px] text-slate-400 dark:text-slate-500">
                          {issue.repaired ? 'REPAIRED' : issue.severity.toUpperCase()}
                        </span>
                      </div>
                      <p className="text-[12px] text-slate-500 dark:text-slate-400 mt-0.5">
                        {issue.detail}
                      </p>
                    </div>
                  </div>

                  {!issue.repaired && matchingOp && (
                    <button
                      type="button"
                      onClick={() => {
                        setSelectedOpId(matchingOp.id);
                        onRunRepair(activeDrive.letter, matchingOp);
                      }}
                      className="inline-flex items-center gap-1.5 px-3 py-1.5 rounded-md text-[12px] font-medium bg-blue-600 hover:bg-blue-500 text-white whitespace-nowrap shrink-0"
                    >
                      <Play className="w-3 h-3" />
                      <span>Run Fix</span>
                    </button>
                  )}
                </div>
              );
            })}
          </div>
        </div>
      )}

      {/* Main Split: Advanced Repair Catalog (Left) + Live Console & SMART / Script (Right) */}
      <div className="grid grid-cols-1 xl:grid-cols-12 gap-4 items-start">
        {/* Left: All 15 Windows-Missing Repair Utilities */}
        <div className="xl:col-span-7 space-y-3">
          {/* Category Filter Tabs */}
          <div className="inline-flex flex-wrap items-center gap-1 p-1 rounded-md bg-slate-100 dark:bg-[#141B26] border border-slate-200 dark:border-[#222C3D]">
            <button
              type="button"
              onClick={() => setCategoryFilter('all')}
              className={`px-2.5 py-1.5 rounded text-[12px] font-medium transition-colors whitespace-nowrap ${
                categoryFilter === 'all'
                  ? 'bg-white dark:bg-[#212C3E] text-slate-900 dark:text-white shadow-xs'
                  : 'text-slate-600 dark:text-slate-400 hover:text-slate-900 dark:hover:text-slate-200'
              }`}
            >
              All ({REPAIR_OPERATIONS.length})
            </button>
            {(
              [
                ['ntfs_mft', 'NTFS & MFT'],
                ['partition_boot', 'Partition & Boot'],
                ['physical_smart', 'NVMe & SMART'],
                ['windows_stack', 'Windows Stack'],
              ] as const
            ).map(([cat, shortLabel]) => (
              <button
                key={cat}
                type="button"
                onClick={() => setCategoryFilter(cat)}
                className={`px-2.5 py-1.5 rounded text-[12px] font-medium transition-colors whitespace-nowrap ${
                  categoryFilter === cat
                    ? 'bg-white dark:bg-[#212C3E] text-slate-900 dark:text-white shadow-xs'
                    : 'text-slate-600 dark:text-slate-400 hover:text-slate-900 dark:hover:text-slate-200'
                }`}
              >
                {shortLabel}
              </button>
            ))}
          </div>

          <div className="space-y-2.5">
            {visibleOps.map((op) => {
              const disabledNetwork = activeDrive.isNetwork && !op.supportsNetwork;
              const cmd = formatRepairCommand(op.cliCommandTemplate, activeDrive.letter);
              const isSelected = selectedOpId === op.id;

              return (
                <div
                  key={op.id}
                  onClick={() => setSelectedOpId(op.id)}
                  className={`p-4 rounded-lg border bg-white dark:bg-[#11161F] transition-colors ${
                    isSelected
                      ? 'border-blue-500/60'
                      : 'border-slate-200 dark:border-[#1F2837] hover:border-slate-300 dark:hover:border-[#2E3B52]'
                  }`}
                >
                  <div className="flex flex-wrap items-start justify-between gap-2">
                    <div className="min-w-0 flex-1">
                      <div className="flex flex-wrap items-center gap-2 text-[11px] font-mono text-slate-500 dark:text-slate-400">
                        <span>{REPAIR_CATEGORY_META[op.category].label}</span>
                        <span aria-hidden="true">·</span>
                        <span>{op.risk}</span>
                        {op.requiresAdmin && (
                          <>
                            <span aria-hidden="true">·</span>
                            <span className="text-amber-600 dark:text-amber-400">Admin Elevated</span>
                          </>
                        )}
                      </div>
                      <h3 className="mt-1 text-[14px] font-semibold text-slate-900 dark:text-slate-100">
                        {op.title}
                      </h3>
                    </div>

                    <div className="flex items-center gap-2 shrink-0">
                      <button
                        type="button"
                        onClick={(e) => {
                          e.stopPropagation();
                          handleCopyCommand(op.id, cmd);
                        }}
                        aria-label={`Copy command for ${op.title}`}
                        className="inline-flex items-center gap-1 px-2.5 py-1.5 rounded-md text-[11.5px] font-medium border border-slate-200 dark:border-[#2A364B] text-slate-600 dark:text-slate-300 hover:bg-slate-100 dark:hover:bg-white/[0.05] whitespace-nowrap"
                      >
                        {copiedId === op.id ? (
                          <Check className="w-3.5 h-3.5 text-emerald-500" />
                        ) : (
                          <Copy className="w-3.5 h-3.5" />
                        )}
                        <span>{copiedId === op.id ? 'Copied' : 'Copy CLI'}</span>
                      </button>

                      <button
                        type="button"
                        disabled={disabledNetwork}
                        onClick={(e) => {
                          e.stopPropagation();
                          setSelectedOpId(op.id);
                          onRunRepair(activeDrive.letter, op);
                        }}
                        className="inline-flex items-center gap-1.5 px-3 py-1.5 rounded-md text-[12px] font-medium bg-blue-600 hover:bg-blue-500 text-white disabled:opacity-40 whitespace-nowrap"
                      >
                        <Play className="w-3.5 h-3.5" />
                        <span>Execute</span>
                      </button>
                    </div>
                  </div>

                  <p className="mt-2 text-[12.5px] text-slate-600 dark:text-slate-300 leading-relaxed">
                    {op.description}
                  </p>

                  <div className="mt-2.5 pt-2.5 border-t border-slate-100 dark:border-[#1A2231] space-y-1 text-[11.5px]">
                    <div className="text-slate-500 dark:text-slate-400">
                      <strong className="text-slate-700 dark:text-slate-300">Gap in Windows UI:</strong>{' '}
                      {op.whyNotInWindowsUI}
                    </div>
                    <div className="font-mono text-[11px] text-slate-500 dark:text-slate-400 truncate">
                      Win32 / IOCTL: <span className="text-slate-700 dark:text-slate-300">{op.win32ApiOrIoctl}</span>
                    </div>
                  </div>
                </div>
              );
            })}
          </div>
        </div>

        {/* Right: Execution Output Console + SMART Registers + Native .ps1 Export */}
        <div className="xl:col-span-5 space-y-4">
          {/* Live Repair Execution Console */}
          <div className="bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg overflow-hidden">
            <div className="px-4 py-2.5 border-b border-slate-200 dark:border-[#1E2634] bg-slate-50/70 dark:bg-[#0E131B] flex items-center justify-between">
              <span className="inline-flex items-center gap-2 text-[12.5px] font-semibold text-slate-900 dark:text-slate-100">
                <Terminal className="w-4 h-4 text-blue-500" />
                <span>Repair Execution Output</span>
              </span>
              {latestRecord && (
                <span className="font-mono tabular-nums text-[11px] text-emerald-600 dark:text-emerald-400">
                  Completed in {latestRecord.durationMs} ms
                </span>
              )}
            </div>

            <div className="p-4 bg-[#0B0E13] text-slate-200 font-mono text-[11.5px] min-h-[190px] max-h-[260px] overflow-y-auto space-y-1.5" data-testid="repair-console">
              {latestRecord ? (
                <>
                  <div className="text-blue-400">
                    $ {latestRecord.commandUsed}
                  </div>
                  {latestRecord.logs.map((line, idx) => (
                    <div key={idx} className="text-slate-300">
                      <span className="text-slate-500">[{String(idx + 1).padStart(2, '0')}]</span> {line}
                    </div>
                  ))}
                  {latestRecord.issuesFixed.length > 0 && (
                    <div className="pt-2 text-emerald-400 font-semibold">
                      Resolved: {latestRecord.issuesFixed.join('; ')}
                    </div>
                  )}
                </>
              ) : (
                <div className="text-slate-400">
                  Select any repair operation on the left and click Execute to run low-level diagnostics and repair on {activeDrive.letter}.
                </div>
              )}
            </div>
          </div>

          {/* SMART / NVMe Hardware Registers */}
          <div className="bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg overflow-hidden">
            <div className="px-4 py-2.5 border-b border-slate-200 dark:border-[#1E2634] bg-slate-50/70 dark:bg-[#0E131B] flex items-center justify-between">
              <span className="inline-flex items-center gap-2 text-[12.5px] font-semibold text-slate-900 dark:text-slate-100">
                <Cpu className="w-4 h-4 text-slate-500" />
                <span>Hardware SMART / NVMe Telemetry ({activeDrive.letter})</span>
              </span>
            </div>

            {activeDrive.smartAttributes.length === 0 ? (
              <div className="p-4 text-[12px] text-slate-500">
                SMART hardware registers are unavailable for browser-mounted local directories.
              </div>
            ) : (
              <table className="w-full text-left border-collapse text-[12px]">
                <thead className="border-b border-slate-200 dark:border-[#1E2634] text-[11px] text-slate-500 dark:text-slate-400">
                  <tr>
                    <th className="py-2 px-3">ID</th>
                    <th className="py-2 px-2">Attribute</th>
                    <th className="py-2 px-2 text-right">Raw</th>
                    <th className="py-2 px-3 text-right">State</th>
                  </tr>
                </thead>
                <tbody className="divide-y divide-slate-100 dark:divide-[#192130] font-mono tabular-nums">
                  {activeDrive.smartAttributes.map((attr) => (
                    <tr key={attr.idHex}>
                      <td className="py-2 px-3 text-slate-500">{attr.idHex}</td>
                      <td className="py-2 px-2 font-sans text-slate-800 dark:text-slate-200">
                        {attr.name}
                      </td>
                      <td className="py-2 px-2 text-right font-semibold text-slate-900 dark:text-slate-100">
                        {attr.rawValue}
                      </td>
                      <td
                        className={`py-2 px-3 text-right font-semibold ${
                          attr.status === 'critical'
                            ? 'text-red-600 dark:text-red-400'
                            : attr.status === 'warning'
                              ? 'text-amber-600 dark:text-amber-400'
                              : 'text-emerald-600 dark:text-emerald-400'
                        }`}
                      >
                        {attr.status.toUpperCase()}
                      </td>
                    </tr>
                  ))}
                </tbody>
              </table>
            )}
          </div>

          {/* Native Windows PowerShell Elevation Script Generator */}
          <div className="bg-white dark:bg-[#11161F] border border-slate-200 dark:border-[#1F2837] rounded-lg overflow-hidden">
            <div className="px-4 py-2.5 border-b border-slate-200 dark:border-[#1E2634] bg-slate-50/70 dark:bg-[#0E131B] flex items-center justify-between gap-2">
              <span className="inline-flex items-center gap-2 text-[12.5px] font-semibold text-slate-900 dark:text-slate-100">
                <ShieldCheck className="w-4 h-4 text-emerald-500" />
                <span>Windows Admin Elevation Script (.ps1)</span>
              </span>
              <div className="flex items-center gap-1.5">
                <button
                  type="button"
                  onClick={handleCopyScript}
                  className="px-2.5 py-1 rounded text-[11.5px] font-medium border border-slate-200 dark:border-[#2A364B] text-slate-600 dark:text-slate-300 hover:bg-slate-100 dark:hover:bg-white/[0.05] whitespace-nowrap"
                >
                  {scriptCopied ? 'Copied' : 'Copy'}
                </button>
                <button
                  type="button"
                  onClick={handleDownloadScript}
                  className="inline-flex items-center gap-1 px-2.5 py-1 rounded text-[11.5px] font-medium bg-blue-600 hover:bg-blue-500 text-white whitespace-nowrap"
                >
                  <Download className="w-3 h-3" />
                  <span>Download .ps1</span>
                </button>
              </div>
            </div>
            <pre className="p-3.5 bg-[#0B0E13] text-slate-300 font-mono text-[11px] overflow-auto max-h-56 whitespace-pre">
              {elevationScript}
            </pre>
          </div>
        </div>
      </div>
    </div>
  );
};
