#!/usr/bin/env python3
"""Makes online_netplay.cpp and online_netplay.h: client/ and the parts of
Monocypher it uses as one file, for a game built with Microsoft's compiler of
its day (Visual C++ 7.1) and linked into the original executable.

  game/make_source.py            write them
  game/make_source.py --check    fail if they are not what client/ makes

- Every name at file scope starts with online_, so none can be taken for one
  of the game's, and no function has a static of its own.
- No <stdint.h>: that compiler has none.
- C++, as Monocypher declares variables where C89 does not let it (it is also
  C++98 by design). What a game calls is extern "C".
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
CLIENT = HERE.parent / "client"
TYPES = """#ifndef ONLINE_NETPLAY_TYPES
#define ONLINE_NETPLAY_TYPES
#include <stddef.h>
#if defined(_MSC_VER) && _MSC_VER < 1600
typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
typedef unsigned int uint32_t;
typedef unsigned __int64 uint64_t;
typedef signed char int8_t;
typedef short int16_t;
typedef int int32_t;
typedef __int64 int64_t;
#else
#include <stdint.h>
#endif
#endif
"""
TOKEN = re.compile(r'("(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|/\*.*?\*/|//[^\n]*)|([A-Za-z_]\w*)', re.S)


def words(text):
    return {m.group(2) for m in TOKEN.finditer(text) if m.group(2)}


def rename(text, names):
    return TOKEN.sub(lambda m: m.group(1) or ("online_" + m.group(2) if m.group(2) in names else m.group(2)), text)


def without_includes(text):
    # (nor the wrappers for C++: the whole file is one extern "C")
    text = re.sub(r"^#if(?:def)? *(?:MONOCYPHER_CPP_NAMESPACE|__cplusplus)\n.*?^#endif[^\n]*\n", "", text, flags=re.M | re.S)
    return re.sub(r"^#include[^\n]*\n", "", text, flags=re.M)


def chunks(text):
    """Pieces that start at the left margin and end with a } there, or a ;."""
    out, current, depth = [], [], 0
    for line in text.splitlines(keepends=True):
        current.append(line)
        code = re.sub(r"//.*|/\*.*?\*/", "", line)
        depth += code.count("{") - code.count("}")
        if depth == 0 and not line.rstrip().endswith("\\") and (
                re.match(r"\}", line) or line.startswith("#") or (code.rstrip().endswith(";"))
                or (code.rstrip().endswith("}") and "{" in "".join(current)) or not line.strip()):
            out.append("".join(current))
            current = []
    out.append("".join(current))
    return out


DEFINES = re.compile(r"^(?:static\s+|const\s+|unsigned\s+|extern\s+)*[A-Za-z_]\w*[\s*]+(\w+)\s*(?:\(|\[|=)", re.M)


def defined(chunk):
    """The function or table a chunk defines at file scope, if it does."""
    code = re.sub(r"//[^\n]*|/\*.*?\*/", "", chunk, flags=re.S).lstrip()
    if code.startswith(("#", "typedef", "enum", "struct")):
        return None
    match = DEFINES.match(code)
    return match.group(1) if match else None


def main():
    header = (CLIENT / "netplay.h").read_text() + "".join(
        "\n" + re.sub(r'#include (?:"\w+\.h"|<stdint\.h>)\n', "", (CLIENT / name).read_text())
        for name in ("lockstep.h", "link.h", "social.h"))
    source = without_includes((CLIENT / "netplay.c").read_text()) + "".join(
        f"\n/* ---------- client/{name} */\n\n" + without_includes((CLIENT / name).read_text())
        for name in ("lockstep.c", "link.c", "social.c"))
    crypto_h = without_includes((CLIENT / "monocypher/monocypher.h").read_text())
    crypto_c = without_includes((CLIENT / "monocypher/monocypher.c").read_text())
    if re.search(r"^[ \t]+static\b", source, re.M):
        sys.exit("client/netplay.c: a static inside a function; the game's build refuses those")

    inside = "\tstatic const u8 base_point[32] = {9};\n"
    at = "void crypto_x25519_public_key("
    if crypto_c.count(inside) != 1 or crypto_c.count(at) != 1:
        sys.exit("Monocypher changed: look at crypto_x25519_public_key again")
    crypto_c = crypto_c.replace(inside, "").replace(at, "static const u8 base_point[32] = {9};\n\n" + at)
    pieces = chunks(crypto_c)
    # what nothing reaches from netplay.c goes, until nothing more does
    while True:
        uses = [words(re.sub(r"//[^\n]*", "", piece)) for piece in pieces]
        keep = []
        for index, piece in enumerate(pieces):
            name = defined(piece)
            if name and name not in words(source) and not any(
                    name in used for other, used in enumerate(uses) if other != index):
                continue
            keep.append(piece)
        if len(keep) == len(pieces):
            break
        pieces = keep
    crypto_c = "".join(pieces)
    left = {defined(piece) for piece in pieces} - {None}
    declarations = []
    for piece in chunks(crypto_h):
        code = re.sub(r"//[^\n]*|/\*.*?\*/", "", piece, flags=re.S).strip()
        name = re.search(r"\b(crypto_\w+)\s*(?:\(|;)", code) if not code.startswith(("typedef", "#")) else None
        if name and code.endswith(";") and "{" not in code and name.group(1) not in left:
            continue
        declarations.append(piece)
    crypto_h = "".join(declarations)

    names = set(left) | {defined(c) for c in chunks(source)} - {None}
    names |= set(re.findall(r"^\w[\w\s*]*?\b((?:np|link|social)_\w+)\(", header, re.M))
    made = ("/* Made by game/make_source.py from client/: change that, not this. */\n")
    out_h = made + rename(header.replace("#include <stddef.h>\n#include <stdint.h>\n", TYPES), names)
    out_c = (made + '\n#include "online_netplay.h"\n\n#include <string.h>\n\n'
             + "/* ---------- Monocypher, the parts used (its licence follows) */\n\n"
             + 'extern "C" {\n' + rename(crypto_h, names) + "\n" + rename(crypto_c, names)
             + "\n/* ---------- client/netplay.c */\n\n" + rename(source, names) + "\n}\n")
    # (C++ would mangle the names of its static functions)
    out_c = re.sub(r"^static (?!const\b)", "", out_c, flags=re.M)
    out_c = re.sub(r"\n{4,}", "\n\n\n", out_c)
    files = {HERE / "online_netplay.h": out_h, HERE / "online_netplay.cpp": out_c}
    if "--check" in sys.argv:
        old = [p.name for p, t in files.items() if not p.exists() or p.read_text() != t]
        sys.exit(f"out of date: {', '.join(old)}: run game/make_source.py" if old else 0)
    for path, text in files.items():
        path.write_text(text)
    print(f"{len(names)} names, online_netplay.cpp {len(out_c.splitlines())} lines")


main()
