#include "lvc.h"

extern bool debug_mode;
extern bool line_nr;
extern WinRect log_win;
extern WinRect statusline;

static bool read_pattern(char c, char *pattern, size_t psize)
{
  print_msg("/");
  size_t len = 0;
  pattern[0] = '\0';
  while (true) {
    chtype c = getch();
    if (c == '\n' || c == KEY_ENTER) return len > 0;

    if (c == 27) {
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
    msleep(REFRESH_RATE);
  }
  return false;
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
    // if (!pager->filter_active) read_logs_start(log_file, pager);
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

  case '/':
    if (!read_pattern(c, spattern, sizeof(spattern))) break;
    if (pager->search.active) {
      regfree(pager->search.regex);
      pager->search.active = false;
    }
    if (regcomp(pager->search.regex, spattern, REG_EXTENDED | REG_ICASE) != 0) break;
    pager->search.active = true;
    break;
  case ctrl('n'): line_nr = !line_nr; break;
  case 'x':
    debug_mode = !debug_mode;
    layout_wins();

    break;
  case 'n': break;
  case 'p': break;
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
