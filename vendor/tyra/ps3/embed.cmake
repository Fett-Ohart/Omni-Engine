# Links a file's bytes in as `extern const unsigned char NAME[], NAME_end[]`:
# cmake -DIN= -DOUT= -DNAME= -P embed.cmake
file(WRITE ${OUT} "/* ${NAME} */
asm(\".section .rodata.${NAME},\\\"a\\\"\\n\"
    \".balign 64\\n.globl ${NAME}\\n${NAME}:\\n\"
    \".incbin \\\"${IN}\\\"\\n\"
    \".globl ${NAME}_end\\n${NAME}_end:\\n.byte 0\\n.previous\\n\");
")
