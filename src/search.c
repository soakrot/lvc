#include "lvc.h"

extern WinRect log_win;

static bool exec_pattern(const regex_t *regex, const char *s, size_t nmatches, regmatch_t *pmatch)
{
  char errbuf[256];
  int regout = 0;

  regout = regexec(regex, s, nmatches, pmatch, 0);
  // print_debug("475:exec_pattern> regout=%d\n", regout);

  if (regout == 0) return true;
  if (regout == REG_NOMATCH) return false;

  regerror(regout, regex, errbuf, sizeof(errbuf));
  print_msg("Error: %s", errbuf);

  return false;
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

// bool match_pattern(const char *str, const char *pattern)
// {
//   regex_t *regex = malloc(sizeof(*regex));
//   int out;
//   int flags = 0;
//
//   memset(regex, 0, sizeof(*regex));
//   if (icase) flags |= REG_ICASE;
//
//   out = regcomp(regex, pattern, flags);
//   if (out != 0) {
//     fprintf(stderr, "Could not compile regex\n");
//     return false;
//   }
//
//   out = regexec(regex, str, 0, NULL, 0);
//   free(regex);
//
//   return out == 0;
// }
