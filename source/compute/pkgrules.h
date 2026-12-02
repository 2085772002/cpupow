/* 说明：compute/pkgrules.h — 包名规则接口【计算层】 */
#ifndef CPUPOW_PKGRULES_H
#define CPUPOW_PKGRULES_H

#include "../cpupow.h"

/* 说明：重新读取 pkg_rules.json。文件缺失时清空规则并回到默认模式。 */
void    load_pkg_rules(void);

/* 说明：首个子串命中的模式；无命中返回默认模式。 */
RunMode pkg_rules_resolve(const char *pkg);

/* 说明：v1.0.7：带「是否命中明确规则」的解析。
 * *out 填最终模式（命中规则的模式，或默认模式）；返回 1=命中明确规则，0=走默认。
 * 外部接管（manual_mode.txt）需要据此决定谁优先：应用页明确配过的应用听应用的，
 * 没配过的才听外部接管。 */
int pkg_rules_resolve_ex(const char *pkg, RunMode *out);

RunMode pkg_rules_default(void);

/* 说明：v1.0.8：把外部接管给出的模式落到「当前前台应用」的规则里。
 * mode 传 RunMode（0..3）表示设为该模式，传 MODE_AUTO 表示删除这个应用的单独规则。
 * 返回：1=已写盘并重载；0=无需改动（模式相同 / 等于默认模式且本来就没有规则）；
 *       -1=写盘失败；-2=前台包名不可用（无法归档，由调用方退化为临时模式）。
 * 说明：只有真的需要改动才写盘——第三方每次前台切换都会调一次，不能每次都重写 JSON。 */
int pkg_rules_set_override(const char *pkg, int mode);

#endif /* 说明：头文件结束：CPUPOW_PKGRULES_H */
