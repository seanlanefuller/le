#define TESTING
#include "le.c"
#include <assert.h>

void test_buffer() {
    printf("Testing Buffer functions...\n");
    Buffer *v = buffer_create();
    
    /* Test insertion */
    va_ins(v, 0, 'a');
    va_ins(v, 1, 'c');
    va_ins(v, 1, 'b'); /* should be abc */
    assert(va_get_size(v) == 3);
    assert(va_get(v, 0) == 'a');
    assert(va_get(v, 1) == 'b');
    assert(va_get(v, 2) == 'c');
    
    /* Test deletion */
    va_del(v, 1); /* should be ac */
    assert(va_get_size(v) == 2);
    assert(va_get(v, 0) == 'a');
    assert(va_get(v, 1) == 'c');
    
    /* Test put */
    va_put(v, 1, 'z');
    assert(va_get(v, 1) == 'z');
    
    printf("Buffer tests passed!\n");
}

void test_search() {
    printf("Testing Search function...\n");
    Buffer *v = buffer_create();
    char *text = "hello world";
    for (int i=0; text[i]; i++) va_ins(v, i, text[i]);
    
    assert(search(v, "world", 0) == 6);
    assert(search(v, "hello", 0) == 0);
    assert(search(v, "abc", 0) == -1);
    
    printf("Search tests passed!\n");
}

void test_utf8_mapping() {
    printf("Testing UTF-8 Mapping (col_to_off / off_to_col)...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    e->sx = 80;
    
    /* Insert a smart quote at column 0: "Smart 'Quote'" where ' is \xe2\x80\x99 */
    char *text = "Smart \xe2\x80\x99Quote\xe2\x80\x99";
    for(int i=0; text[i]; i++) va_ins(e->va, i, text[i]);
    
    /* "Smart " is 6 chars. ' is 1 visual column but 3 bytes. */
    /* Target column 7 (the 'Q' after the quote) */
    long off = col_to_off(e->va, 0, 7, 0);
    assert(off == 9); /* 6 ('Smart ') + 3 (quote) = 9 bytes */
    
    int col = off_to_col(e->va, 0, 9, 0);
    assert(col == 7);
    
    printf("UTF-8 Mapping tests passed!\n");
}

/* First copy removed */
void test_soft_wrap_logic() {
    printf("Testing Soft Wrap Logic (down_count / up / down)...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    e->sx = 10;
    e->wrap = 1;
    
    char *text = "0123456789ABCDEFGHIJ"; /* 20 chars */
    for(int i=0; text[i]; i++) va_ins(e->va, i, text[i]);
    
    /* Row 1 should be 10 bytes */
    long count = down_count(e, 0);
    assert(count == 10);
    
    /* Down from 0 should move to 10 */
    long idx = 0;
    down(e, &idx);
    assert(idx == 10);
    
    /* Up from 10 should move to 0 */
    up(e, &idx);
    assert(idx == 0);
    
    /* Test with wrap OFF */
    e->wrap = 0;
    idx = 0;
    assert(down(e, &idx) == 0); /* Should fail since no next literal line */
    assert(idx == 0);
    
    printf("Soft Wrap tests passed!\n");
}

void test_line_counting() {
    printf("Testing Line Counting (get_line_no)...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    char *text = "Line 1\nLine 2\nLine 3";
    for(int i=0; text[i]; i++) va_ins(e->va, i, text[i]);
    
    assert(get_line_no(e, 0) == 1);
    assert(get_line_no(e, 7) == 2);  /* Just after first \n */
    assert(get_line_no(e, 14) == 3); /* Just after second \n */
    
    printf("Line counting tests passed!\n");
}

void test_navigation_bounds() {
    printf("Testing Navigation Bounds (up/down at edges)...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    char *text = "single line";
    for(int i=0; text[i]; i++) va_ins(e->va, i, text[i]);
    
    long idx = 0;
    assert(up(e, &idx) == 0); /* Already at top */
    assert(idx == 0);
    
    idx = 11; /* At end */
    assert(down(e, &idx) == 0); /* Already at bottom */
    assert(idx == 11);
    
    printf("Navigation bounds tests passed!\n");
}

void test_file_io() {
    printf("Testing File I/O (save/load)...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    char *text = "Test file content\nLine 2";
    for(int i=0; text[i]; i++) va_ins(e->va, i, text[i]);
    
    char *fname = "/tmp/le_test_file.txt";
    save_file(e, fname);
    
    /* Reset editor and load */
    Editor *e2 = calloc(1, sizeof(Editor));
    e2->va = buffer_create();
    strncpy(e2->file, fname, MAX_FN);
    load_file(e2);
    
    assert(va_get_size(e2->va) == strlen(text));
    for(int i=0; i < va_get_size(e2->va); i++) {
        assert(va_get(e2->va, i) == text[i]);
    }
    
    remove(fname);
    printf("File I/O tests passed!\n");
}

void test_tab_mapping() {
    printf("Testing Tab Mapping (col_to_off/off_to_col)...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    va_ins(e->va, 0, '\t');
    va_ins(e->va, 1, 'a');
    
    /* Tab should be 3 columns */
    assert(off_to_col(e->va, 0, 1, 0) == 3);
    assert(col_to_off(e->va, 0, 3, 0) == 1);
    
    printf("Tab mapping tests passed!\n");
}

void test_sync_cursor_comprehensive() {
    printf("Testing sync_cursor preservation...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    e->sx = 80; e->sy = 25;
    char *text = "L1\nL2\nL3\nL4\nL5";
    for(int i=0; text[i]; i++) va_ins(e->va, i, text[i]);
    
    /* Position at L3 (offset 6) */
    sync_cursor(e, 6);
    assert(e->cur == 6);
    assert(e->row == 3); /* L3 is row 3 relative to top L1 */
    
    /* Move row manually and sync same position */
    e->row = 5;
    e->top = 0; /* L1 is top */
    sync_cursor(e, 6);
    assert(e->row == 3); /* L3 is row 3 relative to top L1 */
    
    printf("sync_cursor tests passed!\n");
}

void test_ui_background() {
    printf("Testing UI Background (Blue check)...\n");
    initscr();
    start_color();
    init_pair(COL_NORMAL, COLOR_WHITE, COLOR_BLUE);
    
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    e->sx = COLS; e->sy = LINES;
    
    refresh_screen(e);
    
    chtype ch = mvinch(LINES/2, COLS/2);
    int pair = PAIR_NUMBER(ch & A_COLOR);
    
    endwin();
    
    if (pair == COL_NORMAL) {
        printf("UI Background test PASSED.\n");
    } else {
        printf("UI Background test FAILED (got pair %d).\n", pair);
        exit(1);
    }
}

int main() {
    test_buffer();
    test_search();
    test_utf8_mapping();
    test_soft_wrap_logic();
    test_line_counting();
    test_navigation_bounds();
    test_file_io();
    test_tab_mapping();
    test_sync_cursor_comprehensive();
    test_ui_background();
    printf("\nALL TESTS PASSED!\n");
    return 0;
}
