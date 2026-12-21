#include <stdio.h>
#include <string.h>
#include "fatx.h"
int main(int argc, char** argv) {
  struct fatx_fs fs; memset(&fs, 0, sizeof fs);
  int r = fatx_disk_format(&fs, argv[1], 512, FATX_FORMAT_RETAIL, 32);
  printf("format: %d\n", r);
  return r;
}
