/*
 * File: symbols.c
 * Description: Lists the functions in the kernel file as C code, so that the kernel can name them.
 * Usage: symbols kernel.elf >symbols.c
 *        symbols >symbols.c           (an empty list, for the first time the kernel is linked)
 *
 * Future features:
 *   - Include source file names and line numbers
 */

#include <elf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct function {
    unsigned long long address;
    const char *name;
    int preferred; // If two names share an address, the one with the higher number is used.
};

static void fail(const char *problem)
{
    fprintf(stderr, "symbols: %s\n", problem);
    exit(1);
}

static unsigned char *read_file(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    unsigned char *data = NULL;
    size_t space = 0;
    size_t count;

    if (!file) {
        fail("cannot open the kernel file");
    }
    *size = 0;
    do {
        if (*size == space) {
            space = space ? space * 2 : 1 << 20;
            data = realloc(data, space);
            if (!data) {
                fail("out of memory");
            }
        }
        count = fread(data + *size, 1, space - *size, file);
        *size += count;
    } while (count > 0);
    if (ferror(file)) {
        fail("cannot read the kernel file");
    }
    fclose(file);
    return data;
}

static int by_address(const void *left, const void *right)
{
    const struct function *a = left;
    const struct function *b = right;

    if (a->address != b->address) {
        return a->address < b->address ? -1 : 1;
    }
    if (a->preferred != b->preferred) {
        return a->preferred > b->preferred ? -1 : 1;
    }
    return strcmp(a->name, b->name);
}

static void print_functions(const char *path)
{
    size_t size;
    unsigned char *file = read_file(path, &size);
    const Elf64_Ehdr *header = (const Elf64_Ehdr *)file;

    if (size < sizeof(*header) || memcmp(header->e_ident, ELFMAG, SELFMAG) != 0 ||
        header->e_ident[EI_CLASS] != ELFCLASS64) {
        fail("not a 64-bit ELF file");
    }

    const Elf64_Shdr *sections = (const Elf64_Shdr *)(file + header->e_shoff);
    const Elf64_Shdr *table = NULL;

    if (header->e_shoff + header->e_shnum * sizeof(*sections) > size) {
        fail("the file is incomplete");
    }
    for (size_t i = 0; i < header->e_shnum; i++) {
        if (sections[i].sh_type == SHT_SYMTAB) {
            table = &sections[i];
        }
    }
    if (!table) {
        fail("the file has no symbols");
    }

    const Elf64_Sym *symbols = (const Elf64_Sym *)(file + table->sh_offset);
    const char *names = (const char *)file + sections[table->sh_link].sh_offset;
    size_t symbol_count = table->sh_size / sizeof(*symbols);
    struct function *functions = malloc((symbol_count + 1) * sizeof(*functions));
    unsigned long long end = 0;
    size_t count = 0;

    if (!functions) {
        fail("out of memory");
    }
    for (size_t i = 0; i < symbol_count; i++) {
        const Elf64_Sym *symbol = &symbols[i];
        const char *name = names + symbol->st_name;
        int type = ELF64_ST_TYPE(symbol->st_info);

        if (symbol->st_shndx == SHN_UNDEF || symbol->st_shndx >= header->e_shnum) {
            continue;
        }

        const Elf64_Shdr *section = &sections[symbol->st_shndx];

        if (!(section->sh_flags & SHF_EXECINSTR)) {
            continue;
        }
        // Assembly labels have no type. Those with a dot are places inside a function.
        if (type != STT_FUNC && (type != STT_NOTYPE || !*name || strchr(name, '.'))) {
            continue;
        }
        if (section->sh_addr + section->sh_size > end) {
            end = section->sh_addr + section->sh_size;
        }
        functions[count].address = symbol->st_value;
        functions[count].name = name;
        functions[count].preferred = type == STT_FUNC;
        count++;
    }
    if (count == 0) {
        fail("the file has no functions");
    }
    qsort(functions, count, sizeof(*functions), by_address);

    for (size_t i = 0; i < count; i++) {
        if (i == 0 || functions[i].address != functions[i - 1].address) {
            printf("    {0x%llX, \"%s\"},\n", functions[i].address, functions[i].name);
        }
    }
    printf("    {0x%llX, 0},\n", end);
    free(functions);
    free(file);
}

int main(int argc, char **argv)
{
    if (argc > 2) {
        fail("expected one kernel file, or nothing");
    }
    printf("// Made by tools/symbols.c. Do not edit.\n"
           "#include \"symbols.h\"\n\n"
           "const struct symbol symbol_table[] = {\n");
    if (argc == 2) {
        print_functions(argv[1]);
    } else {
        printf("    {0, 0},\n");
    }
    printf("};\n");
    if (fflush(stdout) != 0 || ferror(stdout)) {
        fail("cannot write the list");
    }
    return 0;
}
