#include "lvc.h"

void count_stats(FILE *log_f, LogStats *llc)
{
  char line[LINE_BUF];
  while (true) {
    if (!fgets(line, sizeof(line), log_f)) { break; }
    llc->total++;
    llc->levels[get_sev_lvl(line)]++;
  }
  rewind(log_f);
}
