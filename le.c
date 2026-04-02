/*--------------------------------------------------------------*/
/* Little Editor (le)                                           */
/* Modern Scratch Rewrite - by Antigravity                      */
/* Based on original designs by Sean Fuller (1990)              */
/*--------------------------------------------------------------*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <ncurses.h>
#include <unistd.h>
#include <fcntl.h>

/* Constants */
#define SOFT_RETURN 20
#define HARD_RETURN '\n'
#define ASIZE       256
#define MAX_FN      256
#define LINE_CAP    8192  /* Working buffer capacity */
#define MAIN_CAP_MB 10    /* 10 MB initial main buffer */

/* Color Pairs */
#define COL_NORMAL 1
#define COL_MARKED 2
#define COL_PROMPT 3
#define COL_BLOCK  4

/* Custom Keys */
#define KEY_TOF    1001
#define KEY_BOF    1002
#define KEY_ESC    27
#define LE_ENTER   10
#define KEY_TAB    9

/*--------------------------------------------------------------*/
/* Single Buffer - Simplified contiguous memory management       */
/*--------------------------------------------------------------*/
typedef struct {
    char *a;          /* Persistent buffer */
    long size;        /* Current used size */
    long cap;         /* Total allocated capacity */
} Buffer;

Buffer* buffer_create() {
    Buffer *v = malloc(sizeof(Buffer));
    v->cap = 1024L * 1024L * MAIN_CAP_MB;
    v->a = malloc(v->cap);
    v->size = 0;
    return v;
}

char va_get(Buffer *v, long i) {
    if (i < 0 || i >= v->size) return 0;
    return v->a[i];
}

void va_ins(Buffer *v, long pos, char c) {
    if (v->size >= v->cap - 1) return;
    if (pos > v->size) pos = v->size;
    memmove(&v->a[pos + 1], &v->a[pos], v->size - pos);
    v->a[pos] = c;
    v->size++;
}

void va_del(Buffer *v, long pos) {
    if (v->size == 0 || pos >= v->size) return;
    memmove(&v->a[pos], &v->a[pos + 1], v->size - pos - 1);
    v->size--;
}

void va_put(Buffer *v, long pos, char c) {
    if (pos >= 0 && pos < v->size) v->a[pos] = c;
}

long va_get_size(Buffer *v) {
    return v->size;
}

/*--------------------------------------------------------------*/
/* Editor State and Rendering                                   */
/*--------------------------------------------------------------*/
typedef struct {
    Buffer *va;
    long top;        /* Byte index of first character on screen */
    long cur;        /* Byte index of start of current line */
    int  p;          /* Column offset in current line */
    int  row, col;   /* Screen cursor coordinates */
    int  sx, sy;     /* Current screen dimensions */
    int  insert;     /* Insert mode flag */
    int  wrap;       /* Wrap mode flag */
    int  wrap_w;     /* Wrap width */
    char file[MAX_FN];
    long block_s, block_e;
    int  block_m;    /* 0=none, 1=start, 2=locked */
    long line_no;    /* Current literal line number */
} Editor;

#define is_nl(c, w) (c == HARD_RETURN || (w && c == SOFT_RETURN))

void color(int pair) {
    attrset(COLOR_PAIR(pair));
}

long get_line_no(Editor *e, long pos);
long down_count(Editor *e, long start);
long col_to_off(Buffer *v, long start, int target_col, int wrap);
int off_to_col(Buffer *v, long start, long target_off, int wrap);
void handle_key(Editor *e, int ch);

/* Helper to map visual column to byte offset within a line */
long col_to_off(Buffer *v, long start, int target_col, int wrap) {
    long size = va_get_size(v);
    int cur_col = 0;
    long i = start;
    while (i < size && cur_col < target_col && !is_nl((unsigned char)va_get(v, i), wrap)) {
        unsigned char ch = (unsigned char)va_get(v, i);
        if (ch == 0xE2 && i + 2 < size && (unsigned char)va_get(v, i+1) == 0x80) {
            cur_col++; i += 3;
        } else if (ch == 0x09) { /* Tab */
            cur_col += 3; i++;
        } else {
            cur_col++; i++;
        }
    }
    return i - start;
}

/* Helper to map byte offset to visual column within a line */
int off_to_col(Buffer *v, long start, long target_off, int wrap) {
    long size = va_get_size(v);
    int cur_col = 0;
    long i = start;
    while (i < size && (i - start) < target_off && !is_nl((unsigned char)va_get(v, i), wrap)) {
        unsigned char ch = (unsigned char)va_get(v, i);
        if (ch == 0xE2 && i + 2 < size && (unsigned char)va_get(v, i+1) == 0x80) {
            cur_col++; i += 3;
        } else if (ch == 0x09) { /* Tab */
            cur_col += 3; i++;
        } else {
            cur_col++; i++;
        }
    }
    return cur_col;
}

void update_size(Editor *e) {
    e->sx = COLS;
    e->sy = LINES;
}

long get_line_no(Editor *e, long pos) {
    long l = 1;
    long size = va_get_size(e->va);
    for (long i=0; i<pos && i < size; i++) {
        if (va_get(e->va, i) == '\n') l++;
    }
    return l;
}

void draw_bars(Editor *e) {
    long lno = get_line_no(e, e->cur + col_to_off(e->va, e->cur, e->p, e->wrap));
    long cno = e->p + 1;
    
    /* Top Bar */
    color(COL_PROMPT);
    move(0, 0);
    for (int i=0; i<e->sx; i++) addch(' ');
    mvprintw(0, 1, "Little Editor - %s", e->file[0] ? e->file : "[New File]");
    
    /* Bottom Bar */
    move(e->sy - 1, 0);
    for (int i=0; i<e->sx; i++) addch(' ');
    mvprintw(e->sy - 1, 1, "L: %ld C: %ld | %s | ESC:Menu", lno, cno, e->insert ? "INS" : "OVR");
    color(COL_NORMAL);
}

void draw_text(Editor *e) {
    long size = va_get_size(e->va);
    long i = e->top;
    for (int y = 1; y < e->sy - 1; y++) {
        move(y, 0);
        clrtoeol();
        if (i >= size) continue;
        
        long row_len = down_count(e, i);
        long start = i;
        long end = i + row_len;
        
        /* If row_len ends in a newline, don't print the newline char */
        long print_end = end;
        if (print_end > start && va_get(e->va, print_end - 1) == '\n') print_end--;
        
        /* Determine block boundaries for this character */
        long bs = e->block_s, be = e->block_e;
        if (e->block_m == 1) {
            long cp = e->cur + col_to_off(e->va, e->cur, e->p, e->wrap);
            be = cp;
            if (be < bs) { long t = bs; bs = be; be = t; }
            /* Note: In mark mode, the highlight is [bs, be) */
        }
        
        int x = 0;
        for (long k = start; k < print_end; ) {
            unsigned char ch = (unsigned char)va_get(e->va, k);
            int block = 0;
            if (e->block_m == 1) {
                block = (k >= bs && k < be);
            } else if (e->block_m == 2) {
                block = (k >= bs && k <= be);
            }
            
            if (block) color(COL_MARKED); /* Using COL_MARKED which is red */
            
            if (ch == 0xE2 && k + 2 < size && (unsigned char)va_get(e->va, k+1) == 0x80) {
                unsigned char c2 = (unsigned char)va_get(e->va, k+1);
                unsigned char c3 = (unsigned char)va_get(e->va, k+2);
                if (c2 == 0x80 && (c3 == 0x9C || c3 == 0x9D)) addch('"');
                else if (c2 == 0x80 && (c3 == 0x98 || c3 == 0x99)) addch('\'');
                else if (c2 == 0x80 && c3 == 0x94) addch('-');
                else addch('?');
                k += 3; x++;
            } else if (ch == 0x09) {
                for (int t=0; t<3; t++) addch(' ');
                k++; x += 3;
            } else {
                addch(ch);
                k++; x++;
            }
            if (block) color(COL_NORMAL);
        }
        i = end;
    }
}

void refresh_screen(Editor *e) {
    e->sx = COLS; e->sy = LINES;
    bkgd(COLOR_PAIR(COL_NORMAL));
    erase();
    draw_text(e);
    draw_bars(e);
    move(e->row, e->p);
    refresh();
}

int down(Editor *e, long *idx) {
    long size = va_get_size(e->va);
    long next = *idx + down_count(e, *idx);
    if (next >= size) {
        if (next == size && size > 0 && va_get(e->va, size-1) == '\n') {
             *idx = size; return 1;
        }
        return 0;
    }
    *idx = next;
    return 1;
}

int up(Editor *e, long *idx) {
    if (*idx <= 0) return 0;
    long bol = *idx;
    if (bol > 0) bol--;
    while (bol > 0 && va_get(e->va, bol - 1) != '\n') bol--;
    long current = bol;
    long last_vrs = bol;
    while (current < *idx) {
        last_vrs = current;
        current += down_count(e, current);
    }
    if (last_vrs == *idx && bol > 0) {
        long prev_bol = bol - 1;
        while (prev_bol > 0 && va_get(e->va, prev_bol - 1) != '\n') prev_bol--;
        current = prev_bol;
        last_vrs = prev_bol;
        while (current < bol) {
            last_vrs = current;
            current += down_count(e, current);
        }
    }
    *idx = last_vrs; return 1;
}

long down_count(Editor *e, long start) {
    long size = va_get_size(e->va);
    if (start >= size) return 0;
    int c_count = 0;
    long i = start;
    while (i < size) {
        unsigned char ch = (unsigned char)va_get(e->va, i);
        if (ch == '\n') return (i + 1) - start;
        
        int width = 1;
        int bytes = 1;
        if (ch == 0xE2 && i + 2 < size && (unsigned char)va_get(e->va, i+1) == 0x80) bytes = 3;
        else if (ch == 0x09) width = 3;
        
        if (e->wrap && c_count + width > e->sx) break;
        
        c_count += width;
        i += bytes;
        if (e->wrap && c_count >= e->sx) break;
    }
    return i - start;
}

void sync_cursor(Editor *e, long pos) {
    long size = va_get_size(e->va);
    if (pos < 0) pos = 0;
    if (pos > size) pos = size;
    
    long bol = pos;
    while (bol > 0 && va_get(e->va, bol - 1) != '\n') bol--;
    
    if (e->wrap) {
        long vrs = bol;
        long current = bol;
        while (current < pos) {
            long next_vrs_bytes = down_count(e, current);
            if (current + next_vrs_bytes > pos) break;
            current += next_vrs_bytes;
            vrs = current;
            if (current == size) break;
        }
        e->cur = vrs;
    } else {
        e->cur = bol;
    }
    e->p = off_to_col(e->va, e->cur, pos - e->cur, e->wrap);
    
    /* Use iterative search to find e->top/e->row for e->cur */
    while (e->cur < e->top) {
        if (!up(e, &e->top)) break;
    }
    
    while (1) {
        long scan = e->top;
        int r = 1;
        while (scan < e->cur && r < e->sy - 1) {
            scan += down_count(e, scan);
            r++;
        }
        
        if (scan == e->cur) {
            e->row = r;
            return;
        }
        
        if (scan < e->cur) {
            /* Below viewport: scroll down by 1 row */
            e->top += down_count(e, e->top);
        } else {
            /* e->cur is not reached but scan passed it? This means e->cur is middle of row.
               Should not happen since e->cur is always a BOL or VRS. 
               Fallback to jump. */
            e->top = e->cur;
            e->row = 1;
            return;
        }
    }
}

long get_vrs(Editor *e, long pos) {
    long size = va_get_size(e->va);
    if (pos <= 0) return 0;
    if (pos > size) pos = size;
    long bol = pos;
    while (bol > 0 && va_get(e->va, bol-1) != '\n') bol--;
    if (!e->wrap) return bol;
    long current = bol;
    while (current < pos) {
        long next = down_count(e, current);
        if (current + next > pos) break;
        current += next;
        if (current == size) break;
    }
    return current;
}

void editor_ins(Editor *e, long pos, char c) {
    long size = va_get_size(e->va);
    if (pos < 0) pos = 0;
    if (pos > size) pos = size;
    va_ins(e->va, pos, c);
    if (pos < e->top) e->top++;
    e->top = get_vrs(e, e->top);
    if (e->block_m) {
        if (pos <= e->block_s) e->block_s++;
        if (e->block_m == 2 && pos <= e->block_e) e->block_e++;
    }
}

void editor_del(Editor *e, long pos) {
    long size = va_get_size(e->va);
    if (pos < 0 || pos >= size) return;
    va_del(e->va, pos);
    if (pos < e->top) e->top--;
    e->top = get_vrs(e, e->top);
    if (e->block_m) {
        if (pos < e->block_s) e->block_s--;
        if (e->block_m == 2 && pos < e->block_e) e->block_e--;
        
        if (e->block_m == 2 && e->block_e < e->block_s) e->block_m = 0;
    }
}

void load_file(Editor *e) {
    FILE *f = fopen(e->file, "r");
    if (!f) return;
    e->va->size = fread(e->va->a, 1, e->va->cap, f);
    fclose(f);
}

void save_file(Editor *e, char *name) {
    FILE *f = fopen(name, "w");
    if (f) {
        fwrite(e->va->a, 1, e->va->size, f);
        fclose(f);
    }
}

/* Boyer-Moore-Horspool style search */
long search(Buffer *v, char *ptrn, long start) {
    int plen = strlen(ptrn);
    if (plen == 0) return -1;
    long size = va_get_size(v);
    int skip[256];
    for (int i=0; i<256; i++) skip[i] = plen;
    for (int i=0; i<plen-1; i++) skip[(unsigned char)ptrn[i]] = plen - 1 - i;

    for (long i = start; i <= size - plen; ) {
        int j = plen - 1;
        while (j >= 0 && va_get(v, i+j) == ptrn[j]) j--;
        if (j < 0) return i;
        i += skip[(unsigned char)va_get(v, i + plen - 1)];
    }
    return -1;
}

void get_prompt(Editor *e, char *prompt, char *buf, int max) {
    color(COL_PROMPT);
    move(e->sy - 1, 0);
    clrtoeol();
    mvprintw(e->sy - 1, 1, "%s: ", prompt);
    echo();
    getnstr(buf, max);
    noecho();
    color(COL_NORMAL);
}


void do_menu(Editor *e) {
    char buf[MAX_FN];
    char ch;
    color(COL_PROMPT);
    move(e->sy - 1, 0);
    clrtoeol();
    mvaddstr(e->sy - 1, 1, "[S]ave [W]rite [L]oad [F]ind [N]ext [G]oto [Q]uit [B]ash [C]hange");
    refresh();
    ch = toupper(getch());
    
    switch (ch) {
        case 'Q': endwin(); exit(0); break;
        case 'S': if (e->file[0]) save_file(e, e->file); break;
        case 'W': 
            get_prompt(e, "Write to file", buf, MAX_FN-1);
            if (buf[0]) { strcpy(e->file, buf); save_file(e, e->file); }
            break;
        case 'L': 
            get_prompt(e, "Load file", buf, MAX_FN-1);
            if (buf[0]) { 
                strcpy(e->file, buf); 
                e->va->size = 0; 
                load_file(e);
                e->top = e->cur = 0; e->row = 1; e->p = 0;
                e->block_m = 0;
            }
            break;
        case 'F':
            static char last_f[64];
            get_prompt(e, "Find", last_f, 63);
            long res = search(e->va, last_f, e->cur + e->p);
            if (res != -1) {
                e->cur = res;
                while (e->cur > 0 && !is_nl(va_get(e->va, e->cur-1), e->wrap)) e->cur--;
                e->p = res - e->cur;
                e->top = e->cur; e->row = 1;
            }
            break;
        case 'G':
            get_prompt(e, "Goto Line", buf, 16);
            int target = atoi(buf);
            e->cur = 0; e->p = 0; e->top = 0; e->row = 1;
            for (int i=1; i<target; i++) if (!down(e, &e->cur)) break;
            e->top = e->cur;
            break;
        case 'B':
            def_prog_mode(); endwin();
            if (system("/bin/bash") == -1) {
                /* Handle error if needed */
            }
            reset_prog_mode(); refresh();
            break;
    }
    color(COL_NORMAL);
}

/*--------------------------------------------------------------*/
/* Main Loop                                                    */
/*--------------------------------------------------------------*/
void handle_key(Editor *e, int ch) {
    if (ch == KEY_ESC) {
        timeout(25);
        int ch2 = getch();
        timeout(-1);
        if (ch2 == '<' || ch2 == ',') ch = KEY_TOF;
        else if (ch2 == '>' || ch2 == '.') ch = KEY_BOF;
        else if (ch2 == 'b' || ch2 == 'B') ch = 0x1A2; /* ALT+B */
        else if (ch2 == 'd' || ch2 == 'D') ch = 0x1A4; /* ALT+D */
        else if (ch2 == 'c' || ch2 == 'C') ch = 0x1A3; /* ALT+C */
        else if (ch2 == 'm' || ch2 == 'M') ch = 0x1AD; /* ALT+M */
        else if (ch2 == 'w' || ch2 == 'W') ch = 0x1B7; /* ALT+W */
        else if (ch2 == 'u' || ch2 == 'U') ch = 0x1B5; /* ALT+U */
        else if (ch2 == ERR) { 
            do_menu(e);
            return;
        } else {
            return;
        }
    }
    
    switch (ch) {
        case KEY_TOF: e->top = 0; e->cur = 0; e->p = 0; e->row = 1; break;
        case KEY_BOF: {
            long size = va_get_size(e->va);
            e->cur = size;
            if (e->cur > 0 && is_nl(va_get(e->va, e->cur-1), e->wrap)) e->cur--;
            while (e->cur > 0 && !is_nl(va_get(e->va, e->cur-1), e->wrap)) e->cur--;
            e->top = e->cur; e->row = 1; e->p = 0;
        } break;
        case KEY_HOME: e->p = 0; break;
        case KEY_END: {
            int vlen = off_to_col(e->va, e->cur, down_count(e, e->cur), e->wrap);
            e->p = vlen;
        } break;
        case KEY_PPAGE:
            for (int i=0; i<e->sy-3; i++) up(e, &e->top);
            e->cur = e->top; e->row = 1; e->p = 0;
            break;
        case KEY_NPAGE:
             for (int i=0; i<e->sy-3; i++) down(e, &e->top);
             e->cur = e->top; e->row = 1; e->p = 0;
             break;
        case 0x1A2: /* ALT+B - Mark Block */
             {
                 long cp = e->cur + col_to_off(e->va, e->cur, e->p, e->wrap);
                 if (e->block_m == 0) { e->block_s = cp; e->block_m = 1; }
                 else if (e->block_m == 1) { 
                     e->block_e = cp;
                     if (e->block_e < e->block_s) { long t = e->block_s; e->block_s = e->block_e; e->block_e = t; }
                     e->block_m = 2;
                 } else { e->block_m = 0; }
             }
             break;
        case 0x1A4: /* ALT+D - Delete Block */
             if (e->block_m == 2) {
                 long bs = e->block_s, be = e->block_e;
                 long cp = e->cur + col_to_off(e->va, e->cur, e->p, e->wrap);
                 for (long i = be; i >= bs; i--) editor_del(e, i);
                 if (cp > be) cp -= (be - bs + 1);
                 else if (cp >= bs && cp <= be) cp = bs;
                 sync_cursor(e, cp);
                 e->block_m = 0;
             }
             break;
        case 0x1A3: /* ALT+C - Copy Block */
             if (e->block_m == 2) {
                 long len = e->block_e - e->block_s + 1;
                 long cp = e->cur + col_to_off(e->va, e->cur, e->p, e->wrap);
                 char *tmp = malloc(len);
                 for (long i = 0; i < len; i++) tmp[i] = va_get(e->va, e->block_s + i);
                 for (long i = 0; i < len; i++) editor_ins(e, cp + i, tmp[i]);
                 free(tmp);
                 sync_cursor(e, cp);
             }
             break;
        case 0x1AD: /* ALT+M - Move Block */
             if (e->block_m == 2) {
                 long len = e->block_e - e->block_s + 1;
                 long cp = e->cur + col_to_off(e->va, e->cur, e->p, e->wrap);
                 long dest = cp;
                 if (dest >= e->block_s && dest <= e->block_e + 1) { e->block_m = 0; break; }
                 char *tmp = malloc(len);
                 for (long i = 0; i < len; i++) tmp[i] = va_get(e->va, e->block_s + i);
                 for (long i = e->block_e; i >= e->block_s; i--) editor_del(e, i);
                 if (dest > e->block_e) dest -= len;
                 for (long i = 0; i < len; i++) editor_ins(e, dest + i, tmp[i]);
                 free(tmp);
                 sync_cursor(e, dest);
                 e->block_m = 0;
             }
             break;
        case 0x1B7: /* ALT+W - Word Wrap */
            e->wrap = 1; e->top = e->cur = 0; e->row = 1; e->p = 0; 
            break;
        case 0x1B5: /* ALT+U - Unwrap */
            e->wrap = 0; e->top = e->cur = 0; e->row = 1; e->p = 0;
            break;
        case KEY_UP: 
            if (up(e, &e->cur)) {
                if (e->row > 1) e->row--; else up(e, &e->top);
                int vlen = off_to_col(e->va, e->cur, down_count(e, e->cur), e->wrap);
                if (e->p > vlen) e->p = vlen;
            }
            break;
        case KEY_DOWN:
            if (down(e, &e->cur)) {
                if (e->row < e->sy - 2) e->row++; else down(e, &e->top);
                int vlen = off_to_col(e->va, e->cur, down_count(e, e->cur), e->wrap);
                if (e->p > vlen) e->p = vlen;
            }
            break;
        case KEY_LEFT: 
            if (e->p > 0) e->p--; 
            else if (up(e, &e->cur)) {
                if (e->row > 1) e->row--; else up(e, &e->top);
                e->p = off_to_col(e->va, e->cur, down_count(e, e->cur), e->wrap);
            }
            break;
        case KEY_RIGHT: 
            {
                long cp = e->cur + col_to_off(e->va, e->cur, e->p, e->wrap);
                if (cp < va_get_size(e->va) && !is_nl(va_get(e->va, cp), e->wrap)) {
                    e->p++;
                } else if (down(e, &e->cur)) {
                    if (e->row < e->sy - 2) e->row++; else down(e, &e->top);
                    e->p = 0;
                }
            }
            break;
        case KEY_BACKSPACE:
        case 127:
        case 8: {
             long pos = e->cur + col_to_off(e->va, e->cur, e->p, e->wrap);
             if (pos > 0) {
                 editor_del(e, --pos);
                 sync_cursor(e, pos);
             }
        } break;
        case KEY_DC: {
             long pos = e->cur + col_to_off(e->va, e->cur, e->p, e->wrap);
             editor_del(e, pos);
             sync_cursor(e, pos);
        } break;
        case 13:
        case KEY_ENTER:
        case LE_ENTER: {
             long pos = e->cur + col_to_off(e->va, e->cur, e->p, e->wrap);
             editor_ins(e, pos++, '\n');
             sync_cursor(e, pos);
        } break;
        case KEY_IC: e->insert = !e->insert; break;
        case KEY_F(1):
            color(COL_PROMPT); move(e->sy - 1, 0); 
            for (int i=0; i<e->sx; i++) addch(' ');
            mvaddstr(e->sy - 1, 0, "le Help: ESC:Menu, ALT+B:Mark, ALT+D/C/M:Block, ALT+W/U:Wrap, Press key...");
            getch();
            break;
        default:
            if (isprint((unsigned char)ch) || ch == 0x09 || ch == KEY_BTAB) {
                long cp = e->cur + col_to_off(e->va, e->cur, e->p, e->wrap);
                unsigned char char_to_ins = (unsigned char)ch;
                if (ch == 0x09 || ch == KEY_BTAB) char_to_ins = '\t';
                
                if (e->insert || cp >= va_get_size(e->va) || va_get(e->va, cp) == '\n') {
                    editor_ins(e, cp, char_to_ins);
                } else {
                    va_put(e->va, cp, char_to_ins);
                }
                sync_cursor(e, cp + 1);
            }
            break;
    }
    e->col = e->p;
}

void edit(Editor *e) {
    int ch;
    e->sx = COLS; e->sy = LINES;
    e->top = 0; e->cur = 0; e->p = 0;
    e->row = 1; e->col = 0;
    e->insert = 1; e->wrap = 0; e->wrap_w = 80;
    e->block_m = 0;
    
    if (e->file[0]) load_file(e);
    
    while (1) {
        refresh_screen(e);
        ch = getch();
        handle_key(e, ch);
    }
}

#ifndef TESTING
int main(int argc, char *argv[]) {
    initscr();
    raw();
    keypad(stdscr, TRUE);
    noecho();
    set_escdelay(25);
    
    if (has_colors()) {
        start_color();
        init_pair(COL_NORMAL, COLOR_WHITE, COLOR_BLUE);
        init_pair(COL_MARKED, COLOR_WHITE, COLOR_RED);
        init_pair(COL_PROMPT, COLOR_BLACK, COLOR_CYAN);
        init_pair(COL_BLOCK,  COLOR_WHITE, COLOR_RED);
    }
    
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    if (argc > 1) strncpy(e->file, argv[1], MAX_FN-1);
    
    bkgd(COLOR_PAIR(COL_NORMAL));
    edit(e);
    
    endwin();
    return 0;
}
#endif
