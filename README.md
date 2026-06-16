# DiskLens Qt

DiskLens Qt is a native C++/Qt desktop storage analyzer. It scans local or mounted drives, visualizes storage usage, identifies large files and duplicates, exports reports, and provides cleanup/organizer utilities.

## Features

- Dashboard with mounted-volume usage cards
- Treemap space visualization
- Top-N large file finder
- File type/category breakdown
- Duplicate file finder
- Advanced search with name, glob, extension, size, date, category, and content filters
- Rule-based file organizer with dry-run preview
- Export to text, Markdown, and CSV
- Persistent UI/settings via `QSettings`

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

On Windows, deploy Qt runtime files after building:

```powershell
windeployqt.exe build\Release\DiskLens.exe
```

## Notes

This reviewed revision focuses on compile hygiene, safer filesystem operations, queued-signal reliability, duplicate-finder correctness, and improved default UX.
