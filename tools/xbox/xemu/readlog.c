#include <stdio.h>
#include <string.h>
#include "fatx.h"
int main(int argc, char** argv) {
  struct fatx_fs fs; memset(&fs,0,sizeof fs);
  uint64_t off, size; fatx_drive_to_offset_size('e', &off, &size);
  if (fatx_open_device(&fs, argv[1], off, size, 512, FATX_READ_FROM_SUPERBLOCK)) { puts("open fail"); return 1; }
  struct fatx_attr a; if (fatx_get_attr(&fs, argv[2], &a)) { puts("no file"); return 1; }
  static char buf[1<<20]; size_t n = a.file_size < sizeof buf ? a.file_size : sizeof buf;
  long r = fatx_read(&fs, argv[2], 0, n, buf); fwrite(buf,1,r>0?r:0,stdout); return 0;
}
