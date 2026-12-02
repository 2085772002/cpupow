#!/system/bin/sh
# 说明：本模块不拥有全局脚本或其他模块文件。
DIR=/data/adb/modules/cpupow
[ ! -x "$DIR/bin/lifecycle.sh" ] || sh "$DIR/bin/lifecycle.sh" stop
# 说明：v1.0.1：/data 下的第三方兼容入口是本模块生成的，卸载时一并清掉；
# 先确认内容里带 cpupow，避免误删别人同名的文件。
for f in /data/powercfg.sh /data/powercfg.json; do
    [ -f "$f" ] || continue
    grep -q cpupow "$f" 2>/dev/null && rm -f "$f"
done
