import React from 'react';
import { Menu, Search, Download, Sun, Moon } from 'lucide-react';
import type { VolumeDrive } from '../types/filesystem';
import type { WorkspaceTab } from './Sidebar';

interface TopBarProps {
  activeTab: WorkspaceTab;
  activeDrive: VolumeDrive;
  currentPath: string;
  darkMode: boolean;
  onToggleDarkMode: () => void;
  onOpenCommandPalette: () => void;
  onOpenExport: () => void;
  onOpenMobileMenu: () => void;
}

const TAB_LABELS: Record<WorkspaceTab, string> = {
  explorer: 'File Manager',
  analytics: 'Storage Analytics',
  search: 'Search & Automate',
  repair: 'Disk & Drive Repair',
  benchmark: 'Raw Speed Engine',
};

export const TopBar: React.FC<TopBarProps> = ({
  activeTab,
  activeDrive,
  currentPath,
  darkMode,
  onToggleDarkMode,
  onOpenCommandPalette,
  onOpenExport,
  onOpenMobileMenu,
}) => {
  return (
    <header className="h-14 shrink-0 flex items-center justify-between gap-4 px-4 lg:px-6 bg-white dark:bg-[#10151E] border-b border-slate-200 dark:border-[#1E2634]">
      {/* Left: Mobile menu + contextual breadcrumb */}
      <div className="flex items-center gap-3 min-w-0">
        <button
          type="button"
          onClick={onOpenMobileMenu}
          aria-label="Open navigation menu"
          className="lg:hidden p-2 -ml-2 rounded-md text-slate-600 dark:text-slate-300 hover:bg-slate-100 dark:hover:bg-white/[0.05]"
        >
          <Menu className="w-5 h-5" />
        </button>

        <div className="flex items-center gap-2 text-[13px] min-w-0">
          <span className="font-semibold text-slate-900 dark:text-slate-100 whitespace-nowrap shrink-0">
            {TAB_LABELS[activeTab]}
          </span>
          <span aria-hidden="true" className="text-slate-300 dark:text-slate-700">
            /
          </span>
          <span className="font-mono text-[12px] text-slate-600 dark:text-slate-400 truncate">
            {activeTab === 'explorer' ? currentPath : `${activeDrive.letter} ${activeDrive.label}`}
          </span>
        </div>
      </div>

      {/* Right: Quick Command + Theme + Primary Export Action */}
      <div className="flex items-center gap-2.5 shrink-0">
        <button
          type="button"
          onClick={onOpenCommandPalette}
          aria-label="Open command palette"
          className="hidden sm:flex items-center gap-2 px-3 py-1.5 rounded-md text-[12px] text-slate-600 dark:text-slate-300 bg-slate-100 dark:bg-[#161D2A] border border-slate-200 dark:border-[#242F40] hover:border-slate-300 dark:hover:border-[#334155] transition-colors whitespace-nowrap shrink-0"
        >
          <Search className="w-3.5 h-3.5 text-slate-400" />
          <span>Quick Jump</span>
          <kbd className="ml-1 font-mono text-[11px] text-slate-400 dark:text-slate-500">Ctrl+K</kbd>
        </button>

        <button
          type="button"
          onClick={onToggleDarkMode}
          aria-label={darkMode ? 'Switch to light theme' : 'Switch to dark theme'}
          className="p-2 rounded-md text-slate-600 dark:text-slate-300 hover:bg-slate-100 dark:hover:bg-white/[0.05] transition-colors shrink-0"
        >
          {darkMode ? <Sun className="w-4 h-4" /> : <Moon className="w-4 h-4" />}
        </button>

        <button
          type="button"
          onClick={onOpenExport}
          className="flex items-center gap-1.5 px-3.5 py-1.5 rounded-md text-[12px] font-medium bg-blue-600 hover:bg-blue-500 text-white transition-colors whitespace-nowrap shrink-0"
        >
          <Download className="w-3.5 h-3.5" />
          <span>Export Report</span>
        </button>
      </div>
    </header>
  );
};
