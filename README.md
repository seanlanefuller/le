# Little Editor (le) - Linux Modernization

A high-performance, retro-inspired text editor for modern Linux terminals. Rewritten from scratch to preserve the classic MS-DOS "Little Editor" experience while adding modern power.

## Features
- **Ultra-Fast Single-Buffer Architecture**: Handles large files with instantaneous response times.
- **Premium Retro Aesthetic**: A beautiful "White on Blue" color scheme optimized for distraction-free editing.
- **Dynamic Visual Soft-Wrapping**: Toggle wrapping to your terminal width with `ALT+W` without modifying your file.
- **Byte-Accurate UTF-8 Support**: Real-time translation of smart quotes and em-dashes.
- **Professional Block Operations**: Mark, Copy, Move, and Delete with ease.
- **Integrated Meta-Menu**: Quick access to File I/O, Search, Goto, and Shell.

## Building and Running
The editor depends on `ncurses`.

```bash
make       # Build the editor
./le [file] # Run the editor
```

## Testing
Run the automated unit test suite:
```bash
make test
```

## Documentation
Check [design.md](design.md) for a full manual of shortcuts and professional operations.
