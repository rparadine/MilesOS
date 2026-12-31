/*
 * File: cpu_features.c
 * Description: Asks the CPU about itself with the CPUID instruction.
 *
 * CPUID answers one numbered question at a time, called a leaf. Each answer fills
 * four registers, where a single bit usually stands for one feature.
 *
 * Future features:
 *   - Tell fast and efficient cores apart
 */

#include "cpu_features.h"
#include "cpu.h"
#include "log.h"
#include "string.h"

#include <stddef.h>
#include <stdint.h>

#define LEAF_FEATURES          0x1
#define LEAF_POWER             0x6
#define LEAF_MORE_FEATURES     0x7
#define LEAF_EXTENDED          0x80000000
#define LEAF_EXTENDED_FEATURES 0x80000001
#define LEAF_NAME              0x80000002 // And the two after it.
#define LEAF_EXTENDED_POWER    0x80000007

#define NAME_LEAVES 3
#define NAME_SIZE   (NAME_LEAVES * sizeof(struct cpu_id))
#define LINE_WIDTH  62 // With "[debug] CPU lacks:" in front, this fills a screen of 80 columns.

enum answer { EAX, EBX, ECX, EDX };

struct feature {
    const char *name;
    uint32_t leaf;
    enum answer answer;
    uint32_t bit;
};

// See the Intel SDM Volume 2A, "CPUID". The names are the ones Linux uses.
static const struct feature features[CPU_FEATURE_COUNT] = {
    [CPU_NX] = {"nx", LEAF_EXTENDED_FEATURES, EDX, 20},
    [CPU_PGE] = {"pge", LEAF_FEATURES, EDX, 13},
    [CPU_PAT] = {"pat", LEAF_FEATURES, EDX, 16},
    [CPU_PCID] = {"pcid", LEAF_FEATURES, ECX, 17},
    [CPU_1GB_PAGE] = {"pdpe1gb", LEAF_EXTENDED_FEATURES, EDX, 26},

    [CPU_SMEP] = {"smep", LEAF_MORE_FEATURES, EBX, 7},
    [CPU_SMAP] = {"smap", LEAF_MORE_FEATURES, EBX, 20},
    [CPU_UMIP] = {"umip", LEAF_MORE_FEATURES, ECX, 2},

    [CPU_APIC] = {"apic", LEAF_FEATURES, EDX, 9},
    [CPU_X2APIC] = {"x2apic", LEAF_FEATURES, ECX, 21},
    [CPU_ARAT] = {"arat", LEAF_POWER, EAX, 2},
    [CPU_TSC] = {"tsc", LEAF_FEATURES, EDX, 4},
    [CPU_TSC_DEADLINE] = {"tsc_deadline_timer", LEAF_FEATURES, ECX, 24},
    [CPU_INVARIANT_TSC] = {"nonstop_tsc", LEAF_EXTENDED_POWER, EDX, 8},

    [CPU_SYSCALL] = {"syscall", LEAF_EXTENDED_FEATURES, EDX, 11},
    [CPU_FSGSBASE] = {"fsgsbase", LEAF_MORE_FEATURES, EBX, 0},
    [CPU_FXSR] = {"fxsr", LEAF_FEATURES, EDX, 24},
    [CPU_XSAVE] = {"xsave", LEAF_FEATURES, ECX, 26},
    [CPU_SSE] = {"sse", LEAF_FEATURES, EDX, 25},
    [CPU_SSE2] = {"sse2", LEAF_FEATURES, EDX, 26},
    [CPU_AVX] = {"avx", LEAF_FEATURES, ECX, 28},
    [CPU_AVX2] = {"avx2", LEAF_MORE_FEATURES, EBX, 5},

    [CPU_RDRAND] = {"rdrand", LEAF_FEATURES, ECX, 30},
    [CPU_RDSEED] = {"rdseed", LEAF_MORE_FEATURES, EBX, 18},
    [CPU_AES] = {"aes", LEAF_FEATURES, ECX, 25},

    [CPU_HYPERVISOR] = {"hypervisor", LEAF_FEATURES, ECX, 31},
};

/*
 * What MilesOS cannot do without. Every 64-bit CPU should have these, although NX
 * can be turned off. Anything newer needs a fallback instead of a place here.
 */
static const enum cpu_feature required[] = {
    CPU_NX, CPU_PGE, CPU_PAT, CPU_APIC, CPU_TSC, CPU_SYSCALL, CPU_FXSR, CPU_SSE, CPU_SSE2,
};

static bool present[CPU_FEATURE_COUNT];
static char name[NAME_SIZE + 1];

// All zeros if the CPU does not know the question. Intel CPUs would answer another one instead.
static struct cpu_id ask(uint32_t leaf)
{
    struct cpu_id answer = {0};
    struct cpu_id range;

    // The first leaf of each group says which one is the last.
    cpu_id(leaf & LEAF_EXTENDED, 0, &range);
    if (leaf <= range.eax) {
        cpu_id(leaf, 0, &answer);
    }
    return answer;
}

static bool detect(const struct feature *feature)
{
    struct cpu_id id = ask(feature->leaf);
    const uint32_t answers[] = {[EAX] = id.eax, [EBX] = id.ebx, [ECX] = id.ecx, [EDX] = id.edx};

    return (answers[feature->answer] >> feature->bit) & 1;
}

void cpu_features_init(void)
{
    for (size_t i = 0; i < CPU_FEATURE_COUNT; i++) {
        present[i] = detect(&features[i]);
    }
    for (uint32_t i = 0; i < NAME_LEAVES; i++) {
        struct cpu_id part = ask(LEAF_NAME + i);

        memcpy(name + i * sizeof(part), &part, sizeof(part));
    }
}

bool cpu_has(enum cpu_feature feature)
{
    return present[feature];
}

static void log_features(const char *title, bool wanted)
{
    char line[LINE_WIDTH + 1] = "";
    size_t length = 0;

    for (size_t i = 0; i < CPU_FEATURE_COUNT; i++) {
        size_t needed = strlen(features[i].name) + 1;

        if (present[i] != wanted) {
            continue;
        }
        if (length + needed > LINE_WIDTH) {
            kprintf(LOG_DEBUG, "%s%s", title, line);
            length = 0;
        }
        line[length] = ' ';
        strlcpy(line + length + 1, features[i].name, sizeof(line) - length - 1);
        length += needed;
    }
    if (length > 0) {
        kprintf(LOG_DEBUG, "%s%s", title, line);
    }
}

void cpu_features_log(void)
{
    const char *start = name;

    // Some CPUs put spaces in front.
    while (*start == ' ') {
        start++;
    }
    kprintf(LOG_INFO, "CPU: %s", *start ? start : "unknown");
    log_features("CPU has:", true);
    log_features("CPU lacks:", false);
}

bool cpu_features_check(void)
{
    bool complete = true;

    for (size_t i = 0; i < sizeof(required) / sizeof(required[0]); i++) {
        if (!cpu_has(required[i])) {
            kprintf(LOG_ERROR, "this CPU lacks %s, which MilesOS needs",
                    features[required[i]].name);
            complete = false;
        }
    }
    if (!cpu_has(CPU_NX)) {
        kprintf(LOG_ERROR, "nx may only be turned off: look for \"Execute Disable\", \"NX\" or");
        kprintf(LOG_ERROR, "\"No-Execute\" in the firmware settings of this PC");
    }
    return complete;
}
