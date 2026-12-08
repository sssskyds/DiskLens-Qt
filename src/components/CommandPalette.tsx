import React, { useEffect, useMemo, useRef, useState } from 'react';
import { Search, FolderKanban, Wrench, BarChart3, Columns2, HardDrive, X } from 'lucide-react';
import type { VolumeDrive } from '../types/filesystem';
import type { WorkspaceTab } from './Sidebar';

interface CommandPaletteProps {
  open: boolean;
  onClose: () => void;
  volumes: VolumeDrive[];
  analyzeStorageEnabled: boolean;
  dualPaneEnabled: boolean;
  onNavigateTab: (tab: WorkspaceTab) => void;
  onSelectDrive: (letter: string) => void;
  onToggleAnalyzeStorage: () => void;
  onToggleDualPane: () => void;
}

interface PaletteItem {
  id: string;
  label: string;
  group: string;
  hint: string;
  icon: React.ComponentType<{ className?: string }>;
  action: () => void;
}

export const CommandPalette: React.FC<CommandPaletteProps> = ({
  open,
  onClose,
  volumes,
  analyzeStorageEnabled,
  dualPaneEnabled,
  onNavigateTab,
  onSelectDrive,
  onToggleAnalyzeStorage,
  onToggleDualPane,
}) => {
  const [query, setQuery] = useState('');
  const inputRef = useRef<HTMLInputElement>(null);

  useEffect(() => {
    if (open) {
      setQuery('');
      setTimeout(() => inputRef.current?.focus(), 20);
    }
  }, [open]);

  const items = useMemo<PaletteItem[]>(() => {
    const base: PaletteItem[] = [
      {
        id: 'toggle-storage',
        label: analyzeStorageEnabled
          ? 'Disable Folder Storage Usage Bars'
          : 'Enable Folder Storage Usage Analysis Mode',
        group: 'File Manager Modes',
        hint: 'Alt+S',
        icon: BarChart3,
        action: onToggleAnalyzeStorage,
      },
      {
        id: 'toggle-dual',
        label: dualPaneEnabled ? 'Switch to Single-Pane Explorer' : 'Enable Dual-Pane Split Explorer',
        group: 'File Manager Modes',
        hint: 'Alt+D',
        icon: Columns2,
        action: onToggleDualPane,
      },
      {
        id: 'go-explorer',
        label: 'Open Developer File Manager',
        group: 'Navigation',
        hint: 'Alt+1',
        icon: FolderKanban,
        action: () => onNavigateTab('explorer'),
      },
      {
        id: 'go-analytics',
        label: 'Open Storage Analytics (Treemap, File Types, Duplicates)',
        group: 'Navigation',
        hint: 'Alt+2',
        icon: BarChart3,
        action: () => onNavigateTab('analytics'),
      },
      {
        id: 'go-search',
        label: 'Open Instant Index Search, Organizer & Templates',
        group: 'Navigation',
        hint: 'Alt+3',
        icon: Search,
        action: () => onNavigateTab('search'),
      },
      {
        id: 'go-repair',
        label: 'Open Windows Disk & Drive Repair Suite',
        group: 'Navigation',
        hint: 'Alt+4',
        icon: Wrench,
        action: () => onNavigateTab('repair'),
      },
      {
        id: 'go-bench',
        label: 'Open Raw Windows Speed Engine & Benchmarks',
        group: 'Navigation',
        hint: 'Alt+5',
        icon: Search,
        action: () => onNavigateTab('benchmark'),
      },
    ];

    for (const v of volumes) {
      base.push({
        id: `drive-${v.letter}`,
        label: `Switch Volume to ${v.letter} (${v.label})`,
        group: 'Volumes',
        hint: v.fileSystem,
        icon: HardDrive,
        action: () => {
          onSelectDrive(v.letter);
          onNavigateTab('explorer');
        },
      });
    }
    return base;
  }, [
    volumes,
    analyzeStorageEnabled,
    dualPaneEnabled,
    onToggleAnalyzeStorage,
    onToggleDualPane,
    onNavigateTab,
    onSelectDrive,
  ]);

  const filtered = useMemo(() => {
    const q = query.trim().toLowerCase();
    if (!q) return items;
    return items.filter(
      (i) => i.label.toLowerCase().includes(q) || i.group.toLowerCase().includes(q)
    );
  }, [items, query]);

  if (!open) return null;

  return (
    <div
      className="fixed inset-0 z-50 flex items-start justify-center pt-20 px-4 bg-black/60"
      role="dialog"
      aria-modal="true"
      aria-label="Command palette"
      onClick={onClose}
    >
      <div
        className="w-full max-w-xl rounded-lg bg-white dark:bg-[#131924] border border-slate-200 dark:border-[#253044] shadow-2xl overflow-hidden"
        onClick={(e) => e.stopPropagation()}
      >
        <div className="flex items-center gap-3 px-4 py-3 border-b border-slate-200 dark:border-[#20293A]">
          <Search className="w-4 h-4 text-slate-400 shrink-0" />
          <input
            ref={inputRef}
            type="text"
            value={query}
            onChange={(e) => setQuery(e.target.value)}
            onKeyDown={(e) => {
              if (e.key === 'Escape') onClose();
              if (e.key === 'Enter' && filtered.length > 0) {
                filtered[0].action();
                onClose();
              }
            }}
            placeholder="Jump to drive, toggle storage analysis, open repair tools..."
            className="flex-1 bg-transparent text-[13px] text-slate-900 dark:text-slate-100 placeholder-slate-400 focus:outline-none"
          />
          <button
            type="button"
            onClick={onClose}
            aria-label="Close command palette"
            className="p-1 rounded text-slate-400 hover:text-slate-700 dark:hover:text-slate-200"
          >
            <X className="w-4 h-4" />
          </button>
        </div>

        <div className="max-h-80 overflow-y-auto py-2">
          {filtered.length === 0 ? (
            <div className="px-4 py-8 text-center text-[13px] text-slate-500">
              No matching commands found.
            </div>
          ) : (
            filtered.map((item) => {
              const Icon = item.icon;
              return (
                <button
                  key={item.id}
                  type="button"
                  onClick={() => {
                    item.action();
                    onClose();
                  }}
                  className="w-full flex items-center justify-between gap-3 px-4 py-2.5 text-left hover:bg-slate-100 dark:hover:bg-white/[0.05] transition-colors"
                >
                  <div className="flex items-center gap-3 min-w-0">
                    <Icon className="w-4 h-4 text-slate-500 dark:text-slate-400 shrink-0" />
                    <div className="min-w-0">
                      <div className="text-[13px] font-medium text-slate-900 dark:text-slate-100 truncate">
                        {item.label}
                      </div>
                      <div className="text-[11px] text-slate-500 dark:text-slate-400">
                        {item.group}
                      </div>
                    </div>
                  </div>
                  <span className="font-mono text-[11px] text-slate-400 dark:text-slate-500 shrink-0">
                    {item.hint}
                  </span>
                </button>
              );
            })
          )}
        </div>
      </div>
    </div>
  );
};
