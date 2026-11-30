#!/bin/sh
# Build the Vulkan-direct probe/compositor on the device.
set -e
cd "$(dirname "$0")"
glslangValidator -V shaders/fullscreen.vert -o fullscreen.vert.spv
glslangValidator -V shaders/color.frag -o color.frag.spv
glslangValidator -V shaders/quad.vert -o quad.vert.spv
glslangValidator -V shaders/tex.frag -o tex.frag.spv
python3 - <<'PY'
def carray(name, path):
    b = open(path, 'rb').read()
    vals = ','.join(str(x) for x in b)
    return f"unsigned char {name}[] = {{{vals}}};\nunsigned int {name}_len = {len(b)};\n"
out = (carray('fullscreen_vert_spv', 'fullscreen.vert.spv') +
       carray('color_frag_spv', 'color.frag.spv') +
       carray('quad_vert_spv', 'quad.vert.spv') +
       carray('tex_frag_spv', 'tex.frag.spv'))
open('shaders.h', 'w').write(out)
PY
gcc -O2 -o vkoffscreen vkoffscreen.c -lvulkan
gcc -O2 -o vkpresent vkpresent.c -lvulkan -lX11
gcc -O2 -o vkomp vkomp.c -lvulkan -lX11 -lXcomposite
gcc -O2 -I/usr/include/libdrm -o vkdrm vkdrm.c -lvulkan -lX11 -lXcomposite -ldrm
gcc -O2 -I/usr/include/libdrm -o vkzero vkzero.c -lvulkan -lX11 -lXcomposite -ldrm
gcc -O2 -I/usr/include/libdrm -o vkexport vkexport.c -lvulkan -ldrm
gcc -O2 -I/usr/include/libdrm -o eglzero eglzero.c -lEGL -lGLESv2 -ldrm
echo BUILD_OK
