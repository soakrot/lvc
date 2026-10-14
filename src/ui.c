#include "lvc.h"

extern bool debug_mode;
extern bool line_nr;
extern bool more_msgs;
extern WinRect stats_b_win, stats_c_win, log_win, statusline, debug_win;

static WinRect init_win(WINDOW *orig, int h, int w, int y, int x)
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
  char line[LINE_BUF];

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
  wprintw(stats_c_win.win, "\tEmergency: %d\tCritical: %d\t", log_stats->levels[LVL_EMERGENCY],
          log_stats->levels[LVL_CRITICAL]);
  wprintw(stats_c_win.win, "Alert: %d\tError: %d\t", log_stats->levels[LVL_ALERT],
          log_stats->levels[LVL_ERROR]);
  wprintw(stats_c_win.win, "Warning: %d\tNotice: %d\t", log_stats->levels[LVL_WARNING],
          log_stats->levels[LVL_NOTICE]);
  wprintw(stats_c_win.win, "Info: %d\t Debug: %d\t", log_stats->levels[LVL_INFO],
          log_stats->levels[LVL_DEBUG]);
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
    wprintw(statusline.win, "%-*s", statusline.w,
            " j:scroll down\tk:scroll up\td:move down a page\tu:move up a page");
  }
  wattr_off(statusline.win, A_STANDOUT, NULL);
  wnoutrefresh(statusline.win);
}

void print_debug(const char *fmt, ...)
{
  if (!debug_mode) return;
  va_list args;
  time_t now;
  struct tm *time_info;
  char time_str[9];

  time(&now);
  time_info = localtime(&now);
  strftime(time_str, sizeof(time_str), "%H:%M:%S", time_info);
  wprintw(debug_win.win, "[%s] [INFO]: ", time_str);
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
