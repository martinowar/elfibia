#include "elfdecoders.h"

#include <elf.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

static int addr_width(Elf *sElf)
{
    return gelf_getclass(sElf) == ELFCLASS32 ? 8 : 16;
}

// Names come from the file, so a damaged one must not stop the application
static const char * string_at(Elf *sElf, size_t strtab_idx, size_t offset)
{
    const char *str = elf_strptr(sElf, strtab_idx, offset);
    return (str != NULL) ? str : "<corrupt>";
}

static const char * section_name(Elf *sElf, size_t sect_idx)
{
    size_t strtab_idx;
    GElf_Shdr header;
    Elf_Scn *sect = elf_getscn(sElf, sect_idx);

    if ((sect == NULL) || (gelf_getshdr(sect, &header) == NULL) || (elf_getshdrstrndx(sElf, &strtab_idx) != 0))
    {
        return "<corrupt>";
    }

    return string_at(sElf, strtab_idx, header.sh_name);
}

// Section symbols have no name of their own, so the section name is used
static const char * symbol_name(Elf *sElf, const GElf_Shdr *symtab_header, const GElf_Sym *sym)
{
    if ((GELF_ST_TYPE(sym->st_info) == STT_SECTION) && (sym->st_shndx < SHN_LORESERVE))
    {
        return section_name(sElf, sym->st_shndx);
    }

    return string_at(sElf, symtab_header->sh_link, sym->st_name);
}

static const char * symbol_type(const int type)
{
    switch (type)
    {
        case STT_NOTYPE: return "NOTYPE";
        case STT_OBJECT: return "OBJECT";
        case STT_FUNC: return "FUNC";
        case STT_SECTION: return "SECTION";
        case STT_FILE: return "FILE";
        case STT_COMMON: return "COMMON";
        case STT_TLS: return "TLS";
        case STT_GNU_IFUNC: return "IFUNC";
        default: return "<unkn>";
    }
}

static const char * symbol_bind(const int bind)
{
    switch (bind)
    {
        case STB_LOCAL: return "LOCAL";
        case STB_GLOBAL: return "GLOBAL";
        case STB_WEAK: return "WEAK";
        case STB_GNU_UNIQUE: return "UNIQUE";
        default: return "<unkn>";
    }
}

static const char * symbol_visibility(const int visibility)
{
    switch (visibility)
    {
        case STV_DEFAULT: return "DEFAULT";
        case STV_INTERNAL: return "INTERNAL";
        case STV_HIDDEN: return "HIDDEN";
        case STV_PROTECTED: return "PROTECTED";
        default: return "<unkn>";
    }
}

void decode_symtab(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out)
{
    const int width = addr_width(sElf);
    GElf_Sym sym;

    fprintf(out, "%6s %-*s %6s %-7s %-6s %-9s %5s %s\n",
            "Num", width, "Value", "Size", "Type", "Bind", "Vis", "Ndx", "Name");

    // gelf_getsym() fails after the last symbol
    for (int idx = 0; gelf_getsym(elf_data, idx, &sym) != NULL; idx++)
    {
        char ndx[16];
        switch (sym.st_shndx)
        {
            case SHN_UNDEF: strcpy(ndx, "UND"); break;
            case SHN_ABS: strcpy(ndx, "ABS"); break;
            case SHN_COMMON: strcpy(ndx, "COM"); break;
            case SHN_XINDEX: strcpy(ndx, "XIDX"); break;
            default: snprintf(ndx, sizeof(ndx), "%u", (unsigned)sym.st_shndx); break;
        }

        fprintf(out, "%6d %0*" PRIx64 " %6" PRIu64 " %-7s %-6s %-9s %5s %s\n",
                idx, width, (uint64_t)sym.st_value, (uint64_t)sym.st_size,
                symbol_type(GELF_ST_TYPE(sym.st_info)), symbol_bind(GELF_ST_BIND(sym.st_info)),
                symbol_visibility(GELF_ST_VISIBILITY(sym.st_other)), ndx,
                symbol_name(sElf, sect_header, &sym));
    }
}
