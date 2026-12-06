# Keep the default title art in libmugen.so so imported game folders need no extra files.
file(READ "${INPUT}" title_art HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," title_art "${title_art}")
string(REGEX REPLACE "([^,]+,[^,]+,[^,]+,[^,]+,[^,]+,[^,]+,[^,]+,[^,]+,)" "\\1\n" title_art "${title_art}")
file(WRITE "${OUTPUT}" "static const unsigned char title_ring_art[] = {\n${title_art}\n};\n")
