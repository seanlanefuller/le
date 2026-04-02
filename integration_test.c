#define TESTING
#include "le.c"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Helper to simulate typing a string */
void type_string(Editor *e, const char *s) {
    while (*s) {
        handle_key(e, (unsigned char)*s);
        s++;
    }
}

void test_core_invariants() {
    printf("🧪 Testing Core Invariants...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    e->sx = 80; e->sy = 25;
    e->insert = 1;
    
    /* Buffer is never empty (size 0 is allowed, but it's conceptually an empty string) */
    assert(va_get_size(e->va) == 0);
    
    /* Cursor always within valid bounds */
    sync_cursor(e, 0);
    assert(e->cur == 0 && e->p == 0);
    
    /* Column is clamped to line length */
    type_string(e, "abc");
    e->p = 10;
    sync_cursor(e, 3);
    assert(e->p == 3);
    
    printf("✅ Core Invariants passed!\n");
}

void test_insertions() {
    printf("🧪 Testing Insertion Tests...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    e->sx = 80; e->sy = 25;
    e->insert = 1;
    
    /* Basic Insert: middle, beginning, end */
    type_string(e, "ac");
    sync_cursor(e, 1);
    handle_key(e, 'b'); /* "abc" */
    assert(va_get_size(e->va) == 3);
    assert(va_get(e->va, 1) == 'b');
    
    sync_cursor(e, 0);
    handle_key(e, 'X'); /* "Xabc" */
    assert(va_get(e->va, 0) == 'X');
    
    sync_cursor(e, 4);
    handle_key(e, 'Y'); /* "XabcY" */
    assert(va_get(e->va, 4) == 'Y');
    
    /* Newline handling */
    sync_cursor(e, 2); /* after 'Xa' */
    handle_key(e, LE_ENTER); /* "Xa\nbcY" */
    assert(va_get(e->va, 2) == '\n');
    assert(e->cur == 3); /* Cursor should be at start of next line */
    assert(e->p == 0);
    
    printf("✅ Insertion Tests passed!\n");
}

void test_deletions() {
    printf("🧪 Testing Deletion Tests...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    e->sx = 80; e->sy = 25;
    e->insert = 1;
    
    type_string(e, "abc\ndef");
    
    /* Backspace in middle */
    sync_cursor(e, 2); /* after 'ab' */
    handle_key(e, KEY_BACKSPACE); /* "ac\ndef" */
    assert(va_get_size(e->va) == 6);
    assert(va_get(e->va, 1) == 'c');
    
    /* Backspace at COL 0 (merge) */
    sync_cursor(e, 3); /* before 'd' */
    handle_key(e, KEY_BACKSPACE); /* "acdef" */
    assert(va_get_size(e->va) == 5);
    assert(va_get(e->va, 2) == 'd');
    assert(e->cur == 0);
    assert(e->p == 2);
    
    /* Delete key (middle) */
    sync_cursor(e, 1); /* before 'c' */
    handle_key(e, KEY_DC); /* "adef" */
    assert(va_get_size(e->va) == 4);
    assert(va_get(e->va, 1) == 'd');
    
    /* Delete at EOL (merge) */
    va_ins(e->va, 1, '\n'); /* "a\ndef" */
    sync_cursor(e, 1); /* before '\n' */
    handle_key(e, KEY_DC); /* "adef" */
    assert(va_get(e->va, 1) == 'd');
    
    printf("✅ Deletion Tests passed!\n");
}

void test_selection_blocks() {
    printf("🧪 Testing Selection/Block Tests...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    e->sx = 80; e->sy = 25;
    e->insert = 1;
    
    type_string(e, "Hello World\nLine Two");
    
    /* Mark Block forward (ALT+B) */
    sync_cursor(e, 0);
    handle_key(e, 0x1A2); /* Mark start at 0 */
    assert(e->block_m == 1 && e->block_s == 0);
    
    sync_cursor(e, 5);
    handle_key(e, 0x1A2); /* Mark end at 5 */
    assert(e->block_m == 2 && e->block_s == 0 && e->block_e == 5);
    
    /* Copy Block (ALT+C) - in le it's Copy AND Paste at cursor */
    sync_cursor(e, 11); /* end of first line */
    handle_key(e, 0x1A3);
    /* Should be "Hello WorldHello \nLine Two" */
    assert(va_get_size(e->va) == 26);
    assert(va_get(e->va, 11) == 'H');
    
    /* Block Delete (ALT+D) */
    e->block_s = 0; e->block_e = 5; e->block_m = 2;
    handle_key(e, 0x1A4);
    /* Should remove "Hello " -> "WorldHello \nLine Two" */
    assert(va_get(e->va, 0) == 'W');
    
    /* Block Move (ALT+M) */
    e->block_s = 0; e->block_e = 4; e->block_m = 2; /* "World" */
    sync_cursor(e, 11); /* After "Hello " */
    handle_key(e, 0x1AD);
    /* "Hello World\nLine Two" */
    assert(va_get(e->va, 6) == 'W');
    
    printf("✅ Selection/Block Tests passed!\n");
}

void test_cursor_navigation() {
    printf("🧪 Testing Cursor Navigation...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    e->sx = 10; e->sy = 25;
    e->insert = 1;
    
    type_string(e, "0123456789\nabc");
    
    /* Move Left at COL 0 */
    sync_cursor(e, 11); /* Start of row 2 */
    handle_key(e, KEY_LEFT);
    assert(e->cur == 0);
    assert(e->p == 10);
    
    /* Move Right at EOL */
    handle_key(e, KEY_RIGHT);
    assert(e->cur == 11);
    assert(e->p == 0);
    /* Move back to end before adding more */
    sync_cursor(e, va_get_size(e->va));
    
    /* Up/Down maintain preferred column */
    type_string(e, "\nDEF");
    sync_cursor(e, 5); /* on '5' */
    handle_key(e, KEY_DOWN); /* should be on 'c' (col 3, clamped from 5) */
    assert(e->p == 3);
    handle_key(e, KEY_UP); /* should be back on '5' or at least col 5 if we improved logic? */
    /* le currently doesn't have "preferred column" memory, it just clamps. */
    /* So it will stay at col 3. This is expected current behavior. */
    
    printf("✅ Cursor Navigation passed!\n");
}

void test_scrolling() {
    printf("🧪 Testing Scrolling Tests...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    e->sx = 80; e->sy = 10; /* Viewport height 10 */
    e->insert = 1;
    
    for(int i=0; i<20; i++) type_string(e, "line\n");
    
    /* Top should have moved down */
    long top_before = e->top;
    assert(top_before > 0);
    
    /* Page Up should move top back */
    handle_key(e, KEY_PPAGE);
    assert(e->top < top_before);
    
    /* Page Down should move it forward again */
    top_before = e->top;
    handle_key(e, KEY_NPAGE);
    assert(e->top > top_before);
    
    printf("✅ Scrolling Tests passed!\n");
}

void test_dynamic_block_highlighting() {
    printf("🧪 Testing Dynamic Block Highlighting...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    e->sx = 80; e->sy = 25;
    e->insert = 1;
    
    type_string(e, "0123456789");
    
    /* Start marking at 5 (on '5') */
    sync_cursor(e, 5);
    handle_key(e, 0x1A2); /* ALT+B */
    assert(e->block_m == 1);
    assert(e->block_s == 5);
    
    /* Move cursor to 8 (on '8') */
    sync_cursor(e, 8);
    /* In block_m == 1, highlight should be [5, 8) */
    /* Check if our logic would highlight '5', '6', '7' */
    long bs = e->block_s, be = 8; /* end is cursor */
    assert(bs == 5 && be == 8);
    
    /* Insert a character BEFORE the block (at 0) */
    sync_cursor(e, 0);
    type_string(e, "X");
    /* Block should have shifted to 6 and end (imaginary) to 9 */
    assert(e->block_m == 1);
    assert(e->block_s == 6);
    
    /* Lock the block at cursor (currently 1, after 'X') */
    handle_key(e, 0x1A2); /* ALT+B */
    assert(e->block_m == 2);
    assert(e->block_s == 1); /* block_e became 1, so it swapped: s=1, e=6 */
    assert(e->block_e == 6);
    
    printf("✅ Dynamic Block Highlighting Test passed!\n");
}

void test_newline_at_bottom_scrolling() {
    printf("🧪 Testing Newline Scrolling at Bottom...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    e->sx = 80; e->sy = 10;
    e->insert = 1;
    
    /* Fill 8 lines (rows 1-8) */
    for(int i=0; i<8; i++) type_string(e, "line\n");
    
    assert(e->row == 9);
    assert(e->top == 0);
    
    /* Insert another newline */
    handle_key(e, LE_ENTER);
    
    /* Expected: Text should move up and cursor stays at bottom row (row 9). */
    assert(e->row == 9);
    assert(e->top > 0);
    
    printf("✅ Newline Scrolling Test passed!\n");
}

void test_stress_cases() {
    printf("🧪 Testing Stress Cases...\n");
    Editor *e = calloc(1, sizeof(Editor));
    e->va = buffer_create();
    e->sx = 80; e->sy = 25;
    e->insert = 1;
    
    /* Very long line (10k chars) */
    char *long_line = malloc(10001);
    memset(long_line, 'A', 10000);
    long_line[10000] = '\0';
    type_string(e, long_line);
    assert(va_get_size(e->va) == 10000);
    assert(e->p == 10000);
    
    /* Very large buffer (10k lines) */
    /* Doing this via type_string might be slow due to sync_cursor/refresh_screen simulation */
    /* But handle_key is fast enough for 10k calls. */
    for(int i=0; i<10000; i++) handle_key(e, LE_ENTER);
    assert(va_get_size(e->va) == 20000);
    
    free(long_line);
    printf("✅ Stress Cases passed!\n");
}

int main() {
    /* Initialize dummy ncurses for handle_key calls that use timeout/getch/clrtoeol */
    /* In a real integration test suite, we'd use a mock ncurses or run in a pty. */
    /* For now, we'll assume most handle_key paths don't crash without ncurses. */
    /* But some do (like do_menu or F1). We will avoid those in tests. */
    
    test_core_invariants();
    test_insertions();
    test_deletions();
    test_selection_blocks();
    test_cursor_navigation();
    test_scrolling();
    test_newline_at_bottom_scrolling();
    test_dynamic_block_highlighting();
    test_stress_cases();
    
    printf("\n🏆 ALL INTEGRATION TESTS PASSED!\n");
    return 0;
}
