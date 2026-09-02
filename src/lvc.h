#include <ncurses.h>
#include <stdlib.h>

typedef enum {
  LVL_EMERGENCY,
  LVL_ALERT,
  LVL_CRITICAL,
  LVL_ERROR,
  LVL_WARNING,
  LVL_NOTICE,
  LVL_INFO,
  LVL_DEBUG,
  LVL_UNDEFINED
} LogLvl;

typedef struct {
  int levels[9];
  int total;
} LogLvlCount;

typedef struct {
  long *data;
  size_t capacity;
  size_t count;
} OffsetList;

typedef struct {
  OffsetList all_offsets;
  OffsetList filtered_offsets;
  OffsetList pmatch_offsets;
  OffsetList *active_offsets;
  int current_line;
} LogPager;

void offsets_init(OffsetList *list);
void offsets_push(OffsetList *list, long val);
void offsets_destroy(OffsetList *list);

void handle_input(chtype c, LogPager *pager, FILE *log_file);
void print_output(WINDOW *win, FILE *fp, LogPager *pager);
void print_log(WINDOW *win, const char *line);
void print_desc(WINDOW *win, const char *log_name, LogLvlCount *log_stats);
void print_debug(WINDOW *win, LogPager *pager);
void filter_logs_by_lvl(FILE *fp, LogPager *pager, LogLvl lvl);
void clear_filter(LogPager *pager);
void read_logs(FILE *fp, LogPager *pager, long offstart, uint count);
void read_logs_to_eof(FILE *fp, LogPager *pager);
void count_levels(FILE *log_f, LogLvlCount *llc);
int get_log_level(const char *line);
void jump_to_line(OffsetList *offsets);
