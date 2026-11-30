// Copyright 2026 Omar Yasser <omaryasser_250@hotmail.com>
//
// Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
// associated documentation files (the “Software”), to deal in the Software without restriction,
// including without limitation the rights to use, copy, modify, merge, publish, distribute,
// sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all copies or
// substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT
// NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
// NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
// DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

#ifndef LVC_H
#define LVC_H

#include <assert.h>
#include <limits.h>
#include <ncurses.h>
#include <regex.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/param.h>
#include <time.h>
#include <unistd.h>

#define LVC_REFRESH_RATE 16
#define LVC_KEY_ESC 27
#define LVC_LINE_MAX 4096
#define LVC_LINES_CHUNK 4096
#define LVC_LINESOFFSETS_MAX 4096
#define LVC_SEARCH_MATCHES_MAX 4096
#define LVC_SCAN_LINES_FREAD_BUF_SIZE (1 * 1024 * 1024)

#define msleep(x) usleep(x * 1000)
#define ctrl(c) ((c) & 0x1F)

// clang-format off
#define print_info(fmt, ...) do { \
    print_debug("[%s] [%s:%d]: <info> ", gettimestr(), __FILE_NAME__, __LINE__);\
    print_debug(fmt, __VA_ARGS__);\
  } while (0)
// clang-format on

typedef enum {
  LVL_EMERGENCY,
  LVL_ALERT,
  LVL_CRITICAL,
  LVL_ERROR,
  LVL_WARNING,
  LVL_NOTICE,
  LVL_INFO,
  LVL_DEBUG,
  LVL_UNDEFINED,
  LVL_TOTAL,
} SevLvl;

enum {
  COLOR_ORANGE = 9,
  COLOR_GRAY = 10,
};

typedef struct {
  WINDOW *win;
  int x, y, h, w;
} WinRect;

typedef struct {
  FILE *fp;
  size_t cur_pos;
  int fd;
  char path[FILENAME_MAX];
} IFile;

typedef struct {
  int levels[LVL_TOTAL];
  int total;
} LogStats;

typedef struct {
  size_t num;
  long offset;
  uint32_t len;
  uint16_t rows;
  SevLvl lvl : 8;
} LogLine;

typedef struct {
  size_t line_n;
  int match_so;
  int match_eo;
} SearchMatch;

typedef struct {
  SearchMatch matches[LVC_SEARCH_MATCHES_MAX];
  size_t count;
  size_t cur;
  regex_t *regex;
  bool active;
} LogSearch;

typedef struct {
  LogLine data[LVC_LINESOFFSETS_MAX];
  size_t count;
} LinesOffsets;

typedef struct {
  size_t line;
  size_t vline;
} PagerCursor;

typedef struct {
  LinesOffsets all_offsets;
  LinesOffsets filtered_offsets;
  LinesOffsets *active_offsets;
  PagerCursor cursor;
  LogSearch search;
  size_t total_vlines;
  SevLvl cur_sev_lvl;
  bool filter_active;
} LogPager;

void print_usage();
void offsets_push(LinesOffsets *list, LogLine offset);
bool spool_stdin(IFile *ifile);
char *gettimestr();

void handle_input(chtype c, LogPager *pager, LogStats *stats, FILE *fp);
void draw_app(IFile *infile, LogPager *pager, LogStats *log_stats);
void draw_logs(FILE *fp, LogPager *pager);
void draw_stats(const char *fpath, LogStats *log_stats);
void draw_debug(LogPager *pager);
void draw_statusline();
void layout_wins();
void print_msg(const char *fmt, ...);
void print_debug(const char *fmt, ...);

void init_pager(FILE *fp, LogPager *pager);
void init_colors();

void move_view(FILE *fp, int cursor_delta, LogPager *pager);
void filter_logs_by_lvl(FILE *fp, LogPager *pager);
void clear_filter(LogPager *pager);

size_t scan_lines(FILE *fp, long start, long stop, size_t max, LinesOffsets *out);
int read_line(FILE *fp, LogPager *pager);
size_t read_logs(FILE *fp, LinesOffsets *list);
size_t read_logs_backwards(FILE *fp, LinesOffsets *list);
void read_logs_start(FILE *fp, LinesOffsets *list);
void read_logs_eof(FILE *fp, LinesOffsets *list);

void count_stats(FILE *log_f, LogStats *llc);
int parse_sevlvl(const char *line);
void jump_to_line(size_t total_line, FILE *fp, LogPager *pager);

size_t getvline(LinesOffsets *list, size_t idx);
uint16_t get_line_rows(size_t num, uint32_t len);
size_t get_total_vlines(LinesOffsets *list);
void recalc_line_rows(LogPager *pager);

bool search_file(FILE *fp, LogPager *pager);
bool goto_match(LogPager *pager, size_t k);
size_t build_matches(FILE *fp, LinesOffsets *loff, LogSearch *ls);
bool exec_pattern(const regex_t *regex, const char *s, size_t nmatches, regmatch_t *pmatch);
void highlight_matches(const char *str, LogSearch *search, int y, int x);
bool match_pattern(const char *str, const char *pattern);

#endif
