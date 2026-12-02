/* 说明：compute/pkgrules.c — 包名规则表【计算层】
 * 
 * 职责：加载 pkg_rules.json，提供「包名 → 运行模式」查询。
 * 
 * 文件格式兼容两种：
 * {"default": "balance", "rules": [{"pkg": "...", "mode": "..."}]}
 * [{"pkg": "...", "mode": "..."}]
 * 
 * 匹配语义：strstr 子串匹配，按文件顺序取首个命中——沿用历史行为。
 * 对外：load_pkg_rules / pkg_rules_resolve / pkg_rules_default。
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "../cpupow.h"
#include "../core/util.h"
#include "../output/log.h"
#include "pkgrules.h"

#define MAX_PKG_RULES 128
typedef struct {
    char    pkg[128];
    RunMode mode;
} PkgRule;

/* 说明：---- 模块私有状态：g_rule_mtx 保护整张规则表 ---- */
static PkgRule         g_pkg_rules[MAX_PKG_RULES];
static int             g_pkg_rule_count = 0;
static atomic_int      g_default_mode   = MODE_POWERSAVE;
static pthread_mutex_t g_rule_mtx       = PTHREAD_MUTEX_INITIALIZER;

void load_pkg_rules(void)
{
    FILE *fp = fopen(PKG_RULE_FILE, "r");
    if (!fp) {
        pthread_mutex_lock(&g_rule_mtx);
        g_pkg_rule_count = 0;
        /* 说明：规则文件缺失或不可读时退回中性默认（均衡），并明确报错，
         * 避免「配置写的是均衡、实际却跑省电」这种沉默降级。 */
        atomic_store(&g_default_mode, MODE_BALANCE);
        pthread_mutex_unlock(&g_rule_mtx);
        LOG_ERROR("应用规则文件不可读（%s），默认模式退回均衡", PKG_RULE_FILE);
        return;
    }

    fseek(fp, 0, SEEK_END);
    long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (len <= 0 || len > 1024 * 1024) {
        fclose(fp);
        return;
    }

    char *json = (char *)malloc(len + 1);
    if (!json) { fclose(fp); return; }
    size_t rb = fread(json, 1, len, fp);
    fclose(fp);
    json[rb] = '\0';

    cJSON *root = cJSON_Parse(json);
    free(json);
    if (!root)
        return;

    cJSON *arr = root;
    /* 说明：兼容新旧格式：支持 {"default": "balance", "rules": [...]} 或纯数组 [...] */
    if (cJSON_IsObject(root)) {
        cJSON *def = cJSON_GetObjectItem(root, "default");
        if (cJSON_IsString(def)) {
            for (int i = 0; i < MODE_COUNT; i++) {
                if (strcmp(mode_names[i], def->valuestring) == 0) {
                    atomic_store(&g_default_mode, (int)i);
                    break;
                }
            }
        }
        arr = cJSON_GetObjectItem(root, "rules");
        if (!cJSON_IsArray(arr))
            arr = NULL;
    }

    pthread_mutex_lock(&g_rule_mtx);
    g_pkg_rule_count = 0;
    /* 说明：移除硬编码重置，避免覆盖用户配置的默认模式 */
    if (arr) {
        cJSON *item;
        cJSON_ArrayForEach(item, arr) {
            if (g_pkg_rule_count >= MAX_PKG_RULES)
                break;

            cJSON *p = cJSON_GetObjectItem(item, "pkg");
            cJSON *m = cJSON_GetObjectItem(item, "mode");
            if (cJSON_IsString(p) && cJSON_IsString(m)) {
                safe_strncpy(g_pkg_rules[g_pkg_rule_count].pkg,
                             p->valuestring,
                             sizeof(g_pkg_rules[0].pkg));
                for (int i = 0; i < MODE_COUNT; i++) {
                    if (strcmp(mode_names[i], m->valuestring) == 0) {
                        g_pkg_rules[g_pkg_rule_count].mode = i;
                        break;
                    }
                }
                g_pkg_rule_count++;
            }
        }
    }
    pthread_mutex_unlock(&g_rule_mtx);
    cJSON_Delete(root);
}


/* 说明：把规则表写回 JSON（原子：临时文件 + rename），并重载内存表。
 * 保持文件结构 {"default":"...","rules":[{"pkg":..,"mode":..}]}，其它字段原样保留。 */
static int pkg_rules_flush(cJSON *root)
{
    char tmp[256];
    snprintf(tmp, sizeof(tmp), "%s.tmp.%d", PKG_RULE_FILE, (int)getpid());
    FILE *fp = fopen(tmp, "w");
    if (!fp) return -1;
    char *txt = cJSON_Print(root);
    if (!txt) { fclose(fp); unlink(tmp); return -1; }
    size_t n = strlen(txt);
    size_t w = fwrite(txt, 1, n, fp);
    free(txt);
    if (fclose(fp) != 0 || w != n) { unlink(tmp); return -1; }
    chmod(tmp, 0644);
    if (rename(tmp, PKG_RULE_FILE) != 0) { unlink(tmp); return -1; }
    load_pkg_rules();
    return 1;
}

int pkg_rules_set_override(const char *pkg, int mode)
{
    if (!pkg || !pkg[0] || strcmp(pkg, "unknown") == 0) return -2;
    if (mode != MODE_AUTO && (mode < 0 || mode >= MODE_COUNT)) return -1;

    RunMode def = (RunMode)atomic_load(&g_default_mode);
    int want_remove = (mode == MODE_AUTO) || (mode == (int)def);
    const char *want_name = want_remove ? NULL : mode_names[mode];

    /* 说明：v1.0.9 快路径——先看内存表（文件变更时经 inotify 重载，与磁盘一致）。
     * 第三方每次前台切换都会调一次入口，绝大多数是「同一个应用同一个模式」，
     * 这种情况连文件都不用打开：省掉一次 open+read+cJSON_Parse。
     * auto（删除）不走快路径——内存若比磁盘旧，跳过会漏删。
     */
    if (!want_remove) {
        int same = 0, present = 0;
        pthread_mutex_lock(&g_rule_mtx);
        for (int i = 0; i < g_pkg_rule_count; i++) {
            if (strcmp(g_pkg_rules[i].pkg, pkg) == 0) {
                present = 1;
                same = ((int)g_pkg_rules[i].mode == mode);
                break;
            }
        }
        pthread_mutex_unlock(&g_rule_mtx);
        if (present && same) return 0;          /* 同应用同模式：无需改动 */
    } else {
        int present = 0;
        pthread_mutex_lock(&g_rule_mtx);
        for (int i = 0; i < g_pkg_rule_count; i++)
            if (strcmp(g_pkg_rules[i].pkg, pkg) == 0) { present = 1; break; }
        pthread_mutex_unlock(&g_rule_mtx);
        if (!present) return 0;                 /* 本来就没有规则：无需改动 */
    }

    /* 说明：先读盘（文件是唯一真相，界面可能刚改过），再决定要不要动。 */
    FILE *fp = fopen(PKG_RULE_FILE, "r");
    cJSON *root = NULL;
    if (fp) {
        fseek(fp, 0, SEEK_END);
        long len = ftell(fp);
        fseek(fp, 0, SEEK_SET);
        if (len > 0 && len < 1024 * 1024) {
            char *json = (char *)malloc((size_t)len + 1);
            if (json) {
                size_t rb = fread(json, 1, (size_t)len, fp);
                json[rb] = '\0';
                root = cJSON_Parse(json);
                free(json);
            }
        }
        fclose(fp);
    }
    if (!root) {
        root = cJSON_CreateObject();
        if (!root) return -1;
        cJSON_AddStringToObject(root, "default", mode_names[def]);
        cJSON_AddArrayToObject(root, "rules");
    }
    cJSON *arr = cJSON_GetObjectItem(root, "rules");
    if (!cJSON_IsArray(arr)) {
        cJSON_DeleteItemFromObject(root, "rules");
        arr = cJSON_AddArrayToObject(root, "rules");
        if (!arr) { cJSON_Delete(root); return -1; }
    }

    /* 说明：只认「完全同名」的那条。子串规则（如 com.tencent）是用户的粗粒度配置，不擅自改。
     * 一律用 cJSON 的按位接口改数组，避免手改链表指针把 array->child 改空后崩掉。 */
    int hit_idx = -1, idx = 0;
    cJSON *item;
    cJSON_ArrayForEach(item, arr) {
        cJSON *p = cJSON_GetObjectItem(item, "pkg");
        if (cJSON_IsString(p) && strcmp(p->valuestring, pkg) == 0) { hit_idx = idx; break; }
        idx++;
    }

    int changed = 0;
    if (hit_idx >= 0) {
        cJSON *hit = cJSON_GetArrayItem(arr, hit_idx);
        cJSON *m = cJSON_GetObjectItem(hit, "mode");
        int same = cJSON_IsString(m) && want_name && strcmp(m->valuestring, want_name) == 0;
        if (want_remove) {
            /* 说明：外部说要「默认/auto」→ 删掉这条，让应用回到默认与自动判定。 */
            cJSON_DeleteItemFromArray(arr, hit_idx);
            changed = 1;
        } else if (!same) {
            cJSON *nw = cJSON_CreateObject();
            if (!nw) { cJSON_Delete(root); return -1; }
            cJSON_AddStringToObject(nw, "pkg", pkg);
            cJSON_AddStringToObject(nw, "mode", want_name);
            cJSON_ReplaceItemInArray(arr, hit_idx, nw);
            changed = 2;   /* 说明：覆盖了已有规则——上层用这个区分「新增」与「改写」。 */
        }
    } else if (!want_remove) {
        /* 说明：没有同名规则 → 插到最前面。规则按顺序先命中先用，
         * 放最前才能压过用户写的粗粒度子串规则（否则新规则永远轮不到）。 */
        cJSON *nw = cJSON_CreateObject();
        if (!nw) { cJSON_Delete(root); return -1; }
        cJSON_AddStringToObject(nw, "pkg", pkg);
        cJSON_AddStringToObject(nw, "mode", want_name);
        cJSON_InsertItemInArray(arr, 0, nw);
        changed = 1;
    }

    if (!changed) { cJSON_Delete(root); return 0; }   /* 说明：同模式/等默认且无规则：不写盘 */
    int rc = pkg_rules_flush(root);
    cJSON_Delete(root);
    if (rc < 0) return rc;
    /* 说明：v1.0.9：写盘才记日志（日志级别由上层决定，这里只留一行 D 级便于排查）。 */
    LOGD(MOD_CORE, "规则写入 pkg=%s mode=%s %s", pkg, want_name ? want_name : "默认",
         changed == 2 ? "(覆盖)" : "(新增)");
    return changed;   /* 1=新增 2=覆盖 */
}

/* 说明：按包名匹配规则表；无命中返回默认模式。线程安全。 */
/* 说明：v1.0.7：解析并告知是否命中明确规则（子串匹配，先命中先返回）。 */
int pkg_rules_resolve_ex(const char *pkg, RunMode *out)
{
    RunMode def = (RunMode)atomic_load(&g_default_mode);
    if (out) *out = def;
    if (!pkg || !pkg[0]) return 0;

    pthread_mutex_lock(&g_rule_mtx);
    for (int i = 0; i < g_pkg_rule_count; i++) {
        if (strstr(pkg, g_pkg_rules[i].pkg) != NULL) {
            RunMode m = g_pkg_rules[i].mode;
            pthread_mutex_unlock(&g_rule_mtx);
            if (out) *out = m;
            return 1;
        }
    }
    pthread_mutex_unlock(&g_rule_mtx);
    return 0;
}

RunMode pkg_rules_resolve(const char *pkg)
{
    RunMode result = (RunMode)atomic_load(&g_default_mode);
    if (!pkg)
        return result;

    pthread_mutex_lock(&g_rule_mtx);
    for (int i = 0; i < g_pkg_rule_count; i++) {
        if (strstr(pkg, g_pkg_rules[i].pkg)) {
            result = g_pkg_rules[i].mode;
            break;
        }
    }
    pthread_mutex_unlock(&g_rule_mtx);
    return result;
}

/* 说明：无规则命中时使用的模式。 */
RunMode pkg_rules_default(void)
{
    return (RunMode)atomic_load(&g_default_mode);
}
