// The smallest test helper: ok(condition, "what was checked"), then return bad != 0 from main.
#pragma once
#include <cstdio>
static int bad = 0;
static void ok(bool pass, const char *what) {
  printf("%s %s\n", pass ? "ok   " : "FAIL ", what);
  bad += !pass;
}
