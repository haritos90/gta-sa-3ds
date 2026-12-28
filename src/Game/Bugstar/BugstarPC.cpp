#include "BugstarPC.h"
#include <stdio.h>

void CBugstarPC::Init() {
  m_port = BUGSTAR_PORT;
  ReadConfigData();
}

void CBugstarPC::ReadConfigData() {
  char *buff = new char[BUGSTAR_CONFIG_LINE_LENGTH];
  const char *dir = "bugstar.cnf";

  FILE *file;
  file = fopen(dir, "r");
  if (!file)
    return; // original bug: buff leaks when the file doesn't open

  char c;

  // one line for each of ParseParameterLine's four settings
  for (int i = 0; i < BUGSTAR_NUM_CONFIG_PARAMS; i++) {
    int count = 0;

    do {
      c = fgetc(file);
      buff[count++] = c;
    } while (c != '\n');

    buff[count] = '\0';
    ParseParameterLine(buff);
  }

  fclose(file);
  delete[] buff;
}
