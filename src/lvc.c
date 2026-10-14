#include "lvc.h"

// 30Hz is roughly 33.333 milliseconds
static IFile infile = {0};
static LogPager log_pager = {0};
static LogStats log_stats = {0};

WinRect stats_b_win, stats_c_win, log_win, statusline, debug_win;

// OPTIONS
bool debug_mode = false;
bool line_nr = false;
bool icase = false;
bool more_msgs = false;

int main(int argc, char *argv[])
{
  if (argc >= 2) {
    for (int i = 0; i < argc; ++i) {
      // Parse options
      if (argv[i][0] == '-' && argv[i][1] != '\0') {
        for (int j = 1; j < strlen(argv[i]); ++j) {
          switch (argv[i][j]) {
          case 'n': line_nr = true; break;
          case 'd': debug_mode = true; break;
          default: break;
          }
        }
        continue;
      }

      // Then parse log file path
      if (strcmp(argv[i], "-") == 0) {
        infile.fp = spool_stdin();
        infile.path = "stdin";
        if (infile.fp == NULL) exit(EXIT_FAILURE);
        continue;
      }

      infile.fp = fopen(argv[i], "r");
      infile.path = argv[i];
      if (infile.fp == NULL) {
        perror("Cannont open log file");
        exit(errno);
      }
    }
  }

  FILE *tty = fopen("/dev/tty", "r");
  if (tty == NULL) {
    perror("/dev/tty");
    exit(EXIT_FAILURE);
  }

  SCREEN *screen = newterm(NULL, stdout, tty);
  if (screen == NULL) {
    fprintf(stderr, "failed to initialize ncurses\n");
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
  count_stats(infile.fp, &log_stats);
  layout_wins();
  init_pager(infile.fp, &log_pager);
  draw_app(&infile, &log_pager, &log_stats);

  chtype c = 0;
  while ((c = getch()) != 'q') {
    if (c == KEY_RESIZE) {
      layout_wins();
      recalc_line_rows(&log_pager);
    }

    handle_input(c, &log_pager, &log_stats, infile.fp);
    draw_app(&infile, &log_pager, &log_stats);
    msleep(REFRESH_RATE);
  }

  fclose(infile.fp);
  endwin();
}

FILE *spool_stdin()
{
  FILE *tmp = NULL;
  int fd = -1;
  char path[] = "/tmp/lvc-XXXXXX";

  fd = mkstemp(path);
  if (fd == -1) {
    perror("mkstemp");
    return NULL;
  }

  tmp = fdopen(fd, "w+");
  if (tmp == NULL) {
    perror("fdopen");
    close(fd);
    unlink(path);
    return NULL;
  }

  char buf[LINE_BUF];
  size_t n = 0;
  while ((n = fread(buf, 1, LINE_BUF, stdin)) > 0) {
    if (fwrite(buf, 1, n, tmp) != n) {
      perror("fwrite");
      fclose(tmp);
      unlink(path);
      return NULL;
    }
  }

  if (ferror(stdin)) {
    perror("stdin");
    fclose(tmp);
    unlink(path);
    return NULL;
  }

  rewind(tmp);
  unlink(path);

  return tmp;
}
