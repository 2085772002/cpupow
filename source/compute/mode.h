/* 说明：compute/mode.h — 运行模式判定接口【计算层】 */
#ifndef CPUPOW_MODE_H
#define CPUPOW_MODE_H

#include <stddef.h>
#include "../cpupow.h"

/* 说明：探测前台并匹配规则，返回应使用的模式，同时把包名写入 out_pkg。
 * 探测失败：out_pkg="unknown"，返回默认模式。
 */
RunMode determine_mode(char *out_pkg, size_t len);

/* 说明：v1.0.7：统一的模式解析优先级（外部接管与应用规则的联合关系）。
 *   ① 前台应用在应用页里配了明确模式 → 用应用规则（外部接管让位）
 *   ② 没配（默认）且外部接管在生效 → 用接管模式
 *   ③ 都没有 → 配置里的默认模式
 * 返回最终模式；*src 可空，填 "rule" / "manual" / "default" 便于日志追溯。 */
RunMode determine_mode_ex(char *out_pkg, size_t len, int manual_active, RunMode manual_mode,
                          const char **src);

/* 说明：纯函数版（不做 IO）：给定包名直接算优先级，便于单测与复用。 */
RunMode resolve_mode_for(const char *pkg, int manual_active, RunMode manual_mode, const char **src);

#endif /* 说明：头文件结束：CPUPOW_MODE_H */
