   /*--------------------------------------------------------------*/
  /* Little Editor                                                */
 /*  by Sean Fuller - 1990                                       */
/*--------------------------------------------------------------*/
/*#define DEBUG*/

#define FARNULL ((unsigned char *)0)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <ctype.h>
#include <ncurses.h>
#include <unistd.h>

#define HARD_RETURN '\n'
#define SOFT_RETURN 20
#define is_newline(c) (c == HARD_RETURN || (wrap && c == SOFT_RETURN))
#define UNKNOWN (-1)

#define NORMAL 1
#define MARKED 2
#define PROMPT 3

  /*--------------------------*/
 /* KEY/SCANCODE DEFINITIONS */
/*--------------------------*/
#define F1 KEY_F(1)
#define F2 KEY_F(2)
#define F3 KEY_F(3)
#define F4 KEY_F(4)
#define F5 KEY_F(5)
#define F6 KEY_F(6)
#define ENTER 10
#define CNTRLY 25

#define ALTM   'm'
#define ALTB   'b'
#define ALTC   'c'
#define ALTD   'd'
#define ALTW   'w'
#define ALTU   'u'

#define UP     KEY_UP
#define DOWN   KEY_DOWN
#define LEFT   KEY_LEFT
#define RIGHT  KEY_RIGHT
#define PAGEUP KEY_PPAGE
#define PAGEDOWN KEY_NPAGE
#define DELETE KEY_DC
#define END    KEY_END
#define TAB    9
#define INSERT KEY_IC
#define BACKSPACE KEY_BACKSPACE
#define TOF    0x8400
#define BOF    0x7600
#define ESCAPE 27
#define CNTRLBACKSPACE 0x7f
#define HOME KEY_HOME
#define ASIZE 256

/* Custom internal keys for TOF/BOF */
#define TOF_KEY 1001
#define BOF_KEY 1002
#undef TOF
#undef BOF
#define TOF TOF_KEY
#define BOF BOF_KEY

#define NUM_ARGS  1
#define FILENAME_ARG_NUM 1
#ifndef TRUE
#define TRUE         1
#endif
#ifndef FALSE
#define FALSE        0
#endif
#ifndef ERR
#define ERR          (-1)
#endif
#ifndef OK
#define OK           0
#endif

/*------------------------------------------------------------*/
/* EDITING BOUNDARY                                           */
/* Note: bottom + 1 is used for information and special input */
/*       The editor was written to work inside a window       */
/*------------------------------------------------------------*/
int SCR_RIGHT;
int SCR_LEFT     = 0;
int SCR_TOP      = 1;
int SCR_BOTTOM;
int SCR_HEIGHT;
int SCR_WIDTH;

int HALF_LINE_WIDTH = 40;
int LINE_WIDTH = 80;

/* Screen colors */
int ATTRIBUTE  =  1;

/* string length is for input strings */
#define STRING_LEN   80

/* buffer sizes and the largest memshift for shifting huge arrays */
#define LINE_BUFFER_SIZE   4096
#define READ_BUFFER_SIZE   10000
#define WRITE_BUFFER_SIZE  READ_BUFFER_SIZE
#define LARGEST_MOVE       60000

/* Used for huge memory shifts in order to insure no data loss */
#define FORWARD 1
#define BACKWARD (-1)
#define NOT_FOUND (-1)

/* globals used for direct screen writes */
int _offset;
                       
int wrap = FALSE;
#define farmemcpy(a, b, c) memcpy((a),(b),(c))
#define farmemmove(a, b, c) memmove((a),(b),(c))

void poscurs(int row, int col)
{
   move(row, col);
}

void cursblk() { curs_set(2); }
void curslin() { curs_set(1); }
void cursoff() { curs_set(0); }
void curson() { curs_set(1); }

void scroll_down(int top_row, int bottom_row)
{
   setscrreg(top_row, bottom_row);
   scrl(-1);
   setscrreg(0, LINES - 1);
}

void scroll_up(int top_row, int bottom_row)
{
   setscrreg(top_row, bottom_row);
   scrl(1);
   setscrreg(0, LINES - 1);
}

void color(int attr)
{
   ATTRIBUTE = attr;
   if (has_colors()) {
      attrset(COLOR_PAIR(attr)); /* Using attrset for cleaner state */
   }
}

void update_scr_values() {
   if (COLS > 0) {
      SCR_WIDTH = COLS;
      SCR_RIGHT = COLS - 1;
   } else {
      SCR_WIDTH = 80;
      SCR_RIGHT = 79;
   }
   if (LINES > 0) {
      SCR_HEIGHT = LINES;
      SCR_BOTTOM = LINES - 2;
   } else {
      SCR_HEIGHT = 24;
      SCR_BOTTOM = 22;
   }
   HALF_LINE_WIDTH = SCR_WIDTH / 2;
   LINE_WIDTH = SCR_WIDTH;
}

void clear_screen()
{
   clear();
}

void clear2(int attribute)
{
   color(attribute);
   clear();
}

void addstr_curses(char *s)
{
   if ( s == NULL ) return;
   printw("%s", s);
}

#undef addstr
#define addstr(s) addstr_curses(s)
/* Removed redundant addch macro that might conflict with ncurses */

  /*--------------------------------------------------------------*/
 /* clear the bottom line of the screen                          */
/*--------------------------------------------------------------*/
void clear_bottom()
{
#ifdef USE_BIOS
   move(SCR_BOTTOM+1, SCR_LEFT);
   writechs(' ', PROMPT, SCR_WIDTH);
   color(PROMPT);
#else
   int i;
   color(PROMPT);
   move(SCR_BOTTOM+1,SCR_LEFT);
   for (i = SCR_LEFT; i <= SCR_RIGHT; i++) addch(' ');
   move(SCR_BOTTOM+1,SCR_LEFT);
#endif
}

void clear_top()
{
#ifdef USE_BIOS
   move(SCR_TOP-1, SCR_LEFT);
   writechs(' ', PROMPT, SCR_WIDTH);
   color(PROMPT);
#else
   int i;
   color(PROMPT);
   move(SCR_TOP-1,SCR_LEFT);
   for (i = SCR_LEFT; i <= SCR_RIGHT; i++) addch(' ');
   move(SCR_TOP-1,SCR_LEFT);
#endif
}

  /*------------------------------------*/
 /* show message and wait for keypress */
/*------------------------------------*/
void editor_pause(char *msg)
{
   clear_bottom();
   addstr(msg);
   addstr(" [press a key]");
   refresh();
   getch();
   cursoff();
}

  /*-----------------------------------------------------------------------*/
 /* build_TD1(): constructs the delta 1 shift table from a pattern string */
/*-----------------------------------------------------------------------*/
void build_TD1(char *pstr, int TD1[ASIZE])
{
   int i, plen = strlen(pstr), p, plen_1 = plen + 1;
   for (i=0; i<ASIZE; i++)
      TD1[i] = plen_1;
   for (p=0; pstr[p]; p++)
      TD1[ (unsigned char)pstr[p] ] = plen - p;
}

  /*-----------------------------------------------------------------------*/
 /* QSEARCH(search_string,body_of_text,search_string_len,size_of_text)    */
/*-----------------------------------------------------------------------*/
/* the simplified quick search function                                  */
/*   pstr  = string to be searched for                                   */
/*   text  = body of text to be searched in                              */
/*   tlen  = length of body of text                                      */
/*   start = starting position in text for search                        */
/*-----------------------------------------------------------------------*/
long qsearch(char *pstr, char *text, long tlen, long tx)
{
   char *p;
   long t;
   int plen = strlen(pstr), TD1[ASIZE];
   build_TD1(pstr, TD1);
   clear_bottom();
   addstr("Searching ...");
   while (tx + plen <= tlen) { /* while enough of text is left */
      for (p=pstr, t=tx; *p; p++, t++) {   /* scan pattern string */
         if (*p != text[t]) break;         /* mismatch, so stop */
      }
      if (*p == 0) return tx; /* got string return index */
      /* no substring match, so shift to next text location */
      tx += TD1[ (int)text[tx + plen] ];
   }
   return NOT_FOUND;
}

  /*--------------------------------------------------------------*/
 /* HUGEMEMSHIFT(destination,source,size,direction)              */
/*--------------------------------------------------------------*/
/* shift memory in the huge array that is the backbone of a     */
/* virtual array.  This is necessary becuase of the memory      */
/* segmentation of an x86, so memmove won't work (move in chunks*/
/*--------------------------------------------------------------*/
void hugememshift(char *dest, char *src, long n, int d)
{
   if (n <= 0) return;
   memmove(dest, src, n);
}
   
  /*--------------------------------------------------------------*/
 /* Virtual Array used for main edit buffer                      */
/*--------------------------------------------------------------*/
/* The virtual array is composed of two parts                   */
/*       1) a large primary buffer                              */
/*       2) a smaller secondary buffer                          */
/* The secondary buffer is where insertions and deletions are   */
/* made so that the shifting of memory is minimized.  The       */
/* secondary buffers contents come from a place in the primary  */
/* buffer marked by from and to.  If a shift-requiring operation*/
/* is to be performed on the virtual buffer, then the postion   */
/* that is to be operated on must be located in the secondary   */
/* buffer.  If it is not then the secondary buffer is unloaded  */
/* of its current contents and reloaded at a point that encom-  */
/* passes the postion that will be affected.  When the secondary*/
/* buffer is unloaded the primary buffer may be shifted so that */
/* the secondary buffers current contents fit between the from  */
/* and to locations that were recorded when the secondary was   */
/* previously loaded.                                           */
/* Note: it is o.k. to unload the buffer when it is not loaded  */
/*       and the buffer will automatically unload when its size */
/*       reaches 0 or when it reaches its maximum size          */
/*--------------------------------------------------------------*/
typedef struct {
                        /*----------------------------------------------*/
   char *a;             /* a is the main buffer                         */
   long max_a_size;     /* maximum size a can reach                     */
   long cur_a_size;     /* the current size of a                        */
   char *buf;           /* buf is the secondary buffer                  */
   int  max_buf_size;   /* maximum size of the secondary buffer         */
   int  cur_buf_size;   /* current size of the secondary buffer         */
   long from;           /* from and to are where buf contents came from */
   long to;             /*    within the main buffer (a)                */
                        /*----------------------------------------------*/
} Virtual_Array;

  /*--------------------------------------------------------------*/
 /* Create a new Virtual Array Object                            */
/*--------------------------------------------------------------*/
Virtual_Array *va_make()
{
   Virtual_Array *v;
   v = malloc(sizeof(Virtual_Array));
   if (v == NULL) {
      addstr("\nOut of Memory\n");
      exit(ERR);
   }
   /* On Linux, we can just allocate a large buffer or use a reasonable limit */
   v->max_a_size = 1024 * 1024 * 10; /* 10 MB for now */
   v->a = malloc(v->max_a_size + 1);
   if (v->a == NULL) {
      addstr("\nOut of Memory\n");
      exit(ERR);
   }
   v->buf   = malloc(LINE_BUFFER_SIZE + 1);
   if (v->buf == NULL) {
      addstr("\nOut of Memory\n");
      exit(ERR);
   }
   v->cur_buf_size  = 0;
   v->cur_a_size    = 0;
   v->max_buf_size = LINE_BUFFER_SIZE;
   return v;
}

void va_clear(Virtual_Array *a)
{
   a->cur_buf_size = 0;
   a->cur_a_size = 0;
}

  /*---------------------------------------------------------------*/
 /* is the character at index location i in the secondary buffer? */
/*---------------------------------------------------------------*/
char va_in_buf(Virtual_Array *a, long i)
{
   if (a->cur_buf_size == 0) {
      return FALSE;
   }
   if (i >= a->from && i < a->from + a->cur_buf_size) {
      return TRUE;
   }
   return FALSE;
}

  /*---------------------------------------------------------------*/
 /* put what is in the secondary buffer back into the main buffer */
/*---------------------------------------------------------------*/
void va_unload(Virtual_Array *a)
{
   long shift_to;
   long shift_len;
   if (a->cur_buf_size == 0) return;
   shift_to = a->from + (long)a->cur_buf_size - 1;
   shift_len = a->cur_a_size - a->to + 1;
   if (shift_to < a->to) 
      hugememshift(&(a->a[shift_to]), &(a->a[a->to]), shift_len, FORWARD);
   else if (shift_to > a->to)
      hugememshift(&(a->a[shift_to]), &(a->a[a->to]), shift_len, BACKWARD);
   farmemcpy(&(a->a[a->from]), a->buf, a->cur_buf_size);
   a->cur_buf_size = 0;
   a->cur_a_size = shift_to - a->to + a->cur_a_size;
}

  /*--------------------------------------------------------------*/
 /* return the current size of the virtual array a               */
/*--------------------------------------------------------------*/
long va_get_cur_size(Virtual_Array *a)
{
   if (a->cur_buf_size == 0) return a->cur_a_size;
   return a->cur_a_size + a->from + a->cur_buf_size - a->to - 1;
}

  /*----------------------------------------------------------------------*/
 /* load the secondary buffer from the primary buffer central to point p */
/*----------------------------------------------------------------------*/
void va_load(Virtual_Array *a, long p)
{
   int load_size;
   long max_load_size;
   if (a->cur_buf_size > 0) va_unload(a);
   load_size = a->max_buf_size/2;
   max_load_size = va_get_cur_size(a) - p;
   if (max_load_size <= 0) return;
   if (max_load_size < load_size) load_size = (int)max_load_size;
   a->cur_buf_size = load_size;
   farmemcpy(a->buf, &(a->a[p]), load_size);
   a->from = p;
   a->to = p + load_size - 1;
}

/*--------------------------------------------------------------*/
/* insert character c into virtual buffer a at point p          */
/* everything from p on down will be shifted down               */
/*--------------------------------------------------------------*/
void va_ins(Virtual_Array *a, long p, char c)
{
   int ins_p;
   if (va_in_buf(a, p) == FALSE || a->cur_buf_size == a->max_buf_size
      || a->cur_buf_size == 0) va_load(a, p);
   if (a->cur_buf_size == 0) {
      a->cur_a_size++;
      a->a[p] = (char)c;
      return;
   }
   ins_p = (int)(p - a->from);
   memmove(&(a->buf[ins_p+1]), &(a->buf[ins_p]),
            a->cur_buf_size - ins_p + 1);
   a->buf[ins_p] = (char)c;
   a->cur_buf_size = a->cur_buf_size + 1;
}

  /*--------------------------------------------------------------*/
 /* delete the character at point p in virtual array a           */
/*--------------------------------------------------------------*/
void va_del(Virtual_Array *a, long p)
{
   int del_p;
   if (va_in_buf(a, p) == FALSE || a->cur_buf_size == 0) va_load(a, p);
   if (a->cur_buf_size == 0) return;
   del_p = (int)((long)p - a->from);
   memmove(&(a->buf[del_p]), &(a->buf[del_p+1]), a->cur_buf_size - del_p + 1);
   a->cur_buf_size--;
   if (a->cur_buf_size == 0) {
      hugememshift(&(a->a[a->from]), &(a->a[a->to+1]),
            a->cur_a_size - a->to, FORWARD);
      a->cur_a_size = a->cur_a_size - (a->to - a->from + 1);
   }
}

  /*--------------------------------------------------------------*/
 /* return the character in a virtual array at virutal point i   */
/*--------------------------------------------------------------*/
char va_get(Virtual_Array *a, long i)
{
   if (a->cur_buf_size == 0)
      return a->a[i];
   else if (i < a->from)
      return a->a[i];
   else if (i < a->from + (long)(a->cur_buf_size))
      return a->buf[(int)(i - a->from)];
   else
      return a->a[a->to - ((long)a->cur_buf_size + a->from) + i + 1];
}

  /*--------------------------------------------------------------*/
 /* put the character c in virtual position i in virtual array a */
/*--------------------------------------------------------------*/
void va_put(Virtual_Array *a, long i, char c)
{
   if (a->cur_buf_size == 0 || i < a->from)
      a->a[i] = (char)c;
   else if (i < a->from + (long)(a->cur_buf_size))
      a->buf[(int)(i - a->from)] = (char)c;
   else
      a->a[a->to - ((long)a->cur_buf_size + a->from) + i + 1] = (char)c;
}

  /*--------------------------------------------------------------*/
 /* set the current size of the virtual array.                   */
/*--------------------------------------------------------------*/
void va_put_cur_size(Virtual_Array *a, long l)
{
   if (a->cur_buf_size > 0) va_unload(a);
   a->cur_a_size = l;
}

/*--------------------------------------------------------------*/
/* display what shows of the line starting at column col and    */
/* going up to the right of the screen                          */
/*--------------------------------------------------------------*/
int display_line_part(Virtual_Array *main_buffer, long top, int col,
      int block_marked, long block_start, long block_end)
{
   char c;
#ifndef USE_BIOS
   int i;
#endif
   long filesize = va_get_cur_size(main_buffer);
   color(NORMAL);   
   /* print line */
   while (c = va_get(main_buffer,top), !is_newline(c)
         && col <= SCR_RIGHT && top < filesize) {
      if (block_marked) {
         if (top >= block_start && top <= block_end) color(MARKED);
         else color(NORMAL);
      }
      addch(c);
      col++;
      top++;
   }
#ifdef USE_BIOS
   writechs(' ', NORMAL, SCR_RIGHT - col + 1);
#else
   color(NORMAL);
   for (i=col; i<=SCR_RIGHT; i++) addch(' ');
#endif
   return col;
}
                  
/*--------------------------------------------------------------*/
/* display the line in the main buffer starting at top index    */
/* with the displayed part of the line starting at line start   */
/*--------------------------------------------------------------*/
long display_line(Virtual_Array *main_buffer, long top, int line_start,
      int block_marked, long block_start, long block_end)
{
   int i, col=SCR_LEFT;
   long filesize = va_get_cur_size(main_buffer);
   char c;
   color(NORMAL);   
   /* scan up to line start */
   for (i = 0; i < line_start
         && top < filesize
         && !is_newline(va_get(main_buffer,top)); i++) {
      top++;
   }
   /* print line */
   while (c = va_get(main_buffer,top), !is_newline(c)
         && col <= SCR_RIGHT && top < filesize) {
      if (block_marked) {
         if (top < block_start) color(NORMAL);
         else if(top > block_end) color(NORMAL);
         else color(MARKED);
      }
      addch(c);
      col++;
      top++;
   }
   while (!is_newline(va_get(main_buffer, top))
         && top < filesize) {
      top++;
   }
   /* skip CR and set up for next line */
   top++;
#ifdef USE_BIOS
   writechs(' ', NORMAL, SCR_RIGHT - col + 1);
#else
   color(NORMAL);
   for (i=col; i<=SCR_RIGHT; i++) addch(' ');
#endif
   return top;
}
      
void strupr(char *s)
{
   while (*s) {
      *s = toupper((unsigned char)*s);
      s++;
   }
}

   /*--------------------------------------------------------------*/
  /* display a screen of text                                     */
 /*--------------------------------------------------------------*/
int display(Virtual_Array *main_buffer, long top,
              int line_start, long *bottom,
              int block_marked, long block_start, long block_end,
                char *filename)
{
    int row = SCR_TOP, col = SCR_LEFT, j, i;
    long filesize = va_get_cur_size(main_buffer);
    char *a = main_buffer->a;
    char c;
    char temp_fn[STRING_LEN+1];
    update_scr_values();
    *bottom = top;
    va_unload(main_buffer); /* this speeds buffer reading */
    clear_bottom();
    addstr("[F1]=Help [Esc]=Menu");
    clear_top();
    addstr("File: ");
    strcpy(temp_fn, filename);
    strupr(temp_fn);
    addstr(temp_fn);
    color(NORMAL);   
   while (row <= SCR_BOTTOM
         && top <= filesize) {
      col = SCR_LEFT;
      move(row, col);
      *bottom = top;

      /* scan up to line start */
      for (i = 0; i < line_start
            && top < filesize
            && !is_newline(a[top]); i++) {
         top++;
      }

      /* print line */
      while (c = a[top], !is_newline(c)
            && col <= SCR_RIGHT
            && top < filesize) {
         if (block_marked) {
            if (top < block_start) color(NORMAL);
            else if(top > block_end) color(NORMAL);
            else color(MARKED);
         }
         addch(c);
         col++;
         top++;
      }

      /* skip up to CR or EOF */
      while (!is_newline(a[top])
            && top < filesize) {
         top++;
      }

      /* skip CR and set up for next line */
      top++;
      row++;
#ifdef USE_BIOS
      writechs(' ', NORMAL, SCR_RIGHT - col + 1);
#else
      color(NORMAL);
      for (i=col; i<=SCR_RIGHT; i++) addch(' ');
#endif
   }
   for (j = row; j <= SCR_BOTTOM; j++) {
      move(j, SCR_LEFT);
#ifdef USE_BIOS
      writechs(' ', NORMAL, SCR_WIDTH);
#else
      for (i = SCR_LEFT; i <= SCR_RIGHT; i++) addch(' ');
#endif
   }
   return row-1;
}

  /*--------------------------------------------------------------*/
 /* read the file into the main_buffer                           */
/*--------------------------------------------------------------*/
long read_file(char *filename, Virtual_Array *the_main_buffer)
{
   int count;
   FILE* fin;
   char read_buffer[READ_BUFFER_SIZE+1];
   long filesize = 0;
   char *main_buffer = the_main_buffer->a;
   va_clear(the_main_buffer);
   fin = fopen(filename, "r");
   if (fin == NULL) {
      editor_pause("File does NOT exist");
      return 0;
   }
   clear_bottom();
   addstr("Reading ");
   addstr(filename);
   while ((count = fread(read_buffer, sizeof(char), READ_BUFFER_SIZE, fin)) > 0) {
      if (filesize + count > the_main_buffer->max_a_size) {
         editor_pause("File too big");
         break;
      }
      memcpy(main_buffer + filesize, read_buffer, count);
      filesize += count;
      sprintf(read_buffer, "%ld", filesize);
      clear_bottom();
      addstr(read_buffer); addstr(" characters read ...");
   }
   fclose(fin);
   the_main_buffer->cur_a_size = filesize;
   return filesize;
}

  /*--------------------------------------------------------------*/
 /* write the file                                               */
/*--------------------------------------------------------------*/
int write_file(char *filename, Virtual_Array *the_main_buffer)
{
   FILE* fout;
   long filesize = va_get_cur_size(the_main_buffer);
   char *main_buffer = the_main_buffer->a;
   va_unload(the_main_buffer);
   fout = fopen(filename, "w");
   if (fout == NULL) {
      editor_pause("Write FAILED");
      return ERR;
   }
   clear_bottom();
   addstr("Writing ");
   addstr(filename);
   fwrite(main_buffer, sizeof(char), filesize, fout);
   fclose(fout);
   return OK;
}

  /*---------------------------------------------------------------*/
 /* return the beginning point of the next line up from top index */
/*---------------------------------------------------------------*/
int up(Virtual_Array *main_buffer, long *top)
{
   long current = *top;
   if (current <= 0) return FALSE;
   current--; /* move to previous CR */
   /* skip up to start of line */
   while (!is_newline(va_get(main_buffer,current-1))
         && current > 0) {
      current--;
   }
   *top = current;
   return TRUE;
}

  /*----------------------------------------------------------------*/
 /* return the index position of the next line down from top index */
/*----------------------------------------------------------------*/
int down(Virtual_Array *main_buffer, long *top)
{
   long current = *top;
   long filesize = va_get_cur_size(main_buffer);
   while (!is_newline(va_get(main_buffer,current))
      && current < filesize) {
      current++;
   }
   current++;
   if (current <= filesize) {
      *top = current;
      return TRUE;
   }
   else return FALSE;
}
                     
  /*--------------------------------------------------------------*/
 /* scroll the two indexes top and current up in unison          */
/*--------------------------------------------------------------*/
void pageup(Virtual_Array *main_buffer, long *top, long *current,
   int *row)
{
   int i, lines = SCR_BOTTOM - SCR_TOP - *row;
   for (i=0; i<lines; i++) {
      if (up(main_buffer, top) == FALSE) break;
   }
   *current = *top;
   *row = SCR_TOP;
}

  /*--------------------------------------------------------------*/
 /* prompt user and get a string                                 */
/*--------------------------------------------------------------*/
void get_input(char *prompt, char *str)
{
   clear_bottom();
   addstr(prompt);
   curson();
   echo();
   getnstr(str, STRING_LEN);
   noecho();
   cursoff();
}

  /*-------------------------------------------------------------*/
 /* if a block has been marked call this function when deleting */
/*-------------------------------------------------------------*/
void adj_blk_del(long current, int *block_marked, long *block_start,
                        long *block_end)
{
   if (*block_marked) {
      if (current < *block_start) {
         *block_start = *block_start - 1;
         *block_end   = *block_end   - 1;
      }
      else if (current >= *block_start && current <= *block_end) {
         *block_end = *block_end - 1;
         if (*block_end < *block_start) *block_marked = FALSE;
      }
   }
}

  /*-------------------------------------------------------------*/
 /* if a block has been marked call this function when inserting*/
/*-------------------------------------------------------------*/
void adj_blk_ins(long current, int block_marked, long *block_start,
                        long *block_end)
{
   if (block_marked) {
      if (current < *block_start) {
         *block_start = *block_start + 1;
         *block_end   = *block_end   + 1;
      }
      else if (current >= *block_start && current <= *block_end) {
         *block_end = *block_end + 1;
      }
   }
}
                        
  /*-------------------------------------------------------------*/
 /* block copy function                                         */
/*-------------------------------------------------------------*/
void blk_cpy(Virtual_Array *main_buffer,
         long *bs, long *be, long dest)
{
   long src = *be;
   char c;
   long block_start=*bs, block_end=*be;
   while (src >= block_start) {
      c = va_get(main_buffer, src);
      if (c != SOFT_RETURN) {
         va_ins(main_buffer, dest, c);
      }
      if (dest < block_start) {
         block_start++;
         src++;
         block_end++;
      }
      else if (dest >= block_start && dest <= block_end) {
         src++;
         block_end++;
      }
      src--;
   }
   *bs = block_start;
   *be = block_end;
}

  /*-------------------------------------------------------------*/
 /* block delete function                                       */
/*-------------------------------------------------------------*/
void blk_del(Virtual_Array *main_buffer,
         long block_start, long src)
{
   while (src >= block_start) {
      va_del(main_buffer, block_start);
      src--;
   }
}

  /*-------------------------------------------------------------*/
 /* return true if current is inside the block otherwise false  */
/*-------------------------------------------------------------*/
int in_block(long block_start, long block_end, long current)
{
   return (current >= block_start && current <= block_end);
}

void wrap_all(Virtual_Array *main_buffer, int *block_marked,
               long *block_start, long *block_end)
{
   long temp_index = 0;
   char temp_char;
   int i=0;
   long filesize = va_get_cur_size(main_buffer);
   clear_bottom();
   addstr("Wrapping ...");
   while (temp_char = va_get(main_buffer, temp_index),
         temp_index < filesize) {
      if (temp_char == SOFT_RETURN) {
         adj_blk_del(temp_index, block_marked, block_start, block_end);
         va_del(main_buffer, temp_index);
         filesize--;
      }
      i++; temp_index++;
      if (temp_char == HARD_RETURN) {
         i = 0;
         temp_index++;
      }
      if (i > LINE_WIDTH - 1 && temp_index < filesize) {
         temp_index--;
         i--;
         while (va_get(main_buffer, temp_index) != ' '
               && i > HALF_LINE_WIDTH) {
            temp_index--; i--;
         }
         temp_index++;
         adj_blk_ins(temp_index, *block_marked, block_start, block_end);
         va_ins(main_buffer, temp_index, SOFT_RETURN);
         temp_index++; filesize++;
         i = 0;
      }
   }
}
         
void unwrap_all(Virtual_Array *main_buffer, int *block_marked,
               long *block_start, long *block_end)
{
   long temp_index = 0;
   long filesize = va_get_cur_size(main_buffer);
   clear_bottom();
   addstr("Unwrapping ...");
   while (temp_index < filesize) {
      if (va_get(main_buffer, temp_index) == SOFT_RETURN) {
         adj_blk_del(temp_index, block_marked, block_start, block_end);
         va_del(main_buffer, temp_index);
         filesize--;
      }
      temp_index++;
   }
}

void print(Virtual_Array *main_buffer)
{
   long temp_index = 0, filesize = va_get_cur_size(main_buffer);
   char str[STRING_LEN+1], c = 0;
   int left_margin, i, top_margin, bottom_margin, lines_per_page, page;
   int line, line_spacing, col, page_width;
   FILE *printer;
   clear2(NORMAL);
   do {
      get_input("Page Width (default=80)? ", str);
      clear2(NORMAL);
      page_width = atoi(str);
      if (page_width <= 0) page_width = 80;
      get_input("Left Margin (default=7)? ", str);
      left_margin = atoi(str);
      if (left_margin <= 0) left_margin = 7;
      if (left_margin >= page_width)
         editor_pause("You must allow for at least 1 character per line.");
   } while (left_margin >= page_width);
   get_input("Line spacing (default=1)? ", str);
   line_spacing = atoi(str);
   if (line_spacing < 1) line_spacing = 1;
   do {
      get_input("Lines per page (default=66)? ", str);
      clear2(NORMAL);
      lines_per_page = atoi(str);
      if (lines_per_page <= 0) lines_per_page = 66;
      get_input("Top Margin (default=5)? ", str);
      top_margin = atoi(str);
      if (top_margin < 0) top_margin = 5;
      get_input("Bottom Margin (default=5)? ", str);
      bottom_margin = atoi(str);
      if (bottom_margin < 0) bottom_margin = 5;
      i = lines_per_page - (top_margin + bottom_margin);
      if (i < 1)
         editor_pause("You must allow for at least 1 line per page.");
   } while (i < 1);
   bottom_margin = lines_per_page - bottom_margin + 1;
   clear2(NORMAL);
   clear_bottom();
   addstr("Printing to file 'le_print.txt' ...");
   printer = fopen("le_print.txt", "w");
   if (printer == NULL) {
      editor_pause("Printer unavailable");
   }
   else {
      line = 0; page = 1;
      while (line < top_margin) {
         fputc('\n', printer);
         line++;
      }
      for (col=0; col<left_margin; col++) fputc(' ', printer);
      while (temp_index < filesize) {
         c = va_get(main_buffer, temp_index);
         if (is_newline(c) || col > page_width) {
            fputc('\n', printer);
            line++;
            for (i=1; i<line_spacing
                  && line < bottom_margin; i++, line++) fputc('\n', printer);
            if (line >= bottom_margin) {
               while (line < lines_per_page) { fputc('\n', printer); line++;}
               if (temp_index + 1 >= filesize) break;
               line = 0;
               while (line < top_margin) {
                  fputc('\n', printer);
                  line++;
               }
               sprintf(str, "%d", page);
               strcpy(str + strlen(str), " page(s) printed");
               clear_bottom();
               addstr(str);
               page++;
            }
            for (col=0; col<left_margin; col++) fputc(' ', printer);
         }
         else { fputc(c, printer); col++; }
         temp_index++;
      }
      fputc(c, printer);
      fclose(printer);
   }
}

  /*-------------------------------------------------------------------*/
 /* FUNCTIONS(...): extended editor functions                         */
/*-------------------------------------------------------------------*/
int functions(char *filename, char *str, Virtual_Array *main_buffer,
              int *line_start, int *p, int *row, long *top, long *bottom,
              long *current, int *block_marked, long *block_start,
               long *block_end)
{
   char line[STRING_LEN + 1];
   char str2[STRING_LEN + 1];
   int c, len_str, len_str2, i;
   long temp_index, l, num_replaced=0, filesize;
   clear_bottom();
   addstr("[S]ave [W]rite [L]oad [F]ind [N]ext [G]oto [Q]uit [P]rint");
   addstr(" [C]hange [D]os");
   va_unload(main_buffer);
   do {
      c = toupper(getch());
   } while (c != 'Q' && c != 'S' && c != 'L' && c != 'C' && c != 'D'
         && c != 'P'
         && c != 'F' && c != 'G' && c != 'N' && c != 'W' && c != ESCAPE);
   if (c == 'S' && *filename == 0) c = 'W';
   switch (c) {
      case 'D':
         editor_pause("Exiting to shell ... type 'exit' to return");
         def_prog_mode();
         endwin();
         if (system(getenv("SHELL") ? getenv("SHELL") : "/bin/sh") == -1) {
            editor_pause("Error starting shell");
         }
         reset_prog_mode();
         refresh();
         break;
      case 'P': /* Print */
         print(main_buffer);
         break;
      case 'L': /* load */
         *block_marked = FALSE;
         get_input("Load File? ",filename);
         read_file(filename, main_buffer);
         *p = 0; *line_start = 0; *top = 0; *bottom = 0; *current = 0;
         *row = SCR_TOP;
         break;
      case 'S': /* save */
         write_file(filename, main_buffer);
         break;
      case 'W':
         get_input("Write File? ",line);
         write_file(line, main_buffer);
         break;
      case 'G': /* goto Line */
         get_input("Goto Line Number? ", line);
         l = atol(line) - 1;
         *current = 0;
         while(l > 0) {
            if (down(main_buffer, current) == FALSE) break;
            l--;
         }
         *top = *current; *bottom = *current;
         *row = SCR_TOP;
         *p = 0; *line_start = 0;
         break;
      case 'C':
         get_input("Original? ", str);
         if (*str == 0) break;
         get_input("Replacement? ", str2);
         len_str = strlen(str);
         len_str2 = strlen(str2);
         temp_index = 0;
         num_replaced = 0;
         filesize = va_get_cur_size(main_buffer);
         clear_bottom();
         while (temp_index < filesize && temp_index != NOT_FOUND) {
            va_unload(main_buffer);
            temp_index = qsearch(str, main_buffer->a, filesize,
                     temp_index);
            if (temp_index != NOT_FOUND) {
               addstr("Replacing ...");
               num_replaced++;
               /*==== remove old string =====*/
               for (i=0; i<len_str; i++) {
                  adj_blk_del(temp_index, block_marked, block_start,
                              block_end);
                  va_del(main_buffer, temp_index);
                  filesize--;
               }
               /*==== insert new string =====*/
               for (i=0; i<len_str2; i++) {
                  adj_blk_ins(temp_index, *block_marked, block_start,
                              block_end);
                  va_ins(main_buffer, temp_index, str2[i]);
                  temp_index++;
                  filesize++;
               }
            }
         }
         clear_bottom();
         sprintf(str2, "%ld", num_replaced);
         strcpy(str2+strlen(str2)," Occurrances Replaced");
         editor_pause(str2);
         *top = 0; *bottom = 0; *row = SCR_TOP;
         *p = 0; *line_start = 0; *current = 0;
         if (wrap)
            wrap_all(main_buffer, block_marked, block_start, block_end);
         break;
      case 'F': /* find */
         get_input("Search? ", str);
      case 'N': /* next */
         if (*str == 0) break;
         temp_index = qsearch(str, main_buffer->a,
                  va_get_cur_size(main_buffer),
                  *current + *p + 1);
         if (temp_index == NOT_FOUND) {
            editor_pause("Text NOT Found");
         }
         else {
            *top = temp_index;
            while(temp_index > 0
                  && !is_newline(main_buffer->a[temp_index - 1]))
               temp_index--;
            *p = (int)(*top - temp_index);
            *row = SCR_TOP;
            *top = temp_index;
            *bottom = temp_index;
            *current = temp_index;
         }
         break;
      case 'Q': /* quit */
         return ESCAPE;
   }
   return 0;
}

/*--------------------------------------------------------------*/
/* EDIT(filename)                                               */
/* this routine handles initialization of edit buffers and the  */
/* main event loop for the editor                               */
/*--------------------------------------------------------------*/
void edit(char *fn)
{
   /*-----------------|----------------------------------------------------*/
   /*    top          | index to character in top left corner of screen    */
   /*    current      | index to character at start of current line        */
   /*    bottom       | index of character at start of last line on screen */
   /*    line_start   | offset in lines where characters begin to appear   */
   /*                 | on the screen                                      */
   /*    p            | offset of cursor within current line               */
   /*    row          | row of cursor on screen                            */
   /*    col          | column of cursor on screen                         */
   /*    insert_mode  | is true if in insert mode otherwise overtype       */
   /*                 | mode is indicated                                  */
   /*    main_buffer  | this is the actual buffer object that has a very   */
   /*                 | complex internal behavior of its own               */
   /*    block_marked | this indicates whether a block has been marked     */
   /*                 | FALSE = no block marked                            */
   /*                 | 1     = block marked once (begin and end match)    */
   /*                 | 2     = block marked twice                         */
   /*    block_start  | index of start of block within main buffer         */
   /*    block_end    | index of end of block within main buffer           */
   /*    wrap_on      | true if in wrap mode otherwise false               */
   /*-----------------|----------------------------------------------------*/
   /* NOTE: each function must consider the effect that it might have on   */
   /*       each of the above attributes with the exception of ...         */
   /*          col is recomputed at the end of event loop                  */
   /*----------------------------------------------------------------------*/
   /* in wrap mode SOFT_RETURN is floatable while HARD_RETURN is the end   */
   /* of a paragraph and is not floatable                                  */
   /*----------------------------------------------------------------------*/
   Virtual_Array *main_buffer=NULL;
   long top=0, current=0, bottom=0, temp_index, filesize, l;
   int line_start=0;
   int temp_row, p=0, i, row=SCR_TOP, col=SCR_LEFT, insert_mode=TRUE;
   int c, block_marked=FALSE, keep_wrapping, changed, j;
   int num_CR_del, num_CR_ins, display_flag;
   long block_start = 0, block_end = 0, where_CR_was;
   char filename[STRING_LEN+1];
   char str[STRING_LEN+1];
   char line_width_str[STRING_LEN+1];
   char temp_char;

   /* set up editing buffer, read in file and display a screen of it */
   strncpy(filename, fn, STRING_LEN);
   filename[STRING_LEN] = 0;
   main_buffer = va_make();
   update_scr_values();
   if (*filename) read_file(filename, main_buffer);
   display(main_buffer, top, line_start, &bottom, block_marked,
         block_start, block_end, filename);
   refresh();
   cursblk();
   /*-----------------------------------------------------*/
   /*                    MAIN EVENT LOOP                  */
   /*-----------------------------------------------------*/
   do {
      display_flag = FALSE;
      update_scr_values();
      poscurs(row,col);
      refresh();
      curson();
      c = getch();
      
      /* Handle TOF/BOF via ESC+< and ESC+> (effectively ALT+< and ALT+>) */
      if (c == ESCAPE) {
         timeout(25);
         int c2 = getch();
         timeout(-1);
         if (c2 == '<' || c2 == ',') c = TOF;
         else if (c2 == '>' || c2 == '.') c = BOF;
         else if (c2 != ERR) ungetch(c2);
      }
      
      cursoff();

      switch (c) {
      case F1:
         clear2(NORMAL);
         addstr("ALTB    Marks the beginning of a block the first time\n");
         addstr("        Marks the end of a block the second time\n");
         addstr("        Unmarks the block every third time\n");
         addstr("ALTC    Insert a copy of the block at cursor\n");
         addstr("ALTM    Move block\n");
         addstr("ALTD    Delete block\n");
         addstr("ALTW    Wrap text and turn wrap on\n");
         addstr("ALTU    Unwrap text and turn wrap off\n");
         addstr("Ctrl+y  Delete Line\n");
         addstr("ESCAPE  Perform one of the following functions ...\n");
         addstr("   S=Save file    W=Write file   F=Find text\n");
         addstr("   L=Load file    G=Goto Line    Q=Quit Editor\n");
         addstr("   P=Print file   D=Dos Shell    C=Global Change\n");
         editor_pause("");
         display_flag = TRUE;
         break;
      case ALTU:
         wrap = FALSE;
         unwrap_all(main_buffer, &block_marked, &block_start, &block_end);
         display_flag = TRUE;
         current = 0; top = 0; bottom = 0; line_start = 0;
         row = SCR_TOP; col = SCR_LEFT; p = 0;
         break;
      case ALTW:
         wrap = TRUE;
         get_input("Width (default=66)? ", line_width_str);
         if (*line_width_str == 0) LINE_WIDTH = 66;
         else {
            LINE_WIDTH = atoi(line_width_str);
            if (LINE_WIDTH < 10) LINE_WIDTH = 10;
         }
         HALF_LINE_WIDTH = LINE_WIDTH/2;
         wrap_all(main_buffer, &block_marked, &block_start, &block_end);
         display_flag = TRUE;
         current = 0; top = 0; bottom = 0; line_start = 0;
         row = SCR_TOP; col = SCR_LEFT; p = 0;
         break;
      case ESCAPE: /*================ goto function menu ==============*/
         c = functions(filename, str, main_buffer, &line_start,
                        &p, &row, &top, &bottom, &current,
                        &block_marked, &block_start, &block_end);
         if (c != ESCAPE) display_flag = TRUE;
         break;
      case UP: /*==================== Scroll Up 1 line  ===============*/
         if (up(main_buffer, &current)) {
            row--;
            if (row < SCR_TOP) {
               va_unload(main_buffer); /* speed access? */
               row++;
               temp_index = top;
               up(main_buffer, &top);
               temp_row = SCR_TOP;
               filesize = va_get_cur_size(main_buffer);
               while (temp_row < SCR_BOTTOM && temp_index < filesize) {
                  c = va_get(main_buffer, temp_index);
                  if (is_newline(c)) temp_row++;
                  temp_index++;
               }
               scroll_down(SCR_TOP, SCR_BOTTOM);
               if (temp_row >= SCR_BOTTOM) up(main_buffer, &bottom);
               move(SCR_TOP, SCR_LEFT);
               display_line(main_buffer, top, line_start,
                     block_marked, block_start, block_end);
            }
         }
         break;
      case DOWN: /*==================== Scroll Down 1 line ==============*/
         if (down(main_buffer, &current)) {
            row++;
            if (row > SCR_BOTTOM) {
               row--;
               down(main_buffer, &bottom);
               scroll_up(SCR_TOP, SCR_BOTTOM);
               down(main_buffer, &top);
               move(SCR_BOTTOM, SCR_LEFT);
               display_line(main_buffer, bottom, line_start,
                     block_marked, block_start, block_end);
            }
         }
         break;
      case PAGEUP: /*==================== Scroll Up 1 page  ===============*/
         va_unload(main_buffer);
         pageup(main_buffer, &top, &current, &row);
         display_flag = TRUE;
         break;
      case PAGEDOWN: /*================= Scroll down 1 page ==============*/
         if (current == top) { top = bottom; current = bottom; }
         else { top = current; row = SCR_TOP; }
         display_flag = TRUE;
         break;
      case LEFT: /*==================== move left 1 char  ===============*/
         if (p > 0) p--;
         break;
      case RIGHT: /*==================== move right 1 char ===============*/
         c = va_get(main_buffer, current + p);
         if (current + p < va_get_cur_size(main_buffer)
               && !is_newline(c)) p++;
         break;
      case INSERT: /*==================== toggle inser/overtype ===========*/
         insert_mode = !insert_mode;
         if (insert_mode) cursblk();
         else curslin();
         break;
      case HOME: /*========= goto beginning of line or top of page ======*/
         if (p == 0) { current = top; row = SCR_TOP; }
         else p = 0;
         break;
      case END: /*========== goto end of line or bottom of page ========*/
         c = va_get(main_buffer, current + p);
         if (is_newline(c)) {
            p = 0;
            current = bottom;
            line_start = 0;
            row = display(main_buffer, top, line_start, &bottom,
                  block_marked, block_start, block_end, filename);
         }
         else {
            filesize = va_get_cur_size(main_buffer);
            while(!is_newline(c)
                  && current + (long)p < filesize) {
               c = va_get(main_buffer, current + p);
               p++;
            }
         }
         break;
      case CNTRLY: /*==================== delete 1 line     ===============*/
         if (current < va_get_cur_size(main_buffer)) {
            p = 0; line_start = 0;
            /*==== delete characters until sitting on CR or EOF =======*/
            while (!is_newline(va_get(main_buffer, current))
                   && va_get_cur_size(main_buffer) > current) {
               adj_blk_del(current + p, &block_marked, &block_start,
                        &block_end);
               va_del(main_buffer, current);
            }
            /*=========== if on CR then delete it also ============*/
            if (va_get_cur_size(main_buffer) > current) {
               adj_blk_del(current + p, &block_marked, &block_start,
                        &block_end);
               va_del(main_buffer, current);
            }
            /*======== if now on EOF then go up if possible =========*/
            if (va_get_cur_size(main_buffer) <= current) {
               if (up(main_buffer, &current)) {
                  row--;
                  if (current < top) { top = current; row++; }
               }
            }
            display_flag = TRUE;
         }
         break;
      case BACKSPACE: /*=========== delete char behind cursor ============*/
         if (!insert_mode) { if (p > 0) p--; break; }
         if ( p > 0 ) {
            p--;
            col--;
            move(row, col);
         }
         else break;
         /* fall through to delete */
      case DELETE: /*========== delete char under the cursor ==============*/
         if (current + (long)p < va_get_cur_size(main_buffer)) {
            temp_char = va_get(main_buffer,current + (long)p);
            adj_blk_del(current + p, &block_marked, &block_start,
                        &block_end);
            va_del(main_buffer, current + (long)p);
            if (current + p < bottom) bottom--;
            display_line_part(main_buffer, current + (long)p, col,
                  block_marked, block_start, block_end);
            if (va_get_cur_size(main_buffer) > current + p
                     && is_newline(temp_char)) {
               if (row < SCR_BOTTOM) {
                  scroll_up(row + 1, SCR_BOTTOM);
                  if (down(main_buffer, &bottom)) {
                     move(SCR_BOTTOM, SCR_LEFT);
                     display_line(main_buffer, bottom, line_start,
                        block_marked, block_start, block_end);
                  }
               }
            }
         }
         break;
      case ENTER: /*==================== insert carriage return ==========*/
         if (insert_mode) {
            if (va_get_cur_size(main_buffer) <
                  main_buffer->max_a_size) {
               adj_blk_ins(current + p, block_marked, &block_start,
                        &block_end);
               va_ins(main_buffer, current + (long)p, '\n');
               color(NORMAL);
               for (i=col; i<=SCR_RIGHT; i++) addch(' ');
               if (row + 1 < SCR_BOTTOM) {
                  scroll_down(row + 1, SCR_BOTTOM);
                  temp_index = current + p;
                  temp_row = row;
                  filesize = va_get_cur_size(main_buffer);
                  while (temp_row < SCR_BOTTOM && temp_index < filesize) {
                     if (is_newline(va_get(main_buffer,temp_index))) temp_row++;
                     temp_index++;
                  }
                  if (temp_row == SCR_BOTTOM) up(main_buffer, &bottom);
                  else down(main_buffer, &bottom);
                  row++;
               }
               else if (row == SCR_BOTTOM) {
                  scroll_up(SCR_TOP, SCR_BOTTOM);
                  down(main_buffer, &top);
                  bottom = current + p + 1;
               }
               else {
                  row++;
                  move(SCR_BOTTOM, SCR_LEFT);
                  color(NORMAL);
                  for (i=SCR_LEFT; i<=SCR_RIGHT; i++) addch(' ');
                  bottom = current + p + 1;
               }
               current += p + 1;
               p = 0;
               move(row, SCR_LEFT);
               display_line(main_buffer, current, line_start,
                  block_marked, block_start, block_end);
            }
         }
         break;
      case ALTC: /*=========== Block Copy =============================*/
         if (block_marked && !in_block(block_start, block_end, current + p)) {
            clear_bottom(); addstr("Copying ...");
            blk_cpy(main_buffer, &block_start, &block_end, current + p);
            display_flag = TRUE;
         }
         break;
      case ALTD: /*=============== Block Delete =======================*/
         if (block_marked) {
            current = block_start;
            while(current > 0
               && !is_newline(va_get(main_buffer, current - 1))) {
               current--;
            }
            p = 0;
            top = current;
            bottom = current;
            line_start = 0;
            row = SCR_TOP;
            clear_bottom(); addstr("Deleting ...");
            blk_del(main_buffer, block_start, block_end);
            block_marked = FALSE;
            display_flag = TRUE;
         }
         break;
      case ALTM: /*=============== Block Move ==========================*/
         if (block_marked && !in_block(block_start, block_end, current + p)) {
            clear_bottom(); addstr("Moving ...");
            blk_cpy(main_buffer, &block_start, &block_end, current + p);
            blk_del(main_buffer, block_start, block_end);
            block_marked = FALSE;
            display_flag = TRUE;
         }
         break;
      case ALTB: /*================ Block Mark =========================*/
         if (block_marked == FALSE) {
            block_start  = current + p;
            block_end    = block_start;
            block_marked = 1;
         }
         else if (block_marked == 1) {
            l = current + p - 1;
            if (l > block_start) {
               block_end = l;
               block_marked = 2;
            }
            else editor_pause("Block end must be after start");
         }
         else {
            block_marked = FALSE;
         }
         display_flag = TRUE;
         break;
      case TOF: /*================= TOP OF FILE =================*/
         p = 0;       row = SCR_TOP;   current = 0;          top = 0;
         bottom = 0;  line_start = 0;  display_flag = TRUE;
         break;
      case BOF: /*==================== BOTTOM OF FILE ===============*/
         bottom = va_get_cur_size(main_buffer) - 1;
         if (bottom <= 0) bottom = 0;
         else {
            while(!is_newline(va_get(main_buffer,bottom - 1)) && bottom > 0)
               bottom--;
         }
         top = bottom;
         current = bottom;
         p = 0;
         row = SCR_TOP;
         line_start = 0;
         display_flag = TRUE;
         break;
      default: /*=========== insert or overtype a character ============*/
         if ((c > 255 || c < 32) && c != '\t') break;
         else {
            if (insert_mode
               || is_newline(va_get(main_buffer,current + (long)p))) {
               if (c == TAB) { i = 3 - p % 3; c = ' '; } else i = 1;
               do {
                  if (va_get_cur_size(main_buffer) <
                        main_buffer->max_a_size) {
                     adj_blk_ins(current + p, block_marked, &block_start,
                        &block_end);
                     va_ins(main_buffer, current + (long)p, (char)c);
                     display_line_part(main_buffer, current + p, col,
                        block_marked, block_start, block_end);
                     p++;
                     col++;
                     move(row,col);
                     if (current < bottom) bottom++;
                     refresh();
                  }
                  else {
                     editor_pause("Not Enough Memory");
                     display_flag = TRUE;
                     i = 0;
                  }
                  i--;
               } while (i > 0);
            }
            else {
               va_put(main_buffer,current + (long)p,(char)c);
               l = current + p;
               if (block_marked) {
                  if (l >= block_start && l <= block_end) color(MARKED);
                  else color(NORMAL);
               } else color(NORMAL);
               addch(c);
               p++;
               refresh();
            }
         }
         break;
      }

      filesize = va_get_cur_size(main_buffer);
      for (i=0; !is_newline(va_get(main_buffer,current + (long)i))
               && current + (long)i < filesize; i++);

      /*====================== handle wraping text =================*/
      if (wrap && (i > LINE_WIDTH || c == DELETE
            || c == CNTRLY || c == BACKSPACE || c == ENTER)) {
         /*
         ===== scan through buffer from current up until you hit a hard
         ===== return puting in new soft returns while taking out old
         ===== soft returns
         */
         if (i > LINE_WIDTH - 1) {
            temp_index = current + LINE_WIDTH - 1;
            i = LINE_WIDTH - 1;
         }
         else {
            temp_index = current + i;
         }
         where_CR_was   = UNKNOWN;
         keep_wrapping  = TRUE;
         changed        = FALSE;
         temp_row       = row;
         num_CR_ins     = 0;
         num_CR_del     = 0;
         while (temp_char = va_get(main_buffer, temp_index),
               temp_index < filesize
               && temp_char != HARD_RETURN
               && keep_wrapping) {
            if (temp_char == SOFT_RETURN) {
               adj_blk_del(temp_index, &block_marked, &block_start,
                        &block_end);
               va_del(main_buffer, temp_index);
               where_CR_was = temp_index;
               filesize--;
               num_CR_del++;
               continue;
            }
            /*
            ==== If the current lines length turns out to be bigger than the
            ==== maximum line length then scan left to find the place that a
            ==== soft return should be inserted and insert one.
            */
            i++; temp_index++;
            if (i > LINE_WIDTH - 1 && temp_index < filesize ) {
               temp_index--;
               i--;
               /*======= scan to previous break or 1/2 screen ======*/
               while (va_get(main_buffer, temp_index) != ' '
                     && i > HALF_LINE_WIDTH) {
                  temp_index--;
                  i--;
               }
               temp_index++;
               num_CR_ins++;
               if (temp_index == where_CR_was) keep_wrapping = FALSE;
               else changed = TRUE;
               adj_blk_ins(temp_index, block_marked, &block_start,
                             &block_end);
               va_ins(main_buffer, temp_index, SOFT_RETURN);
               if (temp_row <= SCR_BOTTOM) {
                  move(temp_row, SCR_LEFT);
                  display_line(main_buffer, temp_index - i - 1, line_start,
                     block_marked, block_start, block_end);
               }
               where_CR_was = UNKNOWN;
               temp_row++;
               temp_index++;
               filesize++;
               i = 0;
            }
         }
         /*
         ==== if something was wrapped then print the last possible
         ==== line that could have been wrapped
         */
         if ((changed || temp_char == HARD_RETURN || temp_index >= filesize)
               && temp_row <= SCR_BOTTOM) {
            if (va_get(main_buffer, temp_index) == HARD_RETURN
                  || temp_index >= filesize) {
               if (temp_index > current) temp_index--;
               while (temp_index > current) {
                  if (temp_index > current)
                     if (is_newline(va_get(main_buffer, temp_index - 1)))
                        break;
                  temp_index--;
               }
            }
            move(temp_row, SCR_LEFT);
            temp_index = display_line(main_buffer, temp_index, line_start,
                                      block_marked, block_start, block_end);
            temp_row++;
         }
         /*
         ====== if effect of wrap caused an inserting or deleting of lines
         ====== then the rest of the lines on the screen must be displayed
         */
         if (num_CR_ins != num_CR_del) {
            while (temp_row <= SCR_BOTTOM && temp_index < filesize) {
               move(temp_row, SCR_LEFT);
               temp_index = display_line(main_buffer, temp_index, line_start,
                  block_marked, block_start, block_end);
               temp_row++;
            }
            for (j = temp_row; j <= SCR_BOTTOM; j++) {
               move(j, SCR_LEFT);
               for (i = SCR_LEFT; i <= SCR_RIGHT; i++) addch(' ');
            }
         }

         /*============= recompute current line size ================*/
         for (i=0; !is_newline(va_get(main_buffer,current + i))
               && current + i < filesize; i++);
         /*
         ===== If the text was reformatted then reposition
         ===== cursor and display
         */
         if (changed) {
            if (i < p) {
               p = p - i;  row++;
               current = current + i + 1;
               if (row > SCR_BOTTOM) {
                  row--; down(main_buffer, &top);
                  display_flag = TRUE;
               }
            }
         }
      }
       /*============ make sure the cursor remains on screen ========*/
      if (p > i) p = i;
      if ( p >= SCR_WIDTH + line_start ) {
         line_start = p - (SCR_WIDTH >> 2) * 3;
         display_flag = TRUE;
      }
      else if ( p < line_start ) {
         line_start = p - ( SCR_WIDTH >> 2) * 3;
         if ( line_start < 0 ) line_start = 0;
         display_flag = TRUE;
      }
      col = p - line_start + SCR_LEFT;
      if (display_flag) display(main_buffer, top, line_start, &bottom,
                                 block_marked, block_start, block_end,
                                 filename);
         
   } while (c != ESCAPE);
}

  /*--------------------------------------------------------------*/
 /* main function checks arguments and calls edit function       */
/*--------------------------------------------------------------*/
int main(int argc, char *argv[])
{
   initscr();
   start_color();
   set_escdelay(25);
   raw();
   keypad(stdscr, TRUE);
   noecho();
   if (has_colors()) {
      init_pair(NORMAL, COLOR_WHITE, COLOR_BLUE);
      init_pair(MARKED, COLOR_WHITE, COLOR_RED);
      init_pair(PROMPT, COLOR_BLACK, COLOR_CYAN);
   }

   /* Initialize dynamic screen constants */
   update_scr_values();

   cursoff();
   clear2(NORMAL);
   color(MARKED);
   move(SCR_TOP - 1, SCR_LEFT + SCR_WIDTH/2 - 14);
   addstr("Little Editor - v 1.0 - 1990\n");
   if (argc != NUM_ARGS + 1) edit("");
   else edit(argv[FILENAME_ARG_NUM]);
   
   curson();
   curslin();
   endwin();
   return 0;
}
