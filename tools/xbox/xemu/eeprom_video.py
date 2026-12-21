# Set the dashboard video flags (offset 0x94) in a copy of xemu's EEPROM and
# fix its checksum (0x60), to test 480p / 720p / widescreen without the
# dashboard. usage: eeprom_video.py <flags, e.g. 0x00400104> <orig.bin> <out.bin>
# The EEPROM holds the console's serial and keys: never commit one.
import struct, sys
d = bytearray(open(sys.argv[2], 'rb').read())
struct.pack_into('<I', d, 0x94, int(sys.argv[1], 0))
def ck(b):
    hi = lo = 0
    for i in range(0, len(b), 4):
        s = ((hi << 32) | lo) + struct.unpack_from('<I', b, i)[0]
        hi = (s >> 32) & 0xffffffff; lo = s & 0xffffffff
    return (~(hi + lo)) & 0xffffffff
struct.pack_into('<I', d, 0x60, ck(d[0x64:0xC0]))
open(sys.argv[3], 'wb').write(d)
