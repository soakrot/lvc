#include "lvc.h"

extern WinRect log_win;
extern bool line_nr;

static LogLine create_logline(size_t ln, long offset, const char *line, size_t len)
{
  char head[256];
  size_t n = len < sizeof(head) - 1 ? len : sizeof(head) - 1;
  memcpy(head, line, n);
  head[n] = '\0';
  LogLine ll = {.num = ln,
                .offset = offset,
                .len = len,
                .rows = get_line_rows(ln, len),
                .lvl = get_sev_lvl(head)};
  return ll;
}

static size_t scan_lines(FILE *fp, long start, long stop, size_t max, LinesOffsets *out)
{
  static char buf[SCAN_LINES_FREAD_BUF_SIZE];
  size_t carry = 0;
  size_t ln = 0;
  long base = start;

  if (fseek(fp, base, SEEK_SET) != 0) return 0;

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

static long align_line(FILE *fp, long off)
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
  if (list->count == LINES_OFFSETS_BUF) {
    memset(list, 0, LINES_OFFSETS_BUF);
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

int get_sev_lvl(const char *line)
{
  char *start = strchr(line, '[');
  if (start == NULL) return LVL_UNDEFINED;
  start += 1;
  char *end = strchr(start, ']');
  char buf[32] = {0};
  int len = end - start;
  strlcpy(buf, start, len + 1);

  if (strncmp(buf, "critical", len) == 0) return LVL_CRITICAL;
  if (strncmp(buf, "alert", len) == 0) return LVL_ALERT;
  if (strncmp(buf, "error", len) == 0) return LVL_ERROR;
  if (strncmp(buf, "warning", len) == 0) return LVL_WARNING;
  if (strncmp(buf, "notice", len) == 0) return LVL_NOTICE;
  if (strncmp(buf, "info", len) == 0) return LVL_INFO;
  if (strncmp(buf, "debug", len) == 0) return LVL_DEBUG;
  return LVL_UNDEFINED;
}

size_t read_logs(FILE *fp, LinesOffsets *list)
{
  if (list->count == 0) return scan_lines(fp, 0, LONG_MAX, LINES_CHUNK - 1, list);
  LogLine last = list->data[list->count - 1];
  return scan_lines(fp, (last.offset + last.len + 1), LONG_MAX, LINES_CHUNK - 1, list);
}

size_t read_logs_backwards(FILE *fp, LinesOffsets *list)
{
  if (list->count == 0 || list->data[0].offset == 0) return 0;
  size_t rn = 0;
  LogLine anchor = list->data[0];
  long start_off = align_line(fp, MAX(0L, anchor.offset - LINES_OFFSETS_BUF));
  list->count = 0;
  rn = scan_lines(fp, start_off, anchor.offset, LINES_OFFSETS_BUF - 1, list);
  for (size_t i = 0; i < rn; i++) {
    list->data[i].num = anchor.num - rn + i;
  }
  offsets_push(list, anchor);
  read_logs(fp, list);
  return rn;
}

void read_logs_eof(FILE *fp, LinesOffsets *list)
{
  while (true) {
    if (read_logs(fp, list) == 0) break;
  }
}
