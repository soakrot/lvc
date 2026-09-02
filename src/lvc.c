#include "lvc.h"
#include <ctype.h>
#include <locale.h>
#include <ncurses.h>
#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/param.h>
#include <time.h>

static int desc_win_h, desc_win_w, output_win_h, output_win_w;
static int debug_win_h, debug_win_w;
static WINDOW *desc_win, *output_win, *tabline_win, *debug_win;
static bool debug_mode = false;

int main(int argc, char *argv[]) {
  LogPager log_pager = {0};
  LogLvlCount log_stats = {0};
  FILE *log_file;
  int maxx, maxy;
  char *current_log = NULL;

  if (argc >= 2) {
    // Parse options first
    for (int i = 0; i < argc; i++) {
      if (strcmp(argv[i], "-d") == 0) { debug_mode = true; }
    }

    // Then parse log file path
    for (int i = 0; i < argc; i++) {
      if (strncmp(argv[i], "-", strlen("-")) == 0) { continue; }

      current_log = realpath(argv[i], NULL);
      if (current_log == NULL) {
        perror("No paths were defined");
        exit(1);
      }
    }
  }

  log_file = fopen(current_log, "r");
  if (log_file == NULL) {
    perror("Cannont open log file");
    exit(1);
  }

  initscr();
  cbreak();
  noecho();
  curs_set(1);
  keypad(stdscr, TRUE);
  setlocale(LC_ALL, "");
  start_color();
  use_default_colors();

  init_pair(LVL_EMERGENCY + 1, COLOR_MAGENTA, -1);
  init_pair(LVL_CRITICAL + 1, COLOR_RED, -1);
  init_pair(LVL_ERROR + 1, COLOR_RED, -1);
  init_pair(LVL_WARNING + 1, COLOR_YELLOW, -1);
  init_pair(LVL_NOTICE + 1, COLOR_CYAN, -1);
  init_pair(LVL_INFO + 1, COLOR_WHITE, -1);
  init_pair(LVL_DEBUG + 1, COLOR_GREEN, -1);

  box(stdscr, 0, 0);
  getmaxyx(stdscr, maxy, maxx);
  mvprintw(0, 2, "Filter%s", "\xC2\xB9");
  mvprintw(0, 12, "Clear");
  refresh();

  offsets_init(&log_pager.all_offsets);
  offsets_init(&log_pager.pmatch_offsets);
  offsets_init(&log_pager.filtered_offsets);
  count_levels(log_file, &log_stats);

  if (debug_mode) {
    debug_win_h = 8;
    debug_win_w = maxx - 2;
    output_win_h = (maxy * 0.78) - debug_win_h;
    output_win_w = maxx - 2;
    debug_win = newwin(debug_win_h, debug_win_w, (maxy - debug_win_h), 1);
    scrollok(debug_win, true);
    wprintw(debug_win, "HI");
    wnoutrefresh(debug_win);
  } else {
    output_win_h = maxy * 0.78;
    output_win_w = maxx - 2;
  }

  desc_win_h = 8;
  desc_win_w = maxx - 2;
  output_win = newwin(output_win_h, output_win_w, desc_win_h + 1, 1);
  desc_win = newwin(desc_win_h, desc_win_w, 1, 1);
  wborder(desc_win, ' ', ' ', ' ', 0, ' ', ' ', ' ', ' ');
  // tabline_win = newwin(1, maxx - 2, maxy - 1, 1);

  log_pager.active_offsets = &log_pager.all_offsets;
  read_logs(log_file, &log_pager, 0, output_win_h);

  print_desc(desc_win, current_log, &log_stats);
  print_output(output_win, log_file, &log_pager);
  wnoutrefresh(desc_win);
  doupdate();

  // char line_nr[10] = {0};
  // regex_t regex;
  // regmatch_t pmatch[1];
  // char pattern[256];
  // long offstart = 0;
  // bool running = true;
  //
  // LogLvl curr_lvl = LVL_UNDEFINED;
  // bool is_filter_active = false;

  chtype c = 0;
  while ((c = getch()) != 'q') {
    handle_input(c, &log_pager, log_file);
    doupdate();
  }

  offsets_destroy(&log_pager.all_offsets);
  offsets_destroy(&log_pager.filtered_offsets);
  refresh();
  fclose(log_file);
  endwin();
}

void handle_input(chtype c, LogPager *pager, FILE *log_file) {
  LogLvl curr_lvl = LVL_UNDEFINED;
  bool is_filter_active = false;
  int max_start = pager->active_offsets->count - output_win_h;
  long offstart = pager->active_offsets->data[pager->active_offsets->count - 1];

  switch (c) {
  case 'c':
    clear_filter(pager);
    is_filter_active = false;
    pager->active_offsets = &pager->all_offsets;
    break;

  case 'j':
    max_start = MAX(pager->active_offsets->count - output_win_h, 0);
    if (pager->current_line < max_start) pager->current_line++;

    // Readline from log file
    if (!is_filter_active) read_logs(log_file, pager, offstart, 1);
    print_output(output_win, log_file, pager);
    if (debug_mode) print_debug(debug_win, pager);
    break;

  case 'k':
    if (pager->current_line > 0) pager->current_line--;
    print_output(output_win, log_file, pager);
    if (debug_mode) print_debug(debug_win, pager);
    break;

  case 'd':
    max_start = pager->active_offsets->count - output_win_h;
    if (pager->current_line > max_start) { return; }
    if (!is_filter_active) { read_logs(log_file, pager, offstart, output_win_h); }
    pager->current_line += output_win_h;
    print_output(output_win, log_file, pager);
    if (debug_mode) print_debug(debug_win, pager);
    break;

  case 'u':
    if (pager->current_line - output_win_h < 0) {
      pager->current_line = 0;
      return;
    }
    pager->current_line -= output_win_h;
    print_output(output_win, log_file, pager);
    if (debug_mode) print_debug(debug_win, pager);
    break;

  case 'G':
    read_logs_to_eof(log_file, pager);
    pager->current_line = max_start;
    print_output(output_win, log_file, pager);
    break;

  case 'n':
    break;

  case 'p':
    break;

  case '2':
    if (is_filter_active && curr_lvl == LVL_CRITICAL) { return; }
    curr_lvl = LVL_CRITICAL;
    is_filter_active = true;
    filter_logs_by_lvl(log_file, pager, curr_lvl);
    print_output(output_win, log_file, pager);
    break;

  case '3':
    if (is_filter_active && curr_lvl == LVL_ERROR) { return; }
    curr_lvl = LVL_ERROR;
    is_filter_active = true;
    filter_logs_by_lvl(log_file, pager, curr_lvl);
    print_output(output_win, log_file, pager);
    break;

  case '4':
    if (is_filter_active && curr_lvl == LVL_WARNING) { return; }
    curr_lvl = LVL_WARNING;
    is_filter_active = true;
    filter_logs_by_lvl(log_file, pager, curr_lvl);
    print_output(output_win, log_file, pager);
    break;

  case '7':
    if (is_filter_active && curr_lvl == LVL_DEBUG) { return; }
    curr_lvl = LVL_DEBUG;
    is_filter_active = true;
    filter_logs_by_lvl(log_file, pager, curr_lvl);
    print_output(output_win, log_file, pager);
    break;
  default:
    break;
  }
}

void print_output(WINDOW *win, FILE *fp, LogPager *pager) {
  int rows;
  int color = 0;
  char line[1024];

  rows = getmaxy(win);
  werase(win);
  for (int i = 0; i < rows; i++) {
    int idx = pager->current_line + i;
    if (idx >= pager->active_offsets->count) break;

    fseek(fp, pager->active_offsets->data[idx], SEEK_SET);
    if (fgets(line, sizeof(line), fp) == NULL) break;

    color = get_log_level(line) + 1;
    if (color) wattron(win, COLOR_PAIR(color));

    wprintw(win, "%d: %s", idx + 1, line);
    wmove(win, getcury(win), 0);
    if (color) wattroff(win, COLOR_PAIR(color));
  }
  wnoutrefresh(win);
}

void print_desc(WINDOW *desc_win, const char *log_name, LogLvlCount *log_stats) {
  mvwprintw(desc_win, 0, 1, "Current file: %s", log_name);
  mvwprintw(desc_win, 1, 1, "Emergency: %d\t\tCritical: %d", log_stats->levels[LVL_EMERGENCY],
            log_stats->levels[LVL_CRITICAL]);
  mvwprintw(desc_win, 2, 1, "Alert: %d\t\tError: %d", log_stats->levels[LVL_ALERT],
            log_stats->levels[LVL_ERROR]);
  mvwprintw(desc_win, 3, 1, "Warning: %d\t\tNotice: %d", log_stats->levels[LVL_WARNING],
            log_stats->levels[LVL_NOTICE]);
  mvwprintw(desc_win, 4, 1, "Info: %d\t\t Debug: %d", log_stats->levels[LVL_INFO],
            log_stats->levels[LVL_DEBUG]);
  mvwprintw(desc_win, 6, 1, "Total Entries: %d", log_stats->total);
}

void print_debug(WINDOW *win, LogPager *pager) {
  time_t now;
  struct tm *time_info;
  char time_str[9];

  time(&now);
  time_info = localtime(&now);
  strftime(time_str, sizeof(time_str), "%H:%M:%S", time_info);

  wprintw(win, "[%s] [INFO]: current_line=%d, max_start=%d\n", time_str, pager->current_line,
          (int)pager->active_offsets->count - output_win_h);
  wnoutrefresh(win);
}

void read_logs(FILE *fp, LogPager *pager, long offstart, uint count) {
  char line[1024];
  if (pager->active_offsets->count > 0) {
    fseek(fp, offstart, SEEK_SET);
    if (!fgets(line, sizeof(line), fp)) { return; }
  }

  for (uint i = 0; i < count; i++) {
    long pos = ftell(fp);
    if (!fgets(line, sizeof(line), fp)) { break; }
    offsets_push(pager->active_offsets, pos);
  }
}

void read_logs_to_eof(FILE *fp, LogPager *pager) {
  size_t prev_count = 0;

  do {
    prev_count = pager->active_offsets->count;
    long offstart = 0;
    if (prev_count > 0) { offstart = pager->active_offsets->data[prev_count - 1]; }
    read_logs(fp, pager, offstart, 1024);
  } while (pager->active_offsets->count > prev_count);
}

int get_log_level(const char *line) {
  int lvl = LVL_UNDEFINED;
  if (strcasestr(line, "emergency")) {
    lvl = LVL_EMERGENCY;
  } else if (strcasestr(line, "critical")) {
    lvl = LVL_CRITICAL;
  } else if (strcasestr(line, "alert")) {
    lvl = LVL_ALERT;
  } else if (strcasestr(line, "error")) {
    lvl = LVL_ERROR;
  } else if (strcasestr(line, "warning") || strcasestr(line, "warn")) {
    lvl = LVL_WARNING;
  } else if (strcasestr(line, "notice")) {
    lvl = LVL_NOTICE;
  } else if (strstr(line, "DEBUG")) {
    lvl = LVL_DEBUG;
  } else {
    lvl = LVL_INFO;
  }
  return lvl;
}

void filter_logs_by_lvl(FILE *fp, LogPager *pager, LogLvl lvl) {
  char line[1024];
  long pos;

  pager->filtered_offsets.count = 0;
  rewind(fp);
  clearerr(fp);
  while (true) {
    pos = ftell(fp);
    if (!fgets(line, sizeof(line), fp)) { break; }
    if (get_log_level(line) == lvl) { offsets_push(&pager->filtered_offsets, pos); }
  }

  pager->active_offsets = &pager->filtered_offsets;
  pager->current_line = 0;
}

void clear_filter(LogPager *pager) {
  pager->active_offsets = &pager->all_offsets;
  pager->filtered_offsets.count = 0;
  pager->current_line = 0;
}

void offsets_init(OffsetList *list) {
  list->count = 0;
  list->capacity = 1024;
  list->data = malloc(list->capacity * sizeof(long));

  if (list->data == NULL) {
    perror("offsets_init: malloc");
    exit(EXIT_FAILURE);
  }
}

void offsets_push(OffsetList *list, long offset) {
  if (list->count == list->capacity) {
    list->capacity *= 2;
    long *tmp = realloc(list->data, list->capacity * sizeof(long));
    if (tmp == NULL) {
      perror("realloc");
      free(list->data);
      exit(EXIT_FAILURE);
    }
    list->data = tmp;
  }
  list->data[list->count++] = offset;
}

void offsets_destroy(OffsetList *list) {
  free(list->data);
  list->data = NULL;
  list->count = 0;
  list->capacity = 0;
}

void count_levels(FILE *log_f, LogLvlCount *llc) {
  char line[1024];
  while (true) {
    if (!fgets(line, sizeof(line), log_f)) { break; }
    llc->total++;
    llc->levels[get_log_level(line)]++;
  }
  rewind(log_f);
}

void jump_to_line(OffsetList *offsets) {
  char line_nr[10];
  chtype c = 0;
  int idx = 0;
  while (c != '\r') {
    if (isdigit(c) && c < 9) { line_nr[idx++] = c; }
  }
  if (idx > 0) {}
}
