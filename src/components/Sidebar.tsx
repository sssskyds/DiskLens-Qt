import React from 'react';
import {
  FolderKanban,
  PieChart,
  Search,
  Wrench,
  Gauge,
  HardDrive,
  Network,
  FolderOpen,
  AlertTriangle,
  X,
} from 'lucide-react';
import type { VolumeDrive } from '../types/filesystem';
import { formatBytes } from '../engine/fsEngine';

export type WorkspaceTab = 'explorer' | 'analytics' | 'search' | 'repair' | 'benchmark';

interface SidebarProps {
  activeTab: WorkspaceTab;
  onSelectTab: (tab: WorkspaceTab) => void;
  volumes: VolumeDrive[];
  activeDriveLetter: string;
  onSelectDrive: (letter: string) => void;
  onMountLocalFolder: () => void;
  localMountSupported: boolean;
  mobileOpen: boolean;
  onCloseMobile: () => void;
}

const NAV_ITEMS: Array<{
  id: WorkspaceTab;
  label: string;
  shortcut: string;
  icon: React.ComponentType<{ className?: string }>;
}> = [
  { id: 'explorer', label: 'File Manager', shortcut: '1', icon: FolderKanban },
  { id: 'analytics', label: 'Storage Analytics', shortcut: '2', icon: PieChart },
  { id: 'search', label: 'Search & Automate', shortcut: '3', icon: Search },
  { id: 'repair', label: 'Drive Repair', shortcut: '4', icon: Wrench },
  { id: 'benchmark', label: 'Speed Engine', shortcut: '5', icon: Gauge },
];

export const Sidebar: React.FC<SidebarProps> = ({
  activeTab,
  onSelectTab,
  volumes,
  activeDriveLetter,
  onSelectDrive,
  onMountLocalFolder,
  localMountSupported,
  mobileOpen,
  onCloseMobile,
}) => {
  const totalOpenIssues = volumes.reduce(
    (sum, v) => sum + v.issues.filter((i) => !i.repaired).length,
    0
  );

  const sidebarContent = (
    <div className="flex h-full flex-col bg-white dark:bg-[#10151E] border-r border-slate-200 dark:border-[#1E2634] select-none">
      {/* Brand header */}
      <div className="flex items-center justify-between h-14 px-5 border-b border-slate-200 dark:border-[#1E2634] shrink-0">
        <span className="text-[16px] font-bold tracking-tight text-slate-900 dark:text-slate-50 whitespace-nowrap">
          DiskLens Pro
        </span>
        <button
          type="button"
          onClick={onCloseMobile}
          aria-label="Close navigation menu"
          className="lg:hidden p-1.5 rounded-md text-slate-500 hover:text-slate-900 dark:text-slate-400 dark:hover:text-white"
        >
          <X className="w-4 h-4" />
        </button>
      </div>

      {/* Primary navigation */}
      <nav aria-label="Workspace modules" className="px-3 pt-4 pb-3 space-y-0.5">
        {NAV_ITEMS.map((item) => {
          const Icon = item.icon;
          const active = activeTab === item.id;
          return (
            <button
              key={item.id}
              type="button"
              onClick={() => {
                onSelectTab(item.id);
                onCloseMobile();
              }}
              aria-current={active ? 'page' : undefined}
              className={`w-full flex items-center justify-between px-3 py-2 rounded-md text-[13px] font-medium transition-colors whitespace-nowrap ${
                active
                  ? 'bg-blue-600/12 text-blue-700 dark:bg-blue-500/15 dark:text-blue-300'
                  : 'text-slate-600 dark:text-slate-400 hover:bg-slate-100 dark:hover:bg-white/[0.04] hover:text-slate-900 dark:hover:text-slate-100'
              }`}
            >
              <span className="flex items-center gap-2.5 min-w-0">
                <Icon className="w-4 h-4 shrink-0" />
                <span className="truncate">{item.label}</span>
              </span>
              {item.id === 'repair' && totalOpenIssues > 0 ? (
                <span className="font-mono tabular-nums text-[11px] font-semibold text-amber-600 dark:text-amber-400">
                  {totalOpenIssues}
                </span>
              ) : (
                <span className="font-mono text-[11px] text-slate-400 dark:text-slate-600">
                  Alt+{item.shortcut}
                </span>
              )}
            </button>
          );
        })}
      </nav>

      <div className="mx-4 my-2 border-t border-slate-200 dark:border-[#1E2634]" />

      {/* Volumes section */}
      <div className="flex-1 overflow-y-auto px-3 py-2">
        <div className="flex items-center justify-between px-2 mb-2">
          <span className="text-[12px] font-semibold text-slate-500 dark:text-slate-400">
            Mounted Volumes
          </span>
          <span className="font-mono tabular-nums text-[11px] text-slate-400 dark:text-slate-500">
            {volumes.length}
          </span>
        </div>

        <div className="space-y-1.5">
          {volumes.map((vol) => {
            const pct = Math.min(100, Math.round((vol.usedBytes / Math.max(1, vol.capacityBytes)) * 100));
            const openIssues = vol.issues.filter((i) => !i.repaired).length;
            const selected = vol.letter === activeDriveLetter;
            const barColor =
              pct >= 88
                ? 'bg-red-500'
                : pct >= 70
                  ? 'bg-amber-500'
                  : 'bg-blue-500';

            return (
              <button
                key={vol.id}
                type="button"
                onClick={() => {
                  onSelectDrive(vol.letter);
                  onCloseMobile();
                }}
                aria-label={`Select volume ${vol.letter} ${vol.label}`}
                className={`w-full text-left px-2.5 py-2 rounded-md border transition-colors ${
                  selected
                    ? 'bg-slate-100/90 dark:bg-[#172030] border-blue-500/40'
                    : 'bg-transparent border-transparent hover:bg-slate-50 dark:hover:bg-white/[0.03]'
                }`}
              >
                <div className="flex items-center justify-between gap-2">
                  <div className="flex items-center gap-2 min-w-0">
                    {vol.isNetwork ? (
                      <Network className="w-3.5 h-3.5 text-slate-500 dark:text-slate-400 shrink-0" />
                    ) : vol.isRealLocalMount ? (
                      <FolderOpen className="w-3.5 h-3.5 text-emerald-500 shrink-0" />
                    ) : (
                      <HardDrive className="w-3.5 h-3.5 text-slate-500 dark:text-slate-400 shrink-0" />
                    )}
                    <span className="font-mono text-[12px] font-semibold text-slate-900 dark:text-slate-100 shrink-0">
                      {vol.letter}
                    </span>
                    <span className="text-[12px] text-slate-600 dark:text-slate-300 truncate">
                      {vol.label}
                    </span>
                  </div>
                  {openIssues > 0 && (
                    <span
                      title={`${openIssues} repairable issue(s)`}
                      className="flex items-center gap-0.5 text-[11px] font-mono tabular-nums text-amber-600 dark:text-amber-400 shrink-0"
                    >
                      <AlertTriangle className="w-3 h-3" />
                      {openIssues}
                    </span>
                  )}
                </div>

                {/* Usage bar */}
                <div className="mt-1.5 h-1.5 w-full rounded-full bg-slate-200 dark:bg-[#1E2634] overflow-hidden">
                  <div
                    className={`h-full rounded-full ${barColor}`}
                    style={{ width: `${pct}%` }}
                  />
                </div>

                <div className="mt-1 flex items-center justify-between text-[11px] font-mono tabular-nums text-slate-500 dark:text-slate-400">
                  <span>{formatBytes(vol.usedBytes)} / {formatBytes(vol.capacityBytes)}</span>
                  <span>{pct}%</span>
                </div>
              </button>
            );
          })}
        </div>
      </div>

      {/* Bottom local mount action */}
      <div className="p-3 border-t border-slate-200 dark:border-[#1E2634] shrink-0">
        <button
          type="button"
          onClick={onMountLocalFolder}
          disabled={!localMountSupported}
          title={
            localMountSupported
              ? 'Open a real local directory from your computer using the File System Access API'
              : 'Requires desktop Chrome or Edge with File System Access API'
          }
          className="w-full flex items-center justify-center gap-2 px-3 py-2 rounded-md text-[12px] font-medium border border-slate-200 dark:border-[#263142] text-slate-700 dark:text-slate-200 hover:bg-slate-100 dark:hover:bg-white/[0.04] disabled:opacity-45 disabled:cursor-not-allowed transition-colors whitespace-nowrap"
        >
          <FolderOpen className="w-3.5 h-3.5 shrink-0" />
          <span>Inspect Local Folder</span>
        </button>
      </div>
    </div>
  );

  return (
    <>
      {/* Desktop persistent sidebar */}
      <aside className="hidden lg:block w-[248px] shrink-0 h-screen sticky top-0">
        {sidebarContent}
      </aside>

      {/* Mobile slide-over drawer */}
      {mobileOpen && (
        <div className="fixed inset-0 z-50 lg:hidden flex">
          <div
            className="fixed inset-0 bg-black/60"
            onClick={onCloseMobile}
            aria-hidden="true"
          />
          <aside className="relative w-[264px] max-w-[85vw] h-full z-10">
            {sidebarContent}
          </aside>
        </div>
      )}
    </>
  );
};
