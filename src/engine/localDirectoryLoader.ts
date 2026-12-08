import type { FSNode, VolumeDrive } from '../types/filesystem';
import { classifyExtension, computeTreeMetrics } from './fsEngine';

interface FileSystemHandleLike {
  kind: 'file' | 'directory';
  name: string;
}

interface FileSystemFileHandleLike extends FileSystemHandleLike {
  kind: 'file';
  getFile: () => Promise<File>;
}

interface FileSystemDirectoryHandleLike extends FileSystemHandleLike {
  kind: 'directory';
  entries: () => AsyncIterableIterator<[string, FileSystemHandleLike]>;
}

declare global {
  interface Window {
    showDirectoryPicker?: () => Promise<FileSystemDirectoryHandleLike>;
  }
}

export function isLocalFolderMountSupported(): boolean {
  return typeof window !== 'undefined' && typeof window.showDirectoryPicker === 'function';
}

export async function mountRealLocalFolder(maxDepth = 5, maxNodes = 4000): Promise<VolumeDrive> {
  if (!window.showDirectoryPicker) {
    throw new Error('Your browser does not support the File System Access API (use Chrome or Edge on desktop).');
  }

  const rootHandle = await window.showDirectoryPicker();
  let counter = 0;

  async function walkDir(
    dirHandle: FileSystemDirectoryHandleLike,
    currentPath: string,
    depth: number
  ): Promise<FSNode> {
    const children: FSNode[] = [];
    if (depth < maxDepth && counter < maxNodes) {
      for await (const [name, handle] of dirHandle.entries()) {
        if (counter >= maxNodes) break;
        counter++;
        const childPath = `${currentPath}\\${name}`;
        if (handle.kind === 'directory') {
          const lower = name.toLowerCase();
          const artifactKind =
            lower === 'node_modules'
              ? 'node_modules'
              : lower === 'target'
                ? 'rust_target'
                : lower === '.git'
                  ? 'git_dir'
                  : lower === 'build' || lower === 'dist'
                    ? 'cpp_build'
                    : null;
          const sub = await walkDir(handle as FileSystemDirectoryHandleLike, childPath, depth + 1);
          sub.artifactKind = artifactKind;
          children.push(sub);
        } else {
          try {
            const file = await (handle as FileSystemFileHandleLike).getFile();
            const ext = name.includes('.') ? name.split('.').pop() ?? '' : '';
            children.push({
              id: `local_f_${counter}`,
              name,
              path: childPath,
              isDir: false,
              size: file.size,
              extension: ext,
              category: classifyExtension(ext, name),
              modified: new Date(file.lastModified).toISOString(),
            });
          } catch {
            // Skip unreadable system/permission-locked file safely
          }
        }
      }
    }

    return {
      id: `local_d_${counter++}`,
      name: dirHandle.name,
      path: currentPath,
      isDir: true,
      size: 0,
      extension: '',
      category: 'Other',
      modified: new Date().toISOString(),
      children,
    };
  }

  const rootPath = `L:\\${rootHandle.name}`;
  const tree = computeTreeMetrics(await walkDir(rootHandle, rootPath, 0));
  const used = tree.totalSize ?? 0;

  return {
    id: `vol-local-${Date.now()}`,
    letter: 'L:',
    label: rootHandle.name,
    model: 'Mounted Local Directory (Browser FS API)',
    busType: 'Local Directory',
    fileSystem: 'Local FS',
    capacityBytes: Math.max(used * 2, 10 * 1024 * 1024 * 1024),
    usedBytes: used,
    freeBytes: Math.max(used, 10 * 1024 * 1024 * 1024),
    healthScore: 100,
    temperatureC: null,
    wearPercent: null,
    dirtyBitSet: false,
    mftFragmentationPct: 0,
    usnJournalBytes: 0,
    isRealLocalMount: true,
    smartAttributes: [],
    issues: [],
    root: tree,
  };
}
