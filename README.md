# DiskLens Pro

DiskLens Pro is a redesigned, developer-focused high-speed file manager, real-time folder storage usage analyzer, and Windows disk and drive repair workstation.

## Key Capabilities

- **High-Speed Developer File Manager**: Single-pane with Node Inspector or Dual-Pane split explorer (`Alt+D`) with IOCP copy simulation, inline folder filtering, sortable columns, dev artifact purger (`node_modules`, `target`, `build`), Git modified indicators, and `Ctrl+K` Command Palette.
- **Toggleable Folder Storage Usage Analysis Mode (`Alt+S`)**: When enabled, every navigated folder automatically renders proportional inline disk usage bars, percentage shares, and smart magnitude-scaled sizes (`B`, `KB`, `MB`, `GB`, `TB`).
- **Storage Analytics Suite**: Interactive zoomable Space Map Treemap, File Type & Extension breakdown, Large Files Top-N finder, and exact two-stage size + SHA-256 Duplicate Finder.
- **MFT Index Search, Organizer & Project Templates**: Sub-millisecond glob/substring/regex search across volumes (including `MAX_PATH > 260` and dev-artifact presets), rule-based file organizer with dry-run preview & safe extensionless conflict renaming, and Windows-safe project scaffolding templates.
- **Windows Disk & Drive Repair Workstation**: 15 low-level repair & recovery operations not exposed in standard Windows Explorer/Settings (NTFS `$MFT`/`$Bitmap` online spot-fix, MFT Zone defrag, `$UsnJrnl` reset, Dirty Bit auditor, GPT CRC32 sync, RAW VBR recovery, UEFI BCD repair, NVMe/ATA SMART register audit, `$BadClus` surface sector quarantine, SSD ReTrim, `MAX_PATH > 260` NT unlocker, Restart Manager locked-handle release, broken junction cleaner, VSS orphan reclaimer, and DISM/SFC pipeline) with live execution console and downloadable elevated `.ps1` repair scripts.
- **Raw Windows Speed Engine & Benchmark Lab**: Interactive live engine benchmark comparing direct `$MFT` / `NtQueryDirectoryFile` / IOCP pipelines against `cmd.exe` and PowerShell.
- **Local Folder Inspection**: Supports Chrome/Edge File System Access API (`Inspect Local Folder`) to analyze real local directories in addition to the built-in multi-drive developer workstation workspace.

## Development

```bash
npm install
npm run dev
```

Run unit tests:

```bash
npx tsx --test src/engine/fsEngine.test.ts
```

Build for production:

```bash
npm run build
```
