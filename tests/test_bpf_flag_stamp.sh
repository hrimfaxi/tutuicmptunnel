#!/usr/bin/env bash
# 验证 bpf/Makefile 的编译参数 stamp：
# 1) 参数不变时重复 make 不重编 .o/.skel.h；
# 2) 切换 ENABLE_XDP_INGRESS 等编译参数（源码 mtime 不变）时，.bpf.o、.debug.bpf.o 和 .skel.h 都重编。
set -euo pipefail

repo="${1:?usage: test_bpf_flag_stamp.sh <repo_root>}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

mkdir -p "$tmp/bpf" "$tmp/bin"
ln -s "$repo/bpf/Makefile" "$tmp/bpf/Makefile"
ln -s "$repo/bpf/tutuicmptunnel.bpf.c" "$tmp/bpf/tutuicmptunnel.bpf.c"
ln -s "$repo/common" "$tmp/common"
ln -s "$repo/libbpf" "$tmp/libbpf"

# 假的 clang：把参数写进产物，并累加调用次数，便于断言是否真的重编了
cat > "$tmp/bin/clang" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
count_file="$(dirname "$0")/../clang.calls"
n=0
[ -f "$count_file" ] && n=$(cat "$count_file")
echo $((n + 1)) > "$count_file"
out=""
prev=""
for a in "$@"; do
  [ "$prev" = "-o" ] && out="$a"
  prev="$a"
done
[ -n "$out" ] || { echo "fake clang: missing -o" >&2; exit 1; }
printf 'FLAGS:' > "$out"
printf ' %s' "$@" >> "$out"
printf '\n' >> "$out"
EOF
chmod +x "$tmp/bin/clang"

# 假的 bpftool：gen object 复制输入到输出；gen skeleton 把 .o 内容打印到 stdout
cat > "$tmp/bin/bpftool" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
if [ "${1:-}" = "gen" ] && [ "${2:-}" = "object" ]; then
  cp "$4" "$3"
elif [ "${1:-}" = "gen" ] && [ "${2:-}" = "skeleton" ]; then
  cat "$3"
else
  echo "fake bpftool: unexpected args $*" >&2
  exit 1
fi
EOF
chmod +x "$tmp/bin/bpftool"

mk() {
  make -s -C "$tmp/bpf" USE_BTF=0 CLANG="$tmp/bin/clang" BPFTOOL="$tmp/bin/bpftool" "$@" \
    tutuicmptunnel.bpf.o tutuicmptunnel.skel.h tutuicmptunnel.debug.skel.h
}

calls() {
  cat "$tmp/clang.calls"
}

# 第 1 次：ENABLE_XDP_INGRESS=0
mk ENABLE_XDP_INGRESS=0
c1=$(calls)
[ "$c1" = "2" ] || { echo "expected 2 clang calls (release+debug), got $c1" >&2; exit 1; }
if grep -q -- "-DENABLE_XDP_INGRESS=1" "$tmp/bpf/tutuicmptunnel.skel.h"; then
  echo "release skel unexpectedly has ENABLE_XDP_INGRESS=1" >&2
  exit 1
fi
if grep -q -- "-DENABLE_XDP_INGRESS=1" "$tmp/bpf/tutuicmptunnel.debug.skel.h"; then
  echo "debug skel unexpectedly has ENABLE_XDP_INGRESS=1" >&2
  exit 1
fi

# 第 2 次：相同参数重复 make，不应重编（clang 调用次数不变）
mk ENABLE_XDP_INGRESS=0
[ "$(calls)" = "$c1" ] || { echo "rebuilt without flag change: calls=$(calls)" >&2; exit 1; }

# 第 3 次：切换 ENABLE_XDP_INGRESS=1，源码未动也必须重编 release + debug
mk ENABLE_XDP_INGRESS=1
[ "$(calls)" = "4" ] || { echo "expected rebuild on flag change, calls=$(calls)" >&2; exit 1; }
grep -q -- "-DENABLE_XDP_INGRESS=1" "$tmp/bpf/tutuicmptunnel.skel.h" || {
  echo "release skel was not rebuilt with ENABLE_XDP_INGRESS=1" >&2
  exit 1
}
grep -q -- "-DENABLE_XDP_INGRESS=1" "$tmp/bpf/tutuicmptunnel.debug.skel.h" || {
  echo "debug skel was not rebuilt with ENABLE_XDP_INGRESS=1" >&2
  exit 1
}

# 第 4 次：切回 ENABLE_XDP_INGRESS=0，也要再切回来
mk ENABLE_XDP_INGRESS=0
[ "$(calls)" = "6" ] || { echo "expected rebuild when switching back, calls=$(calls)" >&2; exit 1; }
if grep -q -- "-DENABLE_XDP_INGRESS=1" "$tmp/bpf/tutuicmptunnel.skel.h"; then
  echo "release skel still has stale ENABLE_XDP_INGRESS=1" >&2
  exit 1
fi

# 第 5 次：CMake option 风格 ENABLE_XDP_INGRESS=ON 必须等价于 1（触发 BPF 的 XDP 编译宏）
mk ENABLE_XDP_INGRESS=ON
[ "$(calls)" = "8" ] || { echo "expected rebuild for ENABLE_XDP_INGRESS=ON, calls=$(calls)" >&2; exit 1; }
grep -q -- "-DENABLE_XDP_INGRESS=1" "$tmp/bpf/tutuicmptunnel.skel.h" || {
  echo "ENABLE_XDP_INGRESS=ON did not enable XDP in BPF CFLAGS" >&2
  exit 1
}

# 第 6 次：ENABLE_XDP_INGRESS=OFF 等价于 0，同样关闭宏并触发重编回 TC
mk ENABLE_XDP_INGRESS=OFF
[ "$(calls)" = "10" ] || { echo "expected rebuild for ENABLE_XDP_INGRESS=OFF, calls=$(calls)" >&2; exit 1; }
if grep -q -- "-DENABLE_XDP_INGRESS=1" "$tmp/bpf/tutuicmptunnel.skel.h"; then
  echo "ENABLE_XDP_INGRESS=OFF did not disable XDP in BPF CFLAGS" >&2
  exit 1
fi

# make clean 应清理 stamp，清理后无残留
make -s -C "$tmp/bpf" USE_BTF=0 clean
[ ! -e "$tmp/bpf/.bpf-flags.stamp" ] || { echo "clean did not remove .bpf-flags.stamp" >&2; exit 1; }

echo "ok"
