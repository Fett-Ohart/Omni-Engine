# Print the game's log (E:\\tyrax-log.txt) straight out of xemu's raw
# hard-disk image, without mounting FATX. usage: rawlog.py <xbox_hdd.img>
import sys, mmap
f = open(sys.argv[1], 'rb'); m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
for key in (b'TyraX Xbox: video up', b'LOG: '):
    i = m.find(key)
    if i < 0: continue
    while i > 0 and m[i-1] not in (0, 0xff): i -= 1
    end = i
    while end < len(m) and m[end] not in (0, 0xff): end += 1
    print(m[i:end].decode('latin1')); print('-----'); break
