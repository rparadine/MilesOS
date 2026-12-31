/*
 * File: cpu_features.c
 * Description: Tests CPU detection with made-up CPUs, including old ones and ones that lack
 * features.
 *
 * Future features:
 *   - Check that a CPU that lacks a required feature is refused
 */

#include "test.h"

#include "../../kernel/include/cpu.h"
#include "../../kernel/include/cpu_features.h"

#include <string.h>

void k_cpu_features_init(void);
bool k_cpu_has(enum cpu_feature feature);
void k_cpu_features_log(void);
void k_log_show_debug(void);

// What the made-up CPU answers.
static uint32_t last_basic, last_extended;
static struct cpu_id basic[8], extended[9];

void k_cpu_id(uint32_t leaf, uint32_t subleaf, struct cpu_id *result)
{
    bool is_extended = leaf >= 0x80000000;
    uint32_t index = leaf & 0x7FFFFFFF;
    uint32_t last = is_extended ? last_extended & 0x7FFFFFFF : last_basic;

    CHECK(subleaf == 0);
    if (index > last || index > (is_extended ? 8 : 7)) {
        // Real Intel CPUs answer questions they do not know with something misleading.
        memset(result, 0xFF, sizeof(*result));
        return;
    }
    *result = is_extended ? extended[index] : basic[index];
    if (index == 0) {
        result->eax = is_extended ? last_extended : last_basic;
    }
}

static void reset(uint32_t new_last_basic, uint32_t new_last_extended)
{
    last_basic = new_last_basic;
    last_extended = new_last_extended;
    memset(basic, 0, sizeof(basic));
    memset(extended, 0, sizeof(extended));
}

static size_t count_features(void)
{
    size_t count = 0;

    k_cpu_features_init();
    for (int i = 0; i < CPU_FEATURE_COUNT; i++) {
        count += k_cpu_has((enum cpu_feature)i);
    }
    return count;
}

// Whether this one bit turns on this one feature, and nothing else.
static bool only(uint32_t *answer, int bit, enum cpu_feature feature)
{
    *answer = 1U << bit;
    bool result = count_features() == 1 && k_cpu_has(feature);
    *answer = 0;
    return result;
}

void test_cpu_features(void)
{
    // Checked against the Intel SDM, not copied from the kernel's table.
    reset(7, 0x80000008);
    CHECK(count_features() == 0);
    CHECK(only(&basic[1].edx, 4, CPU_TSC));
    CHECK(only(&basic[1].edx, 9, CPU_APIC));
    CHECK(only(&basic[1].edx, 13, CPU_PGE));
    CHECK(only(&basic[1].edx, 16, CPU_PAT));
    CHECK(only(&basic[1].edx, 24, CPU_FXSR));
    CHECK(only(&basic[1].edx, 25, CPU_SSE));
    CHECK(only(&basic[1].edx, 26, CPU_SSE2));
    CHECK(only(&basic[1].ecx, 17, CPU_PCID));
    CHECK(only(&basic[1].ecx, 21, CPU_X2APIC));
    CHECK(only(&basic[1].ecx, 24, CPU_TSC_DEADLINE));
    CHECK(only(&basic[1].ecx, 25, CPU_AES));
    CHECK(only(&basic[1].ecx, 26, CPU_XSAVE));
    CHECK(only(&basic[1].ecx, 28, CPU_AVX));
    CHECK(only(&basic[1].ecx, 30, CPU_RDRAND));
    CHECK(only(&basic[1].ecx, 31, CPU_HYPERVISOR));
    CHECK(only(&basic[6].eax, 2, CPU_ARAT));
    CHECK(only(&basic[7].ebx, 0, CPU_FSGSBASE));
    CHECK(only(&basic[7].ebx, 5, CPU_AVX2));
    CHECK(only(&basic[7].ebx, 7, CPU_SMEP));
    CHECK(only(&basic[7].ebx, 18, CPU_RDSEED));
    CHECK(only(&basic[7].ebx, 20, CPU_SMAP));
    CHECK(only(&basic[7].ecx, 2, CPU_UMIP));
    CHECK(only(&extended[1].edx, 11, CPU_SYSCALL));
    CHECK(only(&extended[1].edx, 20, CPU_NX));
    CHECK(only(&extended[1].edx, 26, CPU_1GB_PAGE));
    CHECK(only(&extended[7].edx, 8, CPU_INVARIANT_TSC));

    // An old CPU does not know the later questions. Its answers to them must be ignored.
    reset(1, 0x80000000);
    CHECK(count_features() == 0);
    k_log_show_debug();
    clear_printed();
    k_cpu_features_log();
    CHECK(strncmp(printed, "[info]  CPU: unknown\n[debug] CPU lacks: nx pge", 46) == 0);
    CHECK(!strstr(printed, "CPU has"));

    // A name in three parts of 16 bytes, with spaces in front and no zero at the end.
    reset(7, 0x80000008);
    memcpy(&extended[2], "   Made-up CPU with a name that is 48 bytes long", 48);
    basic[1].edx = 1 << 9;
    k_cpu_features_init();
    clear_printed();
    k_cpu_features_log();
    CHECK(strncmp(printed,
                  "[info]  CPU: Made-up CPU with a name that is 48 bytes long\n"
                  "[debug] CPU has: apic\n"
                  "[debug] CPU lacks: nx pge",
                  106) == 0);

    // Every feature appears once, and no line is too wide for the screen.
    size_t words = 0;

    for (char *line = strtok(printed, "\n"); line; line = strtok(NULL, "\n")) {
        CHECK(strlen(line) <= 80);
        if (strstr(line, "CPU has:") || strstr(line, "CPU lacks:")) {
            for (char *c = strchr(line, ':'); *c; c++) {
                words += *c == ' ';
            }
        }
    }
    CHECK(words == CPU_FEATURE_COUNT);
    clear_printed();
}
