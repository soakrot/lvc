#include "lvc.h"

extern WinRect log_win;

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

size_t get_vline(LinesOffsets *list, size_t idx)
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
  long vline = (long)pager->cursor.vline + cursor_delta;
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
    return;
  }

  pager->cursor.line = line;
  pager->cursor.vline = vline;
}
