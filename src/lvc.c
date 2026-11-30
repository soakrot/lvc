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

#include "lvc.h"
#include <ctype.h>
#include <locale.h>

static IFile ifile = {0};
static Pager log_pager = {0};
static LogStats log_stats = {0};

WinRect stats_b_win, stats_c_win, log_win, statusline;

// OPTIONS
bool debug_mode = false;
bool line_nr = false;
bool icase = false;
bool more_msgs = false;
bool piped = false;
size_t buf_size = LVC_LINESOFFSETS_MAX;
FILE *debug_stream = NULL;

int main(int argc, char *argv[])
{
  ifile.fd = -1;

  if (parse_args(argc, argv) == -1) exit(EXIT_FAILURE);

  // Read input from a pipe
  if (ifile.fp == NULL) {
    if (isatty(STDIN_FILENO)) {
      print_usage();
      exit(EXIT_FAILURE);
    }
    else {
      // Redirect stdin to a temporary file in /tmp/lvc-XXXXXX
      if (!spool_stdin(&ifile)) {
        unlink(ifile.path);
        fclose(ifile.fp);
        exit(EXIT_FAILURE);
      }
      piped = true;
    }
  }

  FILE *tty = piped ? fopen("/dev/tty", "r") : stdin;
  if (tty == NULL) {
    perror("/dev/tty");
    exit(EXIT_FAILURE);
  }

  SCREEN *screen = newterm(NULL, stdout, tty);
  if (screen == NULL) {
    fprintf(stderr, "ERROR: %s(): failed to initialize newterm\n", __FUNCTION__);
    fclose(tty);
    exit(EXIT_FAILURE);
  }
  set_term(screen);

  cbreak();
  noecho();
  curs_set(0);
  keypad(stdscr, true);
  setlocale(LC_ALL, "");
  if (has_colors()) init_colors();
  count_stats(ifile.fp, &log_stats);
  if (layout_wins() < 0) exit(EXIT_FAILURE);
  if (init_pager(ifile.fp, &log_pager) < 0) {
    fprintf(
        stderr, "ERROR: %s(): buf_size is less or equal 0. buf_size=%zu\n", __FUNCTION__, buf_size
    );
    exit(EXIT_FAILURE);
  }
  draw_app(&ifile, &log_pager, &log_stats);

  chtype c = 0;
  while ((c = getch()) != 'q') {
    if (c == KEY_RESIZE) {
      layout_wins();
      recalc_line_rows(&log_pager);
    }

    handle_input(c, &log_pager, &log_stats, ifile.fp);
    draw_app(&ifile, &log_pager, &log_stats);
    msleep(LVC_REFRESH_RATE);
  }

  cb_destroy(log_pager.all_offsets);
  // linesoffsets_destroy(&log_pager.filtered_offsets);
  fclose(ifile.fp);
  endwin();
}

int parse_args(int argc, char *argv[])
{
  if (argc >= 2) {
    // Parse options
    for (int i = 1; i < argc; ++i) {
      if (argv[i][0] == '-' && argv[i][1] != '\0') {
        for (int j = 1; j < strlen(argv[i]); ++j) {
          switch (argv[i][j]) {
          case 'n': line_nr = true; break;
          case 'd': {
            debug_mode = true;
            debug_stream = fopen("/tmp/lvc.log", "w+");
            if (!debug_stream) {
              perror("fopen");
              return -1;
            }
          } break;
          case 'b': {
            char arg_cpy[strlen(argv[i]) + 1];
            strlcpy(arg_cpy, argv[i], sizeof(arg_cpy));
            char *tok = strtok(arg_cpy, "=");
            do {
              tok = strtok(NULL, "=");
            } while (0);
            if (tok == NULL) {
              fprintf(stderr, "ERROR: expected '=' before <buf_size> 'e.g. -b=<buf_size>'\n");
              return -1;
            }
            buf_size = atol(tok);

            if (buf_size < 0) {
              fprintf(stderr, "ERROR: buffer size is less than 0");
              return -1;
            }
          } break;
          default: break;
          }
        }
        continue;
      }

      ifile.fp = fopen(argv[i], "r");
      if (ifile.fp == NULL) {
        perror("fopen");
        exit(EXIT_FAILURE);
      }
      else {
        int sn = snprintf(ifile.path, FILENAME_MAX, "%s", argv[i]);
        ifile.path[sn] = '\0';
      }
    }
  }

  return 0;
}

/*INPUT */

bool read_pattern(char c, char *pattern, size_t psize)
{
  print_msg_statusline(MSG_INFO, "/");
  size_t len = 0;
  pattern[0] = '\0';
  while (true) {
    chtype c = getch();
    if (c == '\n' || c == KEY_ENTER) return len > 0;

    if (c == LVC_KEY_ESC) {
      pattern[0] = '\0';
      return false;
    }

    if (c == KEY_BACKSPACE) {
      if (len > 0) {
        --len;
        pattern[len] = '\0';
      }
    }

    if (isprint(c) && len + 1 < psize) {
      pattern[len++] = c;
      pattern[len] = '\0';
    }
    print_msg("/%s", pattern);
    msleep(LVC_REFRESH_RATE);
  }
  return false;
}

void jump_to_line(size_t total_lines, FILE *fp, LogPager *pager)
{
  LinesOffsets *list = pager->active_offsets;
  uint8_t len = 0;
  char num_str[10];
  int num = 0;

  print_msg(":");
  while (true) {
    chtype c = getch();
    if (c == LVC_KEY_ESC || c == KEY_ENTER || c == '\n') break;
    if (c == KEY_BACKSPACE && len > 0) num_str[len--] = '\0';

    if (isprint(c) && (c > 47 && c < 58)) {
      num_str[len++] = c;
      num_str[len] = '\0';
    }
    print_msg(":%s", num_str);
    msleep(LVC_REFRESH_RATE);
  }

  num = atoi(num_str);
  if (num < 0 || num > total_lines) return;

  if (num < list->data[0].num) {
    while (true) {
      if (num >= list->data[0].num) break;
      if (read_logs_backwards(fp, list) == 0) return;
    }
  }

  if (num > list->data[list->count - 1].num) {
    while (true) {
      if (num <= list->data[list->count - 1].num) break;
      if (read_logs(fp, list) == 0) break;
    }
  }

  size_t i = 0;
  for (; i < list->count; ++i) {
    if (list->data[i].num == num) break;
  }
  pager->total_vlines = get_total_vlines(list);
  pager->cursor.line = i;
  pager->cursor.vline = i;
}

void handle_input(chtype c, LogPager *pager, LogStats *stats, FILE *fp)
{
  char spattern[128];

  switch (c) {
  case 'c':
    clear_filter(pager);
    pager->filter_active = false;
    pager->active_offsets = &pager->all_offsets;
    break;
  case 'j': move_view(fp, 1, pager); break;
  case 'k': move_view(fp, -1, pager); break;
  case 'd': move_view(fp, log_win.h, pager); break;
  case 'u': move_view(fp, -log_win.h, pager); break;
  case 'g':
    if (!pager->filter_active) read_logs_start(fp, &pager->all_offsets);
    pager->cursor.line = 0;
    pager->cursor.vline = 0;
    break;
  case 'G':
    if (!pager->filter_active) read_logs_eof(fp, &pager->all_offsets);
    pager->total_vlines = get_total_vlines(pager->active_offsets);
    // Walk backward from EOF accumulating *visual* (wrapped) rows, not raw
    // lines, so narrow windows that wrap long lines still land on the line
    // that starts the true last page.
    size_t vsum = 0;
    size_t i = pager->active_offsets->count;
    while (i > 0 && vsum < (size_t)log_win.h) {
      i--;
      vsum += pager->active_offsets->data[i].rows;
    }
    pager->cursor.line = i;
    pager->cursor.vline = pager->total_vlines > vsum ? pager->total_vlines - vsum : 0;
    break;

  case ':': jump_to_line(stats->total, fp, pager); break;
  case '/': {
    LogSearch *ls = &pager->search;
    if (!read_pattern(c, spattern, sizeof(spattern))) break;

    if (ls->active) {
      regfree(ls->regex);
      ls->active = false;
    }

    if (regcomp(ls->regex, spattern, REG_EXTENDED | REG_ICASE) != 0) break;

    ls->active = true;
    bool found = build_matches(fp, pager->active_offsets, ls) > 0 ||
                 (!pager->filter_active && search_file(fp, pager));

    if (!found) {
      more_msgs = true;
      print_msg("Pattern not found");
      break;
    }
    goto_match(pager, 0);
  } break;

  case 'n':
  case 'p': {
    LogSearch *s = &pager->search;
    if (!s->active || s->count == 0) break;
    s->cur = (c == 'n') ? (s->cur + 1) % s->count : (s->cur + s->count - 1) % s->count;
    goto_match(pager, s->cur);
  } break;

  case ctrl('n'): line_nr = !line_nr; break;
  case 'x':
    debug_mode = !debug_mode;
    layout_wins();
    break;

  case LVC_KEY_ESC: pager->search.active = false; break;
  case '2':
  case '3':
  case '4':
  case '5':
  case '6':
  case '7': {
    int lvl = (int)c - 48;
    if (pager->filter_active && pager->cur_sev_lvl == lvl) return;
    if (stats->levels[lvl] == 0) {
      werase(statusline.win);
      wattr_on(statusline.win, COLOR_PAIR(4), NULL);
      wprintw(statusline.win, "%-*s\n", statusline.w, "No errors");
      wattr_off(statusline.win, COLOR_PAIR(4), NULL);
      return;
    }
    pager->cur_sev_lvl = lvl;
    pager->filter_active = true;
    filter_logs_by_lvl(fp, pager);
  } break;
  default: break;
  }
}

/* Indexing */

LogLine create_logline(size_t ln, long offset, const char *line, size_t len)
{
  char head[256];
  size_t n = len < sizeof(head) - 1 ? len : sizeof(head) - 1;
  memcpy(head, line, n);
  head[n] = '\0';
  LogLine ll = {
      .num = ln,
      .offset = offset,
      .len = len,
      .rows = get_line_rows(ln, len),
      .lvl = parse_sevlvl(head)
  };
  return ll;
}

size_t scan_lines(FILE *fp, long start, long stop, size_t max, LinesOffsets *out)
{
  static char buf[LVC_SCAN_LINES_FREAD_BUF_SIZE];
  size_t carry = 0;
  size_t ln = 0;
  long base = start;

  if (fseek(fp, base, SEEK_SET) != 0) {
    perror("fseek");
    exit(EXIT_FAILURE);
  }

  while (ln < max) {
    size_t want = sizeof(buf) - carry;
    size_t rn = fread(buf + carry, 1, want, fp);
    size_t avail = rn + carry;

    if (avail == 0) break;

    char *p = buf;
    char *end = buf + avail;
    bool eof = rn < want;
    bool done = false;

    while (ln < max && p < end) {
      if (base + (p - buf) >= stop) {
        done = true;
        break;
      }

      char *nl = memchr(p, '\n', end - p);
      if (!nl) {
        if (!eof) break;
        nl = end;
      }

      size_t num = out->count ? out->data[out->count - 1].num + 1 : 1;
      offsets_push(out, create_logline(num, base + (p - buf), p, nl - p));
      ln++;
      p = (nl < end) ? nl + 1 : end;
    }

    if (ln >= max || eof || done) break;

    carry = end - p;
    if (carry == sizeof(buf)) break;
    memmove(buf, p, carry);
    base += p - buf;
  }

  return ln;
}

long align_line(FILE *fp, long off)
{
  if (off <= 0) return 0;
  fseek(fp, off, SEEK_SET);
  int c = fgetc(fp);
  while (c != '\n' && c != EOF) {
    c = fgetc(fp);
  }
  return ftell(fp);
}

void offsets_push(LinesOffsets *list, LogLine offset)
{
  if (list->count == LVC_LINESOFFSETS_MAX) {
    memset(list, 0, LVC_LINESOFFSETS_MAX);
    list->count = 0;
  }
  list->data[list->count++] = offset;
}

uint16_t get_line_rows(size_t num, uint32_t len)
{
  int prefix_len = 0;
  if (line_nr) prefix_len = snprintf(NULL, 0, "%zu: ", num + 1);

  int width = log_win.w - prefix_len;

  if (width <= 0) return 1;
  if (len == 0) return 1;

  return (len + width - 1) / width;
}

int getsevlvl(const char *field)
{
  // clang-format off
  static const struct { const char* name; SevLvl lvl; } lvls[] = {
    { "emergency", LVL_EMERGENCY },
    { "critical", LVL_CRITICAL },
    { "alert", LVL_ALERT },
    { "error", LVL_ERROR },
    { "warning", LVL_WARNING },
    { "notice", LVL_NOTICE },
    { "info", LVL_INFO },
    { "debug", LVL_DEBUG },
  };
  // clang-format on
  for (int i = 0; i < LVL_TOTAL - 1; ++i) {
    if (strcmp(field, lvls[i].name) == 0) return lvls[i].lvl;
  }

  return LVL_UNDEFINED;
}

int parse_sevlvl(const char *line)
{
  SevLvl lvl = LVL_UNDEFINED;
  char line_cpy[LVC_LINE_MAX] = {0};
  strlcpy(line_cpy, line, sizeof(line_cpy));

  char *outer_sptr = NULL;
  char *brac_sptr = NULL;

  char *outer_tok = strtok_r(line_cpy, " ", &outer_sptr);
  while (outer_tok != NULL) {
    lvl = getsevlvl(outer_tok);
    if (lvl != LVL_UNDEFINED) break;

    char *brac_tok = strtok_r(outer_tok, "[", &brac_sptr);
    while (brac_tok != NULL) {
      size_t len = strlen(brac_tok);
      if (brac_tok[len - 1] == ']') brac_tok[len - 1] = '\0';

      lvl = getsevlvl(brac_tok);
      if (lvl != LVL_UNDEFINED) goto outer_loop;

      brac_tok = strtok_r(NULL, "[", &brac_sptr);
    }

    outer_tok = strtok_r(NULL, " ", &outer_sptr);
  }
outer_loop:

  return lvl;
}

size_t read_logs(FILE *fp, LinesOffsets *list)
{
  if (list->count == 0) return scan_lines(fp, 0, LONG_MAX, LVC_LINES_CHUNK - 1, list);
  LogLine last = list->data[list->count - 1];
  return scan_lines(fp, (last.offset + last.len + 1), LONG_MAX, LVC_LINES_CHUNK - 1, list);
}

size_t read_logs_backwards(FILE *fp, LinesOffsets *list)
{
  if (list->count == 0 || list->data[0].offset == 0) return 0;
  size_t rn = 0;
  LogLine anchor = list->data[0];
  long start_off = align_line(fp, MAX(0L, anchor.offset - LVC_LINESOFFSETS_MAX));
  list->count = 0;
  rn = scan_lines(fp, start_off, anchor.offset, LVC_LINESOFFSETS_MAX - 1, list);
  for (size_t i = 0; i < rn; i++) {
    list->data[i].num = anchor.num - rn + i;
  }
  offsets_push(list, anchor);
  read_logs(fp, list);
  return rn;
}

void read_logs_start(FILE *fp, LinesOffsets *list)
{
  memset(list, 0, sizeof(*list));
  list->count = 0;
  read_logs(fp, list);
}

void read_logs_eof(FILE *fp, LinesOffsets *list)
{
  while (true) {
    if (read_logs(fp, list) == 0) break;
  }
}

/* PAGER */
void filter_logs_by_lvl(FILE *fp, LogPager *pager)
{
  clear_filter(pager);
  for (size_t i = 0; i < pager->all_offsets.count; ++i) {
    LogLine offset = pager->all_offsets.data[i];
    if (offset.lvl == pager->cur_sev_lvl) offsets_push(&pager->filtered_offsets, offset);
  }
  pager->active_offsets = &pager->filtered_offsets;
  pager->total_vlines = get_total_vlines(pager->active_offsets);
  pager->cursor.line = 0;
  pager->cursor.vline = 0;
}

void clear_filter(LogPager *pager)
{
  pager->active_offsets = &pager->all_offsets;
  pager->filtered_offsets.count = 0;
  memset(&pager->filtered_offsets, 0, sizeof(pager->filtered_offsets));
  pager->total_vlines = get_total_vlines(pager->active_offsets);
  pager->cursor.line = 0;
  pager->cursor.vline = 0;
}

void init_pager(FILE *fp, LogPager *pager)
{
  pager->all_offsets.count = 0;
  pager->filtered_offsets.count = 0;
  read_logs(fp, &pager->all_offsets);
  pager->active_offsets = &pager->all_offsets;
  pager->total_vlines = get_total_vlines(pager->active_offsets);
  pager->search.regex = malloc(sizeof(regex_t));
  memset(pager->search.regex, 0, sizeof(regex_t));
}

void recalc_line_rows(LogPager *pager)
{
  LinesOffsets *lists[] = {&pager->all_offsets, &pager->filtered_offsets};
  for (int i = 0; i < 2; ++i) {
    LinesOffsets *list = lists[i];

    for (size_t j = 0; j < list->count; ++j) {
      LogLine *ll = &list->data[j];
      ll->rows = get_line_rows(ll->num, ll->len);
    }
  }
  pager->total_vlines = get_total_vlines(pager->active_offsets);
}

size_t get_total_vlines(LinesOffsets *list)
{
  size_t total = 0;
  for (size_t i = 0; i < list->count; i++) {
    total += list->data[i].rows;
  }
  return total;
}

size_t getvline(LinesOffsets *list, size_t idx)
{
  size_t vline = 0;
  for (size_t i = 0; i < idx && i < list->count; ++i) {
    vline += list->data[i].rows;
  }
  return vline;
}

void move_view(FILE *fp, int cursor_delta, LogPager *pager)
{
  if (pager->active_offsets->count == 0) return;

  size_t rn = 0;
  long line = (long)pager->cursor.line + cursor_delta;
  long vline = getvline(pager->active_offsets, line);
  long max_v = (long)pager->total_vlines - log_win.h;

  if (cursor_delta > 0 && (max_v < 0 || vline > max_v)) {
    /* Reached the last line of the buffer: refill it, starting from that line */
    rn = read_logs(fp, &pager->all_offsets);
    if (!pager->filter_active && rn > 0) {
      pager->total_vlines = get_total_vlines(&pager->all_offsets);
    }
    return;
  }

  if (line < 0 || vline < 0) {
    rn = read_logs_backwards(fp, &pager->all_offsets);
    if (!pager->filter_active && rn > 0) {
      pager->total_vlines = get_total_vlines(&pager->all_offsets);
      pager->cursor.line = rn - 1;
      pager->cursor.vline = pager->total_vlines - 1;
    }
    else {
      pager->cursor.line = pager->cursor.vline = 0;
    }
    return;
  }

  pager->cursor.line = line;
  pager->cursor.vline = vline;
}

/* SEARCH */

bool search_file(FILE *fp, LogPager *pager)
{
  static LinesOffsets chunk;
  LinesOffsets *all = &pager->all_offsets;
  chunk.data[0] = all->data[all->count - 1];

  while (read_logs(fp, &chunk) > 0) {
    if (build_matches(fp, &chunk, &pager->search) > 0) {
      memcpy(all->data, chunk.data, chunk.count * sizeof(LogLine));
      all->count = chunk.count;
      pager->total_vlines = get_total_vlines(all);
      return true;
    }
    chunk.data[0] = chunk.data[chunk.count - 1];
    chunk.count = 1;
  }

  return false;
}

bool exec_pattern(const regex_t *regex, const char *s, size_t nmatches, regmatch_t *pmatch)
{
  char errbuf[256];
  int regout = 0;

  regout = regexec(regex, s, nmatches, pmatch, 0);

  if (regout == 0) return true;
  if (regout == REG_NOMATCH) return false;

  regerror(regout, regex, errbuf, sizeof(errbuf));
  print_msg("Error: %s", errbuf);

  return false;
}

size_t build_matches(FILE *fp, LinesOffsets *loff, LogSearch *ls)
{
  int fd = fileno(fp);
  size_t n = 0;
  char line[LVC_LINE_MAX];

  for (size_t i = 0; i < LVC_SEARCH_MATCHES_MAX; ++i) {
    LogLine ll = loff->data[i];
    size_t len = MIN((size_t)ll.len, sizeof(line) - 1);
    ssize_t rn = pread(fd, line, len, ll.offset);

    if (rn < 0) break;
    line[rn] = '\0';

    size_t nmatches = 1;
    regmatch_t pmatch[nmatches];

    if (exec_pattern(ls->regex, line, nmatches, pmatch)) {
      int m_start = pmatch[0].rm_so;
      int m_end = pmatch[0].rm_eo;
      SearchMatch m = {
          .line_n = ll.num,
          .match_so = m_start,
          .match_eo = m_end,
      };
      if (ls->count >= LVC_SEARCH_MATCHES_MAX) {
        ls->matches[0] = ls->matches[ls->count - 1];
        ls->count = 1;
      }
      ls->matches[ls->count] = m;
      ls->count++;
      n++;
    }
  }

  return n;
}

bool goto_match(LogPager *pager, size_t k)
{
  LinesOffsets *loff = pager->active_offsets;
  LogSearch ls = pager->search;
  bool found = false;
  for (size_t i = 0; i < loff->count; ++i) {
    if (found) break;
    if (loff->data[i].num != ls.matches[k].line_n) continue;
    pager->cursor.line = i;
    pager->cursor.vline = i;
    found = true;
  }
  return found;
}

void highlight_matches(const char *str, LogSearch *search, int y, int x)
{
  size_t nmatches = 1;
  regmatch_t pmatch[nmatches];

  if (exec_pattern(search->regex, str, nmatches, pmatch)) {
    int start = pmatch[0].rm_so;
    int end = pmatch[0].rm_eo;
    int len = end - start;
    mvwchgat(log_win.win, y, x + start, len, A_STANDOUT, 0, NULL);
  }
}

void count_stats(FILE *log_f, LogStats *llc)
{
  char line[LVC_LINE_MAX];
  while (true) {
    if (!fgets(line, sizeof(line), log_f)) { break; }
    llc->total++;
    llc->levels[parse_sevlvl(line)]++;
  }
  rewind(log_f);
}

/* UI */

WinRect init_win(WINDOW *orig, int h, int w, int y, int x)
{
  WinRect win = {.h = h, .w = w, .y = y, .x = x};
  if (orig) { win.win = derwin(orig, win.h, win.w, win.y, win.x); }
  else {
    win.win = newwin(win.h, win.w, win.y, win.x);
  }
  return win;
}

void init_colors()
{
  start_color();
  use_default_colors();
  if (can_change_color()) init_color(COLOR_GRAY, 500, 500, 500);
  init_pair(LVL_EMERGENCY + 1, COLOR_MAGENTA, -1);
  init_pair(LVL_ALERT + 1, COLOR_RED, -1);
  init_pair(LVL_CRITICAL + 1, COLOR_RED, -1);
  init_pair(LVL_ERROR + 1, COLOR_RED, -1);
  init_pair(LVL_WARNING + 1, COLOR_YELLOW, -1);
  init_pair(LVL_NOTICE + 1, COLOR_CYAN, -1);
  init_pair(LVL_INFO + 1, COLOR_WHITE, -1);
  init_pair(LVL_DEBUG + 1, COLOR_GREEN, -1);
  init_pair(LVL_UNDEFINED + 1, COLOR_GRAY, -1);
}

void layout_wins()
{
  if (stats_c_win.win) delwin(stats_c_win.win);
  if (stats_b_win.win) delwin(stats_b_win.win);
  if (log_win.win) delwin(log_win.win);
  if (statusline.win) delwin(statusline.win);

  statusline = init_win(NULL, 1, COLS, LINES - 1, 0);
  stats_b_win = init_win(NULL, 4, COLS, 0, 0);
  stats_c_win = init_win(stats_b_win.win, 4, COLS - 2, 0, 1);
  log_win = init_win(NULL, (LINES - stats_b_win.h - statusline.h - 1), COLS, stats_b_win.h, 1);

  if (debug_mode) {
    debug_win = init_win(NULL, (8 - statusline.h), COLS, LINES - 8, 1);
    if (wresize(log_win.win, (LINES - stats_b_win.h - debug_win.h - statusline.h), COLS) == ERR) {
      perror("wresize");
      exit(ERR);
    }
    scrollok(debug_win.win, true);
  }
  refresh();
}

void draw_app(IFile *infile, LogPager *pager, LogStats *log_stats)
{
  draw_stats(infile->path, log_stats);
  draw_logs(infile->fp, pager);
  if (debug_mode) draw_debug(pager);
  draw_statusline();
  doupdate();
}

void draw_logs(FILE *fp, LogPager *pager)
{
  int rows, cols;
  int y = 0;
  int fd = fileno(fp);
  char line[LVC_LINE_MAX];

  werase(log_win.win);
  rows = log_win.h;
  cols = log_win.w;
  for (size_t i = pager->cursor.line; i < pager->active_offsets->count; i++) {
    LogLine ll = pager->active_offsets->data[i];
    size_t line_len = MIN((size_t)ll.len, sizeof(line) - 1);
    int color = ll.lvl + 1;
    int prefix_len = 0;
    int text_width = cols;

    ssize_t rn = pread(fd, line, line_len, ll.offset);
    if (rn < 0) break;
    line[rn] = '\0';

    if (line_nr) {
      prefix_len = snprintf(NULL, 0, "%zu: ", ll.num);
      text_width = cols - prefix_len;
    }

    if (text_width <= 0) break;

    // Split a log line into chunks to fit log window
    int pos = 0;
    while (pos < line_len && y < rows) {
      int n = MIN(text_width, (int)rn - pos);

      wmove(log_win.win, y, 0);
      if (color) wattr_on(log_win.win, COLOR_PAIR(color), 0);
      if (line_nr) wprintw(log_win.win, "%zu: ", ll.num);
      wprintw(log_win.win, "%.*s", n, line + pos);
      wattr_off(log_win.win, COLOR_PAIR(color), 0);

      if (pager->search.active) {
        char buf[2048];
        strncpy(buf, line + pos, n);
        buf[n] = '\0';
        highlight_matches(buf, &pager->search, y, prefix_len);
      }

      pos += n;
      y++;
    }
  }
  wnoutrefresh(log_win.win);
}

void draw_stats(const char *fpath, LogStats *log_stats)
{
  box(stats_b_win.win, 0, 0);
  mvwprintw(stats_c_win.win, 0, 1, "Current file: %s", fpath);
  wmove(stats_c_win.win, 1, 1);
  wprintw(
      stats_c_win.win, "\tEmergency: %d\tCritical: %d\t", log_stats->levels[LVL_EMERGENCY],
      log_stats->levels[LVL_CRITICAL]
  );
  wprintw(
      stats_c_win.win, "Alert: %d\tError: %d\t", log_stats->levels[LVL_ALERT],
      log_stats->levels[LVL_ERROR]
  );
  wprintw(
      stats_c_win.win, "Warning: %d\tNotice: %d\t", log_stats->levels[LVL_WARNING],
      log_stats->levels[LVL_NOTICE]
  );
  wprintw(
      stats_c_win.win, "Info: %d\t Debug: %d\t", log_stats->levels[LVL_INFO],
      log_stats->levels[LVL_DEBUG]
  );
  wprintw(stats_c_win.win, "Total Entries: %d", log_stats->total);
  wnoutrefresh(stats_b_win.win);
}

void draw_debug(LogPager *pager) { wnoutrefresh(debug_win.win); }

void draw_statusline()
{
  wattr_on(statusline.win, A_STANDOUT, NULL);
  if (more_msgs) {
    more_msgs = false;
    return;
  }
  else {
    werase(statusline.win);
    wprintw(
        statusline.win, "%-*s", statusline.w,
        " j:scroll down\tk:scroll up\td:move down a page\tu:move up a page"
    );
  }
  wattr_off(statusline.win, A_STANDOUT, NULL);
  wnoutrefresh(statusline.win);
}

char *gettimestr()
{
  time_t now;
  struct tm *time_info;
  static char time_str[9];
  time(&now);
  time_info = localtime(&now);
  strftime(time_str, sizeof(time_str), "%H:%M:%S", time_info);
  return time_str;
}

void print_debug(const char *fmt, ...)
{
  if (!debug_mode) return;
  va_list args;
  va_start(args, fmt);
  vw_printw(debug_win.win, fmt, args);
  va_end(args);
}

void print_msg(const char *fmt, ...)
{
  va_list args;
  va_start(args, fmt);
  werase(statusline.win);
  vw_printw(statusline.win, fmt, args);
  va_end(args);
  wrefresh(statusline.win);
}

/* UTILS */

void print_usage()
{
  const char msg[] = "Usage: lvc [OPTIONS] <FILE>\n\n"
                     "Options:\n"
                     "  -n\tShow line numbers\n"
                     "  -d\tShow debug window\n";
  printf("%s\n", msg);
}
