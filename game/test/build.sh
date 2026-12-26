#!/bin/bash
# game/test/build.sh <room code>: out/default.xbe, with clang and lld against
# the Xbox SDK's libraries, as Warthog is built. Needs OXDK (its cxbe, and the
# SDK in xbox/xdk) and Warthog's tools/zero_urw.py.
# The SDK's code is in the result: for your own consoles, not for sharing.
set -euo pipefail
code=${1:?usage: $0 ROOM-CODE}
cd "$(dirname "$0")/.."
oxdk=${OXDK:-$HOME/OXDK}; llvm=${LLVM_DIR:-$HOME/tools/llvm}/bin; warthog=${WARTHOG:-$HOME/warthog-xbox}
xdk=$oxdk/xbox/xdk; out=test/out
mkdir -p $out
python3 make_source.py --check
flags=(-target i386-pc-windows-msvc -march=pentium3 -fms-extensions -fms-compatibility
  -fms-compatibility-version=13.10 -Os -D_XBOX -D_X86_ -DWIN32_LEAN_AND_MEAN -D_NTOS_ -D_MT
  -ffunction-sections -Wno-everything -Werror=implicit-function-declaration "-DAUTO_JOIN=\"$code\"" -I "$xdk/include")
"$llvm/clang" "${flags[@]}" -c online_net.c -o $out/online_net.obj &
"$llvm/clang" "${flags[@]}" -c test/main.c -o $out/main.obj &
"$llvm/clang++" "${flags[@]}" -fno-exceptions -fno-rtti -c online_netplay.cpp -o $out/online_netplay.obj &
wait
"$llvm/lld-link" /nologo /subsystem:windows /fixed:no /base:0x00010000 /stack:65536 /machine:x86 \
  /entry:mainCRTStartup /opt:ref,noicf /nodefaultlib /safeseh:no /merge:.edata=.edataxb "/libpath:$xdk/lib" \
  /map:$out/test.map /out:$out/test.exe $out/main.obj $out/online_net.obj $out/online_netplay.obj \
  libcmt.lib oldnames.lib xboxkrnl.lib xnet.lib xapilib.lib d3d8.lib
python3 "$warthog/tools/zero_urw.py" $out/test.exe $out/test.map
"$oxdk/xbox/tools/cxbe/cxbe" -MODE:RETAIL -TITLE:"Netplay SDK test" -OUT:$out/default.xbe $out/test.exe
ls -l $out/default.xbe
