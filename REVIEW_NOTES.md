# DiskLens Qt Review Notes

## Fixed in this reviewed package

- Renamed the uploaded `.txt` back to `.zip` and extracted it successfully.
- Reworked `CMakeLists.txt` to remove unused source variables, improve Qt version reporting, add target include directories, add warnings, and restore MinGW GUI-app flags.
- Removed debug console spam and dummy `argc/argv` handling from `main.cpp`.
- Added missing direct includes in several headers.
- Registered `SearchService` result payload types with Qt's meta-type system so cross-thread batch signals can be delivered reliably.
- Skipped symbolic links in advanced search to avoid recursion loops.
- Added basic invalid-regex protection in advanced search/content search.
- Made scan settings respect hidden-file and ignored-path preferences.
- Raised default scan depth for more useful first-run results.
- Changed duplicate hashing to full-file SHA-256 after size grouping to avoid dangerous false-positive duplicate groups.
- Fixed Windows Explorer `/select` argument formatting.
- Fixed organizer auto-rename for files without extensions.
- Hardened template creation against unsafe project names and unsafe relative paths.
- Made CSV export respect category/extension include flags.

## Still recommended next

- Replace direct `QTableWidget` population with model/view models for large result sets.
- Add scan error collection and a user-visible skipped-path report.
- Add unit tests for categorization, organizer conflict resolution, CSV escaping, and template path safety.
- Replace recursive `entryInfoList()` traversal with streaming traversal for very large folders.
- Add CI builds for Linux and macOS in addition to Windows.
