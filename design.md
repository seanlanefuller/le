# `le` Editor Design & Usage Manual

The `le` (Little Editor) is a light-weight, high-performance text editor designed for terminal environments. Originally developed for MS-DOS and recently modernized for Linux using `ncurses`, it combines a robust memory architecture with a sleek, command-driven interface.

## 1. Core Architecture

### The Unified Buffer System
Modernizing the `le` editor, we've transitioned to a **Unified Single-Buffer** architecture. Unlike the complex two-tier systems of the past, `le` now uses one large, continuous memory block for the entire file.

- **Unified Memory**: All text is stored in one contiguous array.
- **Hardware-Accelerated Shifts**: Insertions and deletions are handled via highly optimized `memmove` operations. This ensures that even on modern systems, editing performance remains instantaneous while significantly "hardening" the internal logic against edge cases.

### Rendering Engine
The editor uses `ncurses` to provide a responsive and color-coordinated UI:
- **Responsive Layout**: The workspace automatically scales to your terminal size using dynamic `LINES` and `COLS` detection.
- **UTF-8 Translation**: To maintain maximum compatibility and visual clarity, `le` automatically translates UTF-8 "smart quotes" and em-dashes into their ASCII equivalents at render-time.
- **Byte-Accurate Mapping**: A sophisticated `col_to_off` and `off_to_col` engine ensures the visual cursor position is always synchronized with the underlying byte-offsets in the buffer, even with multi-byte characters and tabs.
- **Color Pairs**: 
  - **Normal**: White on Blue (Standard editing).
  - **Marked**: White on Red (Block selections).
  - **Prompt**: Black on Cyan (Menu and status line).

---

## 2. The Menu System

The Menu System (or "Meta-Menu") is accessed by pressing the **`ESCAPE`** key. Once in the menu, you can perform file and system operations using single-key shortcuts:

| Key | Operation | Description |
|:---:|:---|:---|
| **S** | **Save** | Overwrites the current file with your changes. |
| **W** | **Write** | Prompts for a new filename to "Save As". |
| **L** | **Load** | Loads a new file into the editor. |
| **F** | **Find** | Prompts for a search string. |
| **N** | **Next** | Jumps to the next occurrence of the search string. |
| **G** | **Goto** | Jumps directly to a specific line number. |
| **C** | **Change** | Global search and replace throughout the document. |
| **P** | **Print** | Outputs the document (formatted) to `le_print.txt`. |
| **D** | **Shell** | Suspends the editor and opens a Linux shell. Type `exit` to return. |
| **Q** | **Quit** | Exits the editor. |
| **Esc**| **Cancel** | Exits the menu and returns to editing. |

---

## 3. High-Skill Operations

### Block Manipulation
Perform powerful editing tasks by selecting ranges of text:
1. **Marking**: Press **`ALT+B`** once to set the start. Navigate to the end and press **`ALT+B`** again to lock the block (it will turn red). Pressing it a third time clears the selection.
2. **Copying**: Navigate to the destination and press **`ALT+C`** to clone the marked block.
3. **Moving**: Navigate to the destination and press **`ALT+M`** to relocate the marked block.
4. **Deleting**: Press **`ALT+D`** to immediately remove the selected text.

### Dynamic Visual Wrap
`le` supports professional-grade word wrapping:
- **Visual Soft-Wrapping**: Pressing **`ALT+W`** enables dynamic visual wrapping to the current terminal width. This allows you to view long lines without horizontal scrolling, without modifying the underlying text.
- **Unwrap**: Press **`ALT+U`** to disable wrapping and restore the standard line-by-line view.
- **Navigation Sync**: All movement keys (Arrows, Home/End, PageUp/Down) automatically adapt to these "soft rows" when wrapping is enabled.
- **Tip**: Manual paragraph reformatting using `SOFT_RETURN` (ASCII 20) is also supported for traditional hard-wrapped paragraphing.

### Navigation Shortcuts
Master the editor with these precision movement keys:
- **Arrows**: Standard char/line movement.
- **PgUp/PgDn**: Move by screen-full.
- **Home/End**: 
  - Press once to jump to the start/end of the current line.
  - Press at the line edge to jump to the top/bottom of the current screen.
- **ALT+<** and **ALT+>** (or `ESC` then `<`/`>`): Instant jump to the very beginning or end of the entire file.
- **Ctrl+Y**: Quick-delete the entire current line.

---

## 4. Usage Tips
- **Insert vs Overtype**: Press the **`Insert`** key to toggle modes. The cursor will change shape (block vs line) to indicate the active mode.
- **Tab Handling**: The editor handles tabs as 3-space increments by default, optimized for code readability.
- **Recovery**: If the terminal gets garbled, the menu refresh or simply typing will force a full ncurses redraw.
