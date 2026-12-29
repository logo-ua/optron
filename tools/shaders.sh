#!/bin/bash
# compile shaders with the original Microsoft HLSL compiler (native d3dcompiler_47 under Wine)
cd /home/claude/optron/tools
WINEDLLOVERRIDES="d3dcompiler_47=n" /home/claude/t/w fxc.exe ../shaders/ui.hlsl ../src/shaders.h vs:vs_4_0 ps_shape:ps_4_0 ps_light:ps_4_0 ps_fins:ps_4_0 ps_quad:ps_4_0 ps_mask:ps_4_0 ps_tex:ps_4_0 ps_glass:ps_4_0 ps_down:ps_4_0 ps_up:ps_4_0 ps_image:ps_4_0
