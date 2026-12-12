/* sd2_config.c -- user settings read from config.txt next to the .nro.
 *
 * MIT.
 */
#include <stdio.h>
#include <string.h>

#include "sd2_config.h"

Sd2Config sd2_config = { 1, 30, 12.0f, 0 };

static const char DEFAULT_TEXT[] =
  "# miside_nx settings. Lines starting with # are ignored.\n"
  "#\n"
  "# Write logs/miside_nx.log, logs/miside_crash.log and logs/stall.log (1=on, 0=off).\n"
  "log=1\n"
  "# Frame rate: 60 or 30. 30 is recommended for Switch without overclock.\n"
  "fps=30\n"
  "# Cursor speed with the left stick, in pixels per frame at 720p.\n"
  "cursor_speed=12\n"
  "# 1 uses the game's own cursor, 0 the port's arrow.\n"
  "game_cursor=0\n";

void sd2_config_load(const char *root) {
  char path[600];
  snprintf(path, sizeof path, "%s/config.txt", root);

  FILE *f = fopen(path, "r");
  if (!f) {
    f = fopen(path, "w");
    if (f) {
      fputs(DEFAULT_TEXT, f);
      fclose(f);
    }
    return;
  }

  char line[128];
  while (fgets(line, sizeof line, f)) {
    int i;
    float v;
    if (line[0] == '#')
      continue;
    if (sscanf(line, "log=%d", &i) == 1)
      sd2_config.log = i != 0;
    else if (sscanf(line, "fps=%d", &i) == 1)
      sd2_config.fps = (i == 30) ? 30 : 60;
    else if (sscanf(line, "cursor_speed=%f", &v) == 1 && v >= 2.0f && v <= 60.0f)
      sd2_config.cursor_speed = v;
    else if (sscanf(line, "game_cursor=%d", &i) == 1)
      sd2_config.game_cursor = i != 0;
  }
  fclose(f);
}
