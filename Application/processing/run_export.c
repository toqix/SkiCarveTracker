/**
 * @file run_export.c
 * @brief Pretty print and CSV export of a recorded run over the logger.
 */
#include "run_export.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "logger/rtos_logf.h"
#include "turn_processing.h"

// No float printf on target: format as fixed point into a small ring of buffers so several values fit one LOGF.
static const char *fx(float v, int decimals) {
  static char ring[8][16];
  static int slot = 0;
  char *out = ring[slot++ % 8];
  int scale = decimals == 2 ? 100 : 10;
  long x = lroundf(v * (float)scale);
  snprintf(out, sizeof ring[0], "%s%ld.%0*ld", x < 0 ? "-" : "", labs(x) / scale, decimals, labs(x) % scale);
  return out;
}

static float max_of(const float *v, int n) {
  float m = v[0];
  for (int i = 1; i < n; i++)
    m = v[i] > m ? v[i] : m;
  return m;
}

static void print_summary(const struct run *run) {
  int left = 0;
  float edge_sum = 0, edge_max = 0, g_max = 0, turn_time = 0;
  for (int i = 0; i < run->len; i++) {
    const struct turn *t = &run->turns[i];
    float e = max_of(t->edge_deg, TURN_SAMPLES), gm = max_of(t->g, TURN_SAMPLES);
    left += t->side == LEFT_TURN;
    edge_sum += e;
    edge_max = e > edge_max ? e : edge_max;
    g_max = gm > g_max ? gm : g_max;
    turn_time += t->duration_s;
  }

  LOGF_OUT("+------------------------- RUN SUMMARY -------------------------+\r\n");
  LOGF_OUT("| turns %3d  (L %3d / R %3d)   duration %4d s   vertical %s m\r\n", run->len, left, run->len - left,
           run->duration_s, fx(run->vertical_m, 1));
  LOGF_OUT("| edge  avg %s deg   max %s deg   max g %s   carving %s s\r\n",
           fx(run->len ? edge_sum / (float)run->len : 0.0f, 1), fx(edge_max, 1), fx(g_max, 2), fx(turn_time, 1));
  LOGF_OUT("+---------------------------------------------------------------+\r\n");
  LOGF_OUT("   #  side  dur[s]  slope  edge max  g max  edge\r\n");
  for (int i = 0; i < run->len; i++) {
    const struct turn *t = &run->turns[i];
    float e = max_of(t->edge_deg, TURN_SAMPLES);
    static char bar[20];
    int n = (int)(e / 5.0f); // one '#' per 5 deg
    n = n > 18 ? 18 : n;
    for (int k = 0; k < n; k++)
      bar[k] = '#';
    bar[n] = '\0';
    LOGF_OUT(" %3d   %s    %5s  %5s    %5s   %4s  %s\r\n", t->number, t->side == LEFT_TURN ? "L" : "R",
             fx(t->duration_s, 1), fx(t->slope_deg, 1), fx(e, 1), fx(max_of(t->g, TURN_SAMPLES), 2), bar);
  }
}

// One CSV row per turn between CSV_BEGIN / CSV_END; run summary as '#' comment lines.
// The LOGF prefix ("[tick] <INF> "task": ") is stripped by the reader.
static void print_csv(const struct run *run) {
  static char line[512];
  int n;

  LOGF_OUT("CSV_BEGIN\r\n");
  LOGF_OUT("# vertical_m=%s\r\n", fx(run->vertical_m, 1));
  LOGF_OUT("# duration_s=%d\r\n", run->duration_s);
  LOGF_OUT("# run_number=%lu\r\n", (unsigned long)run->number);

  n = snprintf(line, sizeof line, "number,side,duration_s,slope_deg,apex_pos");
  for (int k = 0; k < TURN_SAMPLES; k++)
    n += snprintf(line + n, sizeof line - n, ",edge_%d", k);
  for (int k = 0; k < TURN_SAMPLES; k++)
    n += snprintf(line + n, sizeof line - n, ",g_%d", k);
  for (int k = 0; k < TURN_SAMPLES; k++)
    n += snprintf(line + n, sizeof line - n, ",heading_%d", k);
  LOGF_OUT("%s\r\n", line);

  for (int i = 0; i < run->len; i++) {
    const struct turn *t = &run->turns[i];
    n = snprintf(line, sizeof line, "%d,%c,%s,%s,%u", t->number, t->side == LEFT_TURN ? 'L' : 'R', fx(t->duration_s, 2),
                 fx(t->slope_deg, 1), t->apex_pos);
    for (int k = 0; k < TURN_SAMPLES; k++)
      n += snprintf(line + n, sizeof line - n, ",%s", fx(t->edge_deg[k], 1));
    for (int k = 0; k < TURN_SAMPLES; k++)
      n += snprintf(line + n, sizeof line - n, ",%s", fx(t->g[k], 2));
    for (int k = 0; k < TURN_SAMPLES; k++)
      n += snprintf(line + n, sizeof line - n, ",%s", fx(t->heading_deg[k], 1));
    LOGF_OUT("%s\r\n", line);
  }
  LOGF_OUT("CSV_END\r\n");
}

void print_run(void) {
  print_summary(&current_run);
  print_csv(&current_run);
}
