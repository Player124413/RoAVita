"""Genera las tablas COM del Direct3D 11 / DXGI "nulo" del port de Android (tools/android_run), a partir
de las cabeceras publicas de MinGW-w64 (fetch_headers.py las descarga de github.com/mingw-w64).

Es la version portatil de tools/vita_run/gen_com.py: no hace falta MSYS2 ni el gcc i686 (mide los
tamanos de las estructuras de descripcion con ctypes, que en un host de 32 bits coincide con lo que ve
el juego). La salida solo deriva de cabeceras publicas, no del juego, asi que puede ir en el repo.

Uso: python3 tools/android_run/gen_com_android.py <carpeta con d3d11.h...> <salida com_tables.c>
"""
import json
import os
import re
import struct
import subprocess
import sys
import tempfile

WANT = re.compile(r"^(ID3D11|IDXGI)")
SKIP = {"ID3D11Debug", "ID3D11InfoQueue", "ID3D11SwitchToRef", "ID3D11TracingDevice", "ID3D11RefTrackingOptions",
        "ID3D11RefDefaultTrackingOptions", "ID3D11ShaderReflection", "ID3D11ShaderTrace", "ID3D11ShaderTraceFactory",
        "ID3D11FunctionReflection", "ID3D11LibraryReflection", "ID3D11Module", "ID3D11ModuleInstance", "ID3D11Linker",
        "ID3D11FunctionLinkingGraph", "ID3D11LinkingNode"}
EIGHT = {"UINT64", "INT64", "LARGE_INTEGER", "DOUBLE", "double", "ULONGLONG", "LONGLONG"}
HEADERS = ["dxgi.h", "dxgi1_2.h", "d3d11.h", "d3d11_1.h"]


def parse(indir):
    text = "\n".join(open(os.path.join(indir, h), encoding="latin-1").read() for h in HEADERS)
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)
    iids = {}
    for m in re.finditer(r"__CRT_UUID_DECL\((\w+),\s*([^)]*)\)", text):
        iids[m.group(1)] = [int(x.strip(), 0) for x in m.group(2).replace("\n", " ").split(",") if x.strip()]
    for m in re.finditer(r"DEFINE_GUID\(IID_(\w+),\s*([^)]*)\)", text):
        iids.setdefault(m.group(1), [int(x.strip(), 0) for x in m.group(2).replace("\n", " ").split(",") if x.strip()])
    ifaces = {}
    for m in re.finditer(r"typedef struct (\w+)Vtbl \{(.*?)\} \1Vtbl;", text, re.S):
        name, body = m.group(1), m.group(2)
        if not WANT.match(name) or name in SKIP or name in ifaces:
            continue
        meths = []
        for mm in re.finditer(r"([\w ]+?)\s*\(STDMETHODCALLTYPE \*(\w+)\)\s*\((.*?)\);", body, re.S):
            ret, mname, params = mm.group(1).strip(), mm.group(2), mm.group(3)
            args = []
            for p in [x.strip() for x in re.sub(r"\s+", " ", params).split(",") if x.strip()]:
                arr = "[" in p
                p0 = re.sub(r"\[.*?\]", "", p).strip()
                toks = p0.replace("*", " * ").split()
                pname = toks[-1]
                ptrs = toks.count("*") + (1 if arr else 0)
                base = [t for t in toks[:-1] if t not in ("const", "*", "struct", "enum")]
                btype = base[-1] if base else ""
                size = 8 if ptrs == 0 and btype in EIGHT else 4
                args.append((btype, ptrs, pname, "const" in toks, size))
            meths.append((ret, mname, args))
        ifaces[name] = meths
    return iids, ifaces


def sizes_c(indir, desc_types):
    """Compila y ejecuta un programa de 32 bits que imprime sizeof de cada descripcion (los tamanos que ve el juego)."""
    src = "#include <stdio.h>\n"
    for h in ("d3d11_1.h", "dxgi1_2.h"):
        src += f'#include "{os.path.join(indir, h)}"\n'
    src += "int main(void){\n"
    for t in desc_types:
        src += f'printf("{t} %u\\n", (unsigned)sizeof({t}));\n'
    src += "return 0;}\n"
    out = os.path.join(tempfile.mkdtemp(prefix="com_sizes_"), "sizes")
    r = subprocess.run(["gcc", "-m32", "-w", "-o", out, "-x", "c", "-"], input=src, text=True,
                       capture_output=True)
    if r.returncode:
        raise SystemExit("no se pudieron medir los tamanos con gcc -m32:\n" + r.stderr[-2000:])
    res = subprocess.run([out], capture_output=True, text=True)
    return {l.split()[0]: int(l.split()[1]) for l in res.stdout.splitlines() if l.strip()}


def fallback_sizes(desc_types):
    """Tamanos en 32 bits escritos a mano (contrastados con el gcc i686 de MSYS2 en tools/vita_run/gen_com.py)."""
    base = {
        "D3D11_TEXTURE2D_DESC": 44, "D3D11_BUFFER_DESC": 24, "D3D11_SAMPLER_DESC": 52,
        "D3D11_BLEND_DESC": 40, "D3D11_RASTERIZER_DESC": 40, "D3D11_DEPTH_STENCIL_DESC": 52,
        "D3D11_SHADER_RESOURCE_VIEW_DESC": 20, "D3D11_RENDER_TARGET_VIEW_DESC": 20,
        "D3D11_DEPTH_STENCIL_VIEW_DESC": 20, "D3D11_SUBRESOURCE_DATA": 16,
        "D3D11_INPUT_ELEMENT_DESC": 28, "D3D11_VIEWPORT": 24, "D3D11_BOX": 24,
        "DXGI_SWAP_CHAIN_DESC": 60, "DXGI_MODE_DESC": 28, "DXGI_SAMPLE_DESC": 8, "DXGI_ADAPTER_DESC": 300,
        "D3D11_TEXTURE1D_DESC": 32, "D3D11_TEXTURE3D_DESC": 40, "D3D11_QUERY_DESC": 8,
        "D3D11_BUFFER_SRV": 16, "D3D11_UNORDERED_ACCESS_VIEW_DESC": 24, "D3D11_DEPTH_STENCILOP_DESC": 20,
    }
    return {t: base.get(t, 16) for t in desc_types}


def main():
    indir, outp = sys.argv[1:3]
    iids, ifaces = parse(indir)
    names = sorted(ifaces, key=lambda n: (not n.startswith("IDXGI"), n))
    idx = {n: i for i, n in enumerate(names)}
    desc_types = set()
    for n in names:
        for ret, mname, args in ifaces[n]:
            for t, ptrs, pn, c, sz in args[1:]:
                if ptrs == 1 and re.search(r"_DESC1?$|_DESC\d?$", t):
                    desc_types.add(t)
    desc_types = sorted(desc_types)
    try:
        sizes = sizes_c(indir, desc_types)
    except SystemExit as e:
        print(f"aviso: {e}; se usan los tamanos escritos a mano", file=sys.stderr)
        sizes = fallback_sizes(desc_types)
    slots = [(n, k) for n in names for k in range(len(ifaces[n]))]
    W = ["/* Generado por tools/android_run/gen_com_android.py a partir de las cabeceras publicas de MinGW-w64:",
         "   interfaces, IID y firmas de Direct3D 11 / DXGI. No editar. */", '#include "com.h"',
         f"const int com_niface = {len(names)};", f"const int com_nslot = {len(slots)};"]
    rows = []
    for n in names:
        for k, (ret, mname, args) in enumerate(ifaces[n]):
            nb = sum(a[4] for a in args)
            out_if = out_arg = riid_arg = desc_arg = desc_size = in_obj = -1
            for ai, (t, ptrs, pn, c, sz) in enumerate(args):
                if ai == 0:
                    continue
                if ptrs == 2 and t in idx and out_arg < 0:
                    out_if, out_arg = idx[t], ai
                if ptrs == 2 and t == "void" and out_arg < 0:
                    out_arg = ai
                if t in ("REFIID", "REFGUID") and riid_arg < 0:
                    riid_arg = ai
                if ptrs == 1 and t in sizes and desc_arg < 0:
                    desc_arg, desc_size = ai, sizes[t]
                if ptrs == 1 and t in idx and in_obj < 0:
                    in_obj = ai
            rk = 0 if ret == "HRESULT" else 1 if ret == "ULONG" else 2 if ret == "void" else 3
            rows.append(f'  {{"{mname}", {nb}, {rk}, {out_if}, {out_arg}, {riid_arg}, {desc_arg}, {desc_size}, '
                        f'{in_obj}, {1 if desc_arg >= 0 and not args[desc_arg][3] else 0}}}')
    W.append("const com_method com_methods[] = {\n" + ",\n".join(rows) + "\n};")
    first, irows = 0, []
    for n in names:
        g = iids.get(n)
        if g and len(g) >= 4:
            gs = "{0x%08x, 0x%04x, 0x%04x, {%s}}" % (g[0], g[1], g[2], ", ".join("0x%02x" % b for b in g[3:]))
            d1 = g[0]
        else:
            gs, d1 = "{0, 0, 0, {0}}", 0
        irows.append(f'  {{"{n}", {first}, {len(ifaces[n])}, {gs}}}')
        first += len(ifaces[n])
    W.append("const com_iface com_ifaces[] = {\n" + ",\n".join(irows) + "\n};")
    with open(outp, "w") as f:
        f.write("\n".join(W) + "\n")
    print(f"interfaces {len(names)}, metodos {len(slots)}, descripciones {len(sizes)} -> {outp}")


if __name__ == "__main__":
    main()
