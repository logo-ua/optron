// tiny offline HLSL compiler: fxc in.hlsl out.h entry:profile ...
#include <windows.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <string>
#include <vector>
int main(int c, char** v) {
    FILE* f = fopen(v[1], "rb"); std::string s; char b[4096]; size_t n; while ((n = fread(b, 1, 4096, f)) > 0) s.append(b, n); fclose(f);
    f = fopen(v[2], "wb"); fprintf(f, "// generated from ui.hlsl by tools/fxc\n#pragma once\n");
    for (int i = 3; i < c; i++) {
        std::string a = v[i]; size_t p = a.find(':'); std::string e = a.substr(0, p), t = a.substr(p + 1);
        ID3DBlob *o = 0, *er = 0, *st = 0;
        HRESULT hr = D3DCompile(s.data(), s.size(), "ui.hlsl", 0, 0, e.c_str(), t.c_str(), D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &o, &er);
        if (er) printf("%s: %s\n", e.c_str(), (char*)er->GetBufferPointer());
        if (FAILED(hr)) return 1;
        if (SUCCEEDED(D3DStripShader(o->GetBufferPointer(), o->GetBufferSize(), D3DCOMPILER_STRIP_REFLECTION_DATA | D3DCOMPILER_STRIP_DEBUG_INFO, &st)) && st) o = st;
        fprintf(f, "static const unsigned char g_%s[] = {", e.c_str());
        auto* d = (unsigned char*)o->GetBufferPointer(); for (size_t k = 0; k < o->GetBufferSize(); k++) fprintf(f, "%s%u,", k % 32 ? "" : "\n", d[k]);
        fprintf(f, "\n};\n"); printf("%s %u bytes\n", e.c_str(), (unsigned)o->GetBufferSize());
    }
    fclose(f); return 0;
}
