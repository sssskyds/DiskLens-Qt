import React, { useMemo, useState } from 'react';
import { X, Download, Copy, Check } from 'lucide-react';
import type { VolumeDrive } from '../types/filesystem';
import { generateExportReport } from '../engine/fsEngine';

interface ExportModalProps {
  open: boolean;
  onClose: () => void;
  drive: VolumeDrive;
}

export const ExportModal: React.FC<ExportModalProps> = ({ open, onClose, drive }) => {
  const [format, setFormat] = useState<'markdown' | 'csv' | 'json'>('markdown');
  const [includeCategories, setIncludeCategories] = useState(true);
  const [includeExtensions, setIncludeExtensions] = useState(true);
  const [topFilesLimit, setTopFilesLimit] = useState(25);
  const [copied, setCopied] = useState(false);

  const preview = useMemo(
    () =>
      generateExportReport(drive, format, {
        includeCategories,
        includeExtensions,
        topFilesLimit,
      }),
    [drive, format, includeCategories, includeExtensions, topFilesLimit]
  );

  if (!open) return null;

  const handleDownload = () => {
    const ext = format === 'markdown' ? 'md' : format;
    const mime =
      format === 'json'
        ? 'application/json'
        : format === 'csv'
          ? 'text/csv'
          : 'text/markdown';
    const blob = new Blob([preview], { type: `${mime};charset=utf-8` });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `disklens_${drive.letter.replace(':', '')}_report.${ext}`;
    a.click();
    URL.revokeObjectURL(url);
  };

  const handleCopy = async () => {
    try {
      await navigator.clipboard.writeText(preview);
      setCopied(true);
      setTimeout(() => setCopied(false), 1800);
    } catch {
      // Clipboard blocked in non-HTTPS contexts
    }
  };

  return (
    <div
      className="fixed inset-0 z-50 flex items-center justify-center p-4 bg-black/60"
      role="dialog"
      aria-modal="true"
      aria-label="Export storage report"
      onClick={onClose}
    >
      <div
        className="w-full max-w-2xl rounded-lg bg-white dark:bg-[#131924] border border-slate-200 dark:border-[#253044] shadow-2xl overflow-hidden"
        onClick={(e) => e.stopPropagation()}
      >
        <div className="flex items-center justify-between px-5 py-4 border-b border-slate-200 dark:border-[#20293A]">
          <div>
            <h2 className="text-[15px] font-semibold text-slate-900 dark:text-slate-100">
              Export Storage Report — {drive.letter} ({drive.label})
            </h2>
            <p className="text-[12px] text-slate-500 dark:text-slate-400">
              Generate structured storage snapshots for documentation, audits, or CI pipelines.
            </p>
          </div>
          <button
            type="button"
            onClick={onClose}
            aria-label="Close export modal"
            className="p-1.5 rounded text-slate-400 hover:text-slate-700 dark:hover:text-slate-200"
          >
            <X className="w-4 h-4" />
          </button>
        </div>

        <div className="p-5 space-y-4">
          {/* Format selector */}
          <div className="flex flex-wrap items-center justify-between gap-4">
            <div className="flex items-center gap-1 p-1 rounded-md bg-slate-100 dark:bg-[#0D121A] border border-slate-200 dark:border-[#1E2634]">
              {(['markdown', 'csv', 'json'] as const).map((fmt) => (
                <button
                  key={fmt}
                  type="button"
                  onClick={() => setFormat(fmt)}
                  className={`px-3 py-1 rounded text-[12px] font-medium transition-colors whitespace-nowrap ${
                    format === fmt
                      ? 'bg-white dark:bg-[#1E293B] text-slate-900 dark:text-white shadow-xs'
                      : 'text-slate-600 dark:text-slate-400 hover:text-slate-900 dark:hover:text-slate-200'
                  }`}
                >
                  {fmt.toUpperCase()}
                </button>
              ))}
            </div>

            <div className="flex items-center gap-4 text-[12px] text-slate-700 dark:text-slate-300">
              <label className="flex items-center gap-1.5 cursor-pointer">
                <input
                  type="checkbox"
                  checked={includeCategories}
                  onChange={(e) => setIncludeCategories(e.target.checked)}
                  className="rounded border-slate-300 dark:border-slate-600"
                />
                <span>Categories</span>
              </label>
              <label className="flex items-center gap-1.5 cursor-pointer">
                <input
                  type="checkbox"
                  checked={includeExtensions}
                  onChange={(e) => setIncludeExtensions(e.target.checked)}
                  className="rounded border-slate-300 dark:border-slate-600"
                />
                <span>Extensions</span>
              </label>
              <label className="flex items-center gap-1.5">
                <span>Top N:</span>
                <select
                  value={topFilesLimit}
                  onChange={(e) => setTopFilesLimit(Number(e.target.value))}
                  className="px-2 py-1 rounded bg-slate-100 dark:bg-[#0D121A] border border-slate-200 dark:border-[#242F40] font-mono text-[12px]"
                >
                  <option value={10}>10</option>
                  <option value={25}>25</option>
                  <option value={50}>50</option>
                </select>
              </label>
            </div>
          </div>

          {/* Live output preview */}
          <pre className="h-64 overflow-auto p-3.5 rounded-md bg-slate-50 dark:bg-[#0B0E13] border border-slate-200 dark:border-[#1E2634] font-mono text-[12px] text-slate-800 dark:text-slate-300 whitespace-pre">
            {preview}
          </pre>
        </div>

        <div className="flex items-center justify-end gap-2.5 px-5 py-3.5 border-t border-slate-200 dark:border-[#20293A] bg-slate-50/70 dark:bg-[#0F141D]">
          <button
            type="button"
            onClick={handleCopy}
            className="flex items-center gap-1.5 px-3.5 py-2 rounded-md text-[12px] font-medium border border-slate-200 dark:border-[#2A364B] text-slate-700 dark:text-slate-200 hover:bg-slate-100 dark:hover:bg-white/[0.05] transition-colors whitespace-nowrap"
          >
            {copied ? <Check className="w-3.5 h-3.5 text-emerald-500" /> : <Copy className="w-3.5 h-3.5" />}
            <span>{copied ? 'Copied' : 'Copy Output'}</span>
          </button>
          <button
            type="button"
            onClick={handleDownload}
            className="flex items-center gap-1.5 px-4 py-2 rounded-md text-[12px] font-medium bg-blue-600 hover:bg-blue-500 text-white transition-colors whitespace-nowrap"
          >
            <Download className="w-3.5 h-3.5" />
            <span>Download .{format === 'markdown' ? 'md' : format}</span>
          </button>
        </div>
      </div>
    </div>
  );
};
