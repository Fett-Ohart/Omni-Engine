# The PS2's hardware registers live at fixed addresses (0x10000000 ...). On PC
# and Xbox that memory is mapped; on a PS3 a program's own code and data sit
# there. So ps2sdk's register headers are copied with each address turned into
# a place in tyraPs3Registers (src/ps3_system.cpp).
#   ps2_registers(<header> <out dir>)
function(ps2_registers header out)
  get_filename_component(_n ${header} NAME)
  file(READ ${header} _text)
  string(REGEX REPLACE "0x(10|11|12|70)00([0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f])([^0-9A-Fa-f])"
    "TYRA_PS3_REGISTER(0x\\1,0x\\2)\\3" _text "${_text}")
  file(WRITE ${out}/${_n}.new "#ifndef TYRA_PS3_REGISTER
#ifdef __cplusplus
extern \"C\"
#else
extern
#endif
unsigned char tyraPs3Registers[4][0x10000];
#define TYRA_PS3_REGISTER(bank, at) \\
  (&tyraPs3Registers[(bank) == 0x70 ? 3 : (bank) - 0x10][at])
#endif
${_text}")
  configure_file(${out}/${_n}.new ${out}/${_n} COPYONLY)
endfunction()
