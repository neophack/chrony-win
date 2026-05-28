#!/usr/bin/env python3
"""Pack web files into a C source file for Mongoose's packed filesystem."""

import os
import sys
import time

WEB_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "web")
OUTPUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "packed_fs.c")

WEB_FILES = ["index.html", "style.css", "app.js"]


def file_to_c_array(filepath):
    with open(filepath, "rb") as f:
        data = f.read()
    mtime = int(os.path.getmtime(filepath))
    return data, mtime


def c_var_name(filename):
    return "file_" + filename.replace(".", "_").replace("-", "_")


def main():
    output = sys.argv[1] if len(sys.argv) > 1 else OUTPUT

    entries = []
    for name in WEB_FILES:
        path = os.path.join(WEB_DIR, name)
        if not os.path.isfile(path):
            print(f"Warning: {path} not found, skipping", file=sys.stderr)
            continue
        data, mtime = file_to_c_array(path)
        entries.append((name, c_var_name(name), data, mtime))

    with open(output, "w", encoding="utf-8") as out:
        out.write('#include "third_party/mongoose/mongoose.h"\n\n')

        for name, var, data, mtime in entries:
            out.write(f"static const unsigned char {var}[] = {{\n")
            for i in range(0, len(data), 16):
                chunk = data[i : i + 16]
                hex_vals = ", ".join(f"0x{b:02x}" for b in chunk)
                out.write(f"  {hex_vals},\n")
            out.write("};\n\n")

        out.write("const struct mg_mem_file mg_packed_files[] = {\n")
        for name, var, data, mtime in entries:
            out.write(
                f'  {{"web/{name}", {var}, sizeof({var}), {mtime}}},\n'
            )
        out.write("  {NULL, NULL, 0, 0}\n")
        out.write("};\n")

    total = sum(len(e[2]) for e in entries)
    print(f"Packed {len(entries)} files ({total} bytes) -> {output}")


if __name__ == "__main__":
    main()
