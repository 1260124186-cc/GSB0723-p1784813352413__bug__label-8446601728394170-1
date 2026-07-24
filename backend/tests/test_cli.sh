#!/bin/bash
# CLI entry error regression tests
set -u
cd "$(dirname "$0")/.."
BIN=./tcm_detector
fail=0

expect_reject() {
  local desc="$1"; shift
  "$BIN" "$@" >/dev/null 2>&1
  local code=$?
  if [ $code -ne 0 ]; then
    echo "  OK:   $desc (exit=$code)"
  else
    echo "  FAIL: $desc should be rejected but got exit=0"
    fail=1
  fi
}

expect_ok() {
  local desc="$1"; shift
  "$BIN" "$@" >/dev/null 2>&1
  local code=$?
  if [ $code -eq 0 ]; then
    echo "  OK:   $desc (exit=0)"
  else
    echo "  FAIL: $desc should succeed but got exit=$code"
    fail=1
  fi
}

echo "== 缺参/非法入口（应拒绝） =="
expect_reject "-w 缺参（末尾）"        ./records -w
expect_reject "-o 缺参（末尾）"        ./records -o
expect_reject "-w 后跟另一个选项 -j"   ./records -w -j
expect_reject "-w 后跟另一个选项 -v"   ./records -w -v
expect_reject "-o 后跟另一个选项 -j"   ./records -o -j
expect_reject "未知选项 -x"            ./records -x
expect_reject "未知长选项 --foo"       ./records --foo
expect_reject "-w 10abc（脏值）"       ./records -w 10abc
expect_reject "-w 1e3（科学计数）"     ./records -w 1e3
expect_reject "-w 10.5（小数）"        ./records -w 10.5
expect_reject "-w 0（零）"             ./records -w 0
expect_reject "-w -1（负数）"          ./records -w -1
expect_reject "-w abc（非数字）"       ./records -w abc
expect_reject "-w ''（空串）"          ./records -w ""
expect_reject "-w 溢出大值"            ./records -w 9999999999999999999999
expect_reject "无任何参数（argc<2）"

echo ""
echo "== 合法输入（应通过） =="
expect_ok "-w 50"                     ./records -w 50
expect_ok "-w 1"                      ./records -w 1
expect_ok "-j JSON输出"               ./records -j -w 50
expect_ok "-v 详细模式"               ./records -v
expect_ok "-w 007（前导零=7）"        ./records -w 007
expect_ok "-o 指定输出文件"            ./records -w 50 -o /tmp/_tcm_test_out.txt
rm -f /tmp/_tcm_test_out.txt

echo ""
if [ $fail -eq 0 ]; then
  echo "== CLI 入口校验全部通过 =="
else
  echo "== 存在失败用例 =="
  exit 1
fi
