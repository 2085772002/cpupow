#!/system/bin/sh
# 说明：第三方对接入口（v1.0.1）。
# 第三方应用在每次前台切换时读取 powercfg.json 的 entry 字段并调用本脚本，把模式名作为第一个参数。
# 本脚本只记录「意图」——真正写硬件仍由守护进程按 cpu_policy.json 执行，所以这里不做任何校验硬件的事。
# v1.0.8：守护进程会把这条意图「归档」到当前前台应用的规则里（等同在应用页给该应用改一次模式），
# 之后指令文件被消费掉；写 auto 则删掉该应用的单独规则。
#
# 退出码：
#   0 已受理（含「本来就是该模式」「解除自动模式时本来就没设」）
#   2 参数不合法
#   3 模块未安装 / 目录异常
#   4 模块已停用
#   5 写入失败
set -u
DIR=/data/adb/modules/cpupow
FILE="$DIR/manual_mode.txt"

usage() {
    printf '用法: %s <模式>\n' "$0" >&2
    printf '  省电 powersave | 均衡 balance | 性能 performance | 极速 fast\n' >&2
    printf '  自动 auto —— 解除手动模式，回到按前台应用自动判定\n' >&2
    exit 2
}

[ "$#" -eq 1 ] || usage

# 说明：中英文与数字别名都收——第三方可能直接传「省电」这类中文名。
case "$1" in
    powersave|省电|save|0)   mode=powersave ;;
    balance|均衡|1)          mode=balance ;;
    performance|性能|perf|2) mode=performance ;;
    fast|极速|boost|3)       mode=fast ;;
    auto|自动|clear|off|-)   mode=auto ;;
    *) usage ;;
esac

[ -d "$DIR" ] || { printf 'cpupow 未安装：%s 不存在\n' "$DIR" >&2; exit 3; }
[ -r "$DIR/module.prop" ] || { printf 'cpupow 目录异常：缺 module.prop\n' "$DIR" >&2; exit 3; }
if [ -e "$DIR/disable" ]; then
    printf 'cpupow 已停用，本次请求被忽略\n' >&2
    exit 4
fi

# 说明：v1.0.8：auto 也写成指令文件（内容 auto）——由守护进程删掉「当前前台应用」的规则。
# 以前是直接删文件，现在语义变成「把决定权还给该应用的默认/自动判定」，所以要送达。
if [ "$mode" = auto ]; then
    if [ -e "$FILE" ] && [ "$(cat "$FILE" 2>/dev/null)" = auto ]; then
        exit 0                          # 已有一条 pending 的 auto 指令
    fi
    tmp="$FILE.tmp.$$"
    printf 'auto\n' > "$tmp" 2>/dev/null || { rm -f "$tmp"; printf '写入失败：%s 不可写\n' "$DIR" >&2; exit 5; }
    chmod 644 "$tmp" 2>/dev/null
    mv -f "$tmp" "$FILE" 2>/dev/null || { rm -f "$tmp"; printf '提交失败：%s\n' "$FILE" >&2; exit 5; }
    exit 0
fi

# 说明：前台每切一次就会调一次，同值直接返回，避免无意义地触发守护进程热重载。
if [ -r "$FILE" ] && [ "$(cat "$FILE" 2>/dev/null)" = "$mode" ]; then
    exit 0
fi

tmp="$FILE.tmp.$$"
printf '%s\n' "$mode" > "$tmp" 2>/dev/null || { rm -f "$tmp"; printf '写入失败：%s 不可写\n' "$DIR" >&2; exit 5; }
chmod 644 "$tmp" 2>/dev/null
mv -f "$tmp" "$FILE" 2>/dev/null || { rm -f "$tmp"; printf '提交失败：%s\n' "$FILE" >&2; exit 5; }
exit 0
