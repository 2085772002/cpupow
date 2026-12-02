/* 说明：compute/mode.c — 运行模式判定【计算层】
 * 
 * 职责：把「当前前台是谁」翻译成「该用哪个调度模式」。
 * 依赖：只依赖 platform 层暴露的探测与规则查询接口；本模块自身不做 IO。
 * 对外：determine_mode。
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "../cpupow.h"
#include "../core/util.h"
#include "../collect/foreground.h"
#include "../compute/pkgrules.h"
#include "mode.h"

/* 说明：探测前台并匹配规则；探测失败时包名填 "unknown" 并回落到默认模式。
 * 规则匹配语义（子串、首个命中）由 pkg_rules_resolve 负责，本层不留副本。
 */
/* 说明：v1.0.7：外部接管与应用规则的联合解析。
 * 设计目标：两者不打架——
 *   · 应用页里明确配过模式的应用，永远听应用页的（外部接管不越权）；
 *   · 没单独配过的应用（默认），才交给外部接管；
 *   · 都没有就是配置里的默认模式。
 * 这样第三方每次前台切换调 powercfg.sh，不会把应用页的配置整体废掉。
 */
RunMode resolve_mode_for(const char *pkg, int manual_active, RunMode manual_mode, const char **src)
{
    RunMode rule_mode = MODE_BALANCE;
    int hit = 0;
    if (!pkg || !pkg[0] || strcmp(pkg, "unknown") == 0) {
        rule_mode = pkg_rules_default();
    } else {
        hit = pkg_rules_resolve_ex(pkg, &rule_mode);
    }
    if (hit) {
        if (src) *src = "rule";
        return rule_mode;
    }
    if (manual_active) {
        if (src) *src = "manual";
        return manual_mode;
    }
    if (src) *src = "default";
    return rule_mode;
}

RunMode determine_mode_ex(char *out_pkg, size_t len, int manual_active, RunMode manual_mode,
                          const char **src)
{
    if (get_foreground_info(out_pkg, len) != 0)
        safe_strncpy(out_pkg, "unknown", len);
    return resolve_mode_for(out_pkg, manual_active, manual_mode, src);
}

RunMode determine_mode(char *out_pkg, size_t len)
{
    if (get_foreground_info(out_pkg, len) != 0) {
        safe_strncpy(out_pkg, "unknown", len);
        return pkg_rules_default();
    }
    return pkg_rules_resolve(out_pkg);
}
