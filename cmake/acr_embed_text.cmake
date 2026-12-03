# Builds one text file into the program as a C string.
#   cmake -DIN=<file> -DOUT=<file.c> -DNAME=<symbol> -P acr_embed_text.cmake
# A missing file gives an empty string.
set(hex "")
set(bytes 0)
if(EXISTS "${IN}")
    file(READ "${IN}" hex HEX)
    string(LENGTH "${hex}" hexlen)
    math(EXPR bytes "${hexlen} / 2")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," hex "${hex}")
    string(REGEX REPLACE "(0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,)" "\\1\n" hex "${hex}")
endif()
set(body "/* Made by cmake/acr_embed_text.cmake: don't edit. */\n#include <stddef.h>\n\nstatic const unsigned char data_[] = {\n${hex}0x00};\nconst char *const ${NAME} = (const char *)data_;\nconst size_t ${NAME}_len = ${bytes};\n")
file(WRITE "${OUT}.tmp" "${body}")
file(COPY_FILE "${OUT}.tmp" "${OUT}" ONLY_IF_DIFFERENT)
file(REMOVE "${OUT}.tmp")
