#include "elfdecoders.h"

#include <elf.h>
#include <inttypes.h>
#include <stdbool.h>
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

// Get the header and the data of a section
static Elf_Data * section_data(Elf *sElf, size_t sect_idx, GElf_Shdr *header)
{
    Elf_Scn *sect = elf_getscn(sElf, sect_idx);

    if ((sect == NULL) || (gelf_getshdr(sect, header) == NULL))
    {
        return NULL;
    }

    return elf_getdata(sect, NULL);
}

#define CASE_NAME(type) case type: return #type

static const char * x86_64_reloc_type(const unsigned type)
{
    switch (type)
    {
        CASE_NAME(R_X86_64_NONE);
        CASE_NAME(R_X86_64_64);
        CASE_NAME(R_X86_64_PC32);
        CASE_NAME(R_X86_64_GOT32);
        CASE_NAME(R_X86_64_PLT32);
        CASE_NAME(R_X86_64_COPY);
        CASE_NAME(R_X86_64_GLOB_DAT);
        CASE_NAME(R_X86_64_JUMP_SLOT);
        CASE_NAME(R_X86_64_RELATIVE);
        CASE_NAME(R_X86_64_GOTPCREL);
        CASE_NAME(R_X86_64_32);
        CASE_NAME(R_X86_64_32S);
        CASE_NAME(R_X86_64_DTPMOD64);
        CASE_NAME(R_X86_64_DTPOFF64);
        CASE_NAME(R_X86_64_TPOFF64);
        CASE_NAME(R_X86_64_TLSGD);
        CASE_NAME(R_X86_64_TLSLD);
        CASE_NAME(R_X86_64_DTPOFF32);
        CASE_NAME(R_X86_64_GOTTPOFF);
        CASE_NAME(R_X86_64_TPOFF32);
        CASE_NAME(R_X86_64_PC64);
        CASE_NAME(R_X86_64_IRELATIVE);
        CASE_NAME(R_X86_64_GOTPCRELX);
        CASE_NAME(R_X86_64_REX_GOTPCRELX);
        default: return NULL;
    }
}

static const char * i386_reloc_type(const unsigned type)
{
    switch (type)
    {
        CASE_NAME(R_386_NONE);
        CASE_NAME(R_386_32);
        CASE_NAME(R_386_PC32);
        CASE_NAME(R_386_GOT32);
        CASE_NAME(R_386_PLT32);
        CASE_NAME(R_386_COPY);
        CASE_NAME(R_386_GLOB_DAT);
        CASE_NAME(R_386_JMP_SLOT);
        CASE_NAME(R_386_RELATIVE);
        CASE_NAME(R_386_GOTOFF);
        CASE_NAME(R_386_GOTPC);
        CASE_NAME(R_386_TLS_TPOFF);
        CASE_NAME(R_386_TLS_DTPMOD32);
        CASE_NAME(R_386_TLS_DTPOFF32);
        CASE_NAME(R_386_IRELATIVE);
        CASE_NAME(R_386_GOT32X);
        default: return NULL;
    }
}

static const char * aarch64_reloc_type(const unsigned type)
{
    switch (type)
    {
        CASE_NAME(R_AARCH64_NONE);
        CASE_NAME(R_AARCH64_ABS64);
        CASE_NAME(R_AARCH64_ABS32);
        CASE_NAME(R_AARCH64_COPY);
        CASE_NAME(R_AARCH64_GLOB_DAT);
        CASE_NAME(R_AARCH64_JUMP_SLOT);
        CASE_NAME(R_AARCH64_RELATIVE);
        CASE_NAME(R_AARCH64_TLS_DTPMOD);
        CASE_NAME(R_AARCH64_TLS_DTPREL);
        CASE_NAME(R_AARCH64_TLS_TPREL);
        CASE_NAME(R_AARCH64_TLSDESC);
        CASE_NAME(R_AARCH64_IRELATIVE);
        CASE_NAME(R_AARCH64_CALL26);
        CASE_NAME(R_AARCH64_JUMP26);
        CASE_NAME(R_AARCH64_ADR_PREL_PG_HI21);
        CASE_NAME(R_AARCH64_ADD_ABS_LO12_NC);
        default: return NULL;
    }
}

static const char * arm_reloc_type(const unsigned type)
{
    switch (type)
    {
        CASE_NAME(R_ARM_NONE);
        CASE_NAME(R_ARM_ABS32);
        CASE_NAME(R_ARM_REL32);
        CASE_NAME(R_ARM_COPY);
        CASE_NAME(R_ARM_GLOB_DAT);
        CASE_NAME(R_ARM_JUMP_SLOT);
        CASE_NAME(R_ARM_RELATIVE);
        CASE_NAME(R_ARM_CALL);
        CASE_NAME(R_ARM_JUMP24);
        CASE_NAME(R_ARM_TLS_DTPMOD32);
        CASE_NAME(R_ARM_TLS_DTPOFF32);
        CASE_NAME(R_ARM_TLS_TPOFF32);
        CASE_NAME(R_ARM_IRELATIVE);
        default: return NULL;
    }
}

static const char * riscv_reloc_type(const unsigned type)
{
    switch (type)
    {
        CASE_NAME(R_RISCV_NONE);
        CASE_NAME(R_RISCV_32);
        CASE_NAME(R_RISCV_64);
        CASE_NAME(R_RISCV_RELATIVE);
        CASE_NAME(R_RISCV_COPY);
        CASE_NAME(R_RISCV_JUMP_SLOT);
        CASE_NAME(R_RISCV_TLS_DTPMOD64);
        CASE_NAME(R_RISCV_TLS_DTPREL64);
        CASE_NAME(R_RISCV_TLS_TPREL64);
        CASE_NAME(R_RISCV_IRELATIVE);
        CASE_NAME(R_RISCV_CALL_PLT);
        default: return NULL;
    }
}

// NULL is returned for the types and the machines which are not listed
static const char * reloc_type_name(const unsigned machine, const unsigned type)
{
    switch (machine)
    {
        case EM_X86_64: return x86_64_reloc_type(type);
        case EM_386: return i386_reloc_type(type);
        case EM_AARCH64: return aarch64_reloc_type(type);
        case EM_ARM: return arm_reloc_type(type);
        case EM_RISCV: return riscv_reloc_type(type);
        default: return NULL;
    }
}

// REL entries are returned as RELA entries with a zero addend
static bool get_reloc(const GElf_Shdr *sect_header, Elf_Data *elf_data, const int idx, GElf_Rela *rela)
{
    if (sect_header->sh_type == SHT_RELA)
    {
        return gelf_getrela(elf_data, idx, rela) != NULL;
    }

    GElf_Rel rel;
    if (gelf_getrel(elf_data, idx, &rel) == NULL)
    {
        return false;
    }

    *rela = (GElf_Rela) { .r_offset = rel.r_offset, .r_info = rel.r_info, .r_addend = 0 };
    return true;
}

static void print_reloc_type(Elf *sElf, const GElf_Rela *rela, FILE * out)
{
    GElf_Ehdr elf_hdr;
    const unsigned type = GELF_R_TYPE(rela->r_info);
    const char *name = (gelf_getehdr(sElf, &elf_hdr) != NULL) ? reloc_type_name(elf_hdr.e_machine, type) : NULL;

    if (name != NULL)
    {
        fprintf(out, "%-24s", name);
    }
    else
    {
        fprintf(out, "type %-19u", type);
    }
}

// Print the symbol of the relocation and the addend
static void print_reloc_target(Elf *sElf, const GElf_Shdr *sect_header, const GElf_Rela *rela, FILE * out)
{
    const int sym_idx = GELF_R_SYM(rela->r_info);
    const char *name = "";

    if (sym_idx != 0)
    {
        GElf_Shdr symtab_header;
        GElf_Sym sym;
        Elf_Data *symtab = section_data(sElf, sect_header->sh_link, &symtab_header);

        name = ((symtab != NULL) && (gelf_getsym(symtab, sym_idx, &sym) != NULL))
                   ? symbol_name(sElf, &symtab_header, &sym)
                   : "<corrupt>";
    }

    fputs(name, out);

    if (sect_header->sh_type == SHT_RELA)
    {
        const int64_t addend = rela->r_addend;
        const uint64_t absolute = (addend < 0) ? -(uint64_t)addend : (uint64_t)addend;
        const char *sign = (addend < 0) ? "-" : "+";

        fprintf(out, "%s%s 0x%" PRIx64, (sym_idx != 0) ? " " : "", sign, absolute);
    }
}

void decode_reloc(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out)
{
    const int width = addr_width(sElf);
    GElf_Rela rela;

    fprintf(out, "%-*s %-24s %s\n", width, "Offset", "Type",
            sect_header->sh_type == SHT_RELA ? "Symbol + Addend" : "Symbol");

    for (int idx = 0; get_reloc(sect_header, elf_data, idx, &rela); idx++)
    {
        fprintf(out, "%0*" PRIx64 " ", width, (uint64_t)rela.r_offset);
        print_reloc_type(sElf, &rela, out);
        fputc(' ', out);
        print_reloc_target(sElf, sect_header, &rela, out);
        fputc('\n', out);
    }
}

// Read an integer stored in the byte order of the file
static uint64_t read_uint(Elf *sElf, const void *ptr, const size_t size)
{
    const unsigned char *bytes = ptr;
    const char *ident = elf_getident(sElf, NULL);
    const bool big_endian = (ident != NULL) && (ident[EI_DATA] == ELFDATA2MSB);
    uint64_t value = 0;

    for (size_t idx = 0; idx < size; idx++)
    {
        value = (value << 8) | bytes[big_endian ? idx : size - 1 - idx];
    }

    return value;
}

// An even entry is an address, an odd one is a bitmap of the words which follow
void decode_relr(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out)
{
    (void)sect_header;
    const int width = addr_width(sElf);
    const size_t word = width / 2;
    uint64_t base = 0;

    fprintf(out, "Relocated addresses\n");

    for (size_t offset = 0; offset + word <= elf_data->d_size; offset += word)
    {
        uint64_t entry = read_uint(sElf, (const char *)elf_data->d_buf + offset, word);

        if ((entry & 1) == 0)
        {
            fprintf(out, "%0*" PRIx64 "\n", width, entry);
            base = entry + word;
            continue;
        }

        for (size_t bit = 0; (entry >>= 1) != 0; bit++)
        {
            if (entry & 1)
            {
                fprintf(out, "%0*" PRIx64 "\n", width, (uint64_t)(base + bit * word));
            }
        }

        base += (8 * word - 1) * word;
    }
}

static void print_hex_bytes(const unsigned char *bytes, const size_t size, FILE * out)
{
    for (size_t idx = 0; idx < size; idx++)
    {
        fprintf(out, "%02x", bytes[idx]);
    }
}

static void print_properties(Elf *sElf, const unsigned char *desc, const size_t size, FILE * out)
{
    // every property is aligned to the word size of the file
    const size_t align = addr_width(sElf) / 2;
    size_t offset = 0;
    GElf_Ehdr elf_hdr;

    if (gelf_getehdr(sElf, &elf_hdr) == NULL)
    {
        return;
    }

    const bool x86 = (elf_hdr.e_machine == EM_X86_64) || (elf_hdr.e_machine == EM_386);

    while (offset + 8 <= size)
    {
        const uint32_t type = read_uint(sElf, desc + offset, 4);
        const uint32_t data_size = read_uint(sElf, desc + offset + 4, 4);
        offset += 8;

        if (data_size > size - offset)
        {
            fprintf(out, "  <corrupt property>\n");
            return;
        }

        const uint32_t value = (data_size == 4) ? read_uint(sElf, desc + offset, 4) : 0;

        if (x86 && (type == GNU_PROPERTY_X86_FEATURE_1_AND))
        {
            fprintf(out, "  x86 features:%s%s\n",
                    (value & GNU_PROPERTY_X86_FEATURE_1_IBT) ? " IBT" : "",
                    (value & GNU_PROPERTY_X86_FEATURE_1_SHSTK) ? " SHSTK" : "");
        }
        else if ((elf_hdr.e_machine == EM_AARCH64) && (type == GNU_PROPERTY_AARCH64_FEATURE_1_AND))
        {
            fprintf(out, "  AArch64 features:%s%s\n",
                    (value & GNU_PROPERTY_AARCH64_FEATURE_1_BTI) ? " BTI" : "",
                    (value & GNU_PROPERTY_AARCH64_FEATURE_1_PAC) ? " PAC" : "");
        }
        else
        {
            fprintf(out, "  Property 0x%x: ", type);
            print_hex_bytes(desc + offset, data_size, out);
            fputc('\n', out);
        }

        offset += (data_size + align - 1) / align * align;
    }
}

static void print_note(Elf *sElf, const char *owner, const uint32_t type,
                       const unsigned char *desc, const size_t size, FILE * out)
{
    const bool gnu = (strcmp(owner, "GNU") == 0);

    if (gnu && (type == NT_GNU_BUILD_ID))
    {
        fprintf(out, "  Build ID: ");
        print_hex_bytes(desc, size, out);
        fputc('\n', out);
    }
    else if (gnu && (type == NT_GNU_ABI_TAG) && (size >= 16))
    {
        const uint32_t os = read_uint(sElf, desc, 4);
        fprintf(out, "  Minimum ABI: %s %u.%u.%u\n", (os == 0) ? "Linux" : "<other OS>",
                (unsigned)read_uint(sElf, desc + 4, 4), (unsigned)read_uint(sElf, desc + 8, 4),
                (unsigned)read_uint(sElf, desc + 12, 4));
    }
    else if (gnu && (type == NT_GNU_PROPERTY_TYPE_0))
    {
        print_properties(sElf, desc, size, out);
    }
    else if (strcmp(owner, "FDO") == 0)
    {
        // package metadata, a JSON text
        fprintf(out, "  %.*s\n", (int)size, (const char *)desc);
    }
    else
    {
        fprintf(out, "  Data: ");
        print_hex_bytes(desc, size, out);
        fputc('\n', out);
    }
}

#ifndef NT_GNU_BUILD_ATTRIBUTE_OPEN
#define NT_GNU_BUILD_ATTRIBUTE_OPEN 0x100
#define NT_GNU_BUILD_ATTRIBUTE_FUNC 0x101
#endif

// GNU build attributes (written by annobin) keep the data in the owner name:
// "GA", the value type, the attribute (an ID byte or a string) and the value
static bool is_build_attribute(const GElf_Nhdr *note, const char *name)
{
    return ((note->n_type == NT_GNU_BUILD_ATTRIBUTE_OPEN) || (note->n_type == NT_GNU_BUILD_ATTRIBUTE_FUNC))
           && (note->n_namesz >= 4) && (name[0] == 'G') && (name[1] == 'A') && (name[2] != '\0')
           && (strchr("$*+!", name[2]) != NULL);
}

// The bytes come from the file, so the unprintable ones are escaped
static void print_text(const char *text, const size_t size, FILE * out)
{
    for (size_t idx = 0; (idx < size) && (text[idx] != '\0'); idx++)
    {
        const unsigned char ch = text[idx];
        if ((ch >= ' ') && (ch <= '~'))
        {
            fputc(ch, out);
        }
        else
        {
            fprintf(out, "\\x%02x", ch);
        }
    }
}

static void print_build_attribute(Elf *sElf, const GElf_Nhdr *note, const char *name,
                                  const unsigned char *desc, FILE * out)
{
    static const char * const ids[] = {
        NULL, "version", "stack protection", "RELRO", "stack size", "tool", "ABI", "PIC", "short enums"
    };
    const size_t size = note->n_namesz;
    size_t pos = 3;

    fprintf(out, "%-5s ", (note->n_type == NT_GNU_BUILD_ATTRIBUTE_OPEN) ? "OPEN" : "FUNC");

    const unsigned char id = name[pos];
    if (id < ' ')
    {
        if ((id > 0) && (id < sizeof(ids) / sizeof(ids[0])))
        {
            fputs(ids[id], out);
        }
        else
        {
            fprintf(out, "attribute %u", id);
        }
        pos++;
    }
    else
    {
        const size_t len = strnlen(name + pos, size - pos);
        print_text(name + pos, len, out);
        pos += (len < size - pos) ? len + 1 : len;
    }

    fputs(": ", out);

    if (name[2] == '$')
    {
        print_text(name + pos, size - pos, out);
    }
    else if (name[2] == '*')
    {
        // little endian number of any length
        uint64_t value = 0;
        for (size_t idx = 0; (pos + idx < size) && (idx < sizeof(value)); idx++)
        {
            value |= (uint64_t)(unsigned char)name[pos + idx] << (8 * idx);
        }
        fprintf(out, "0x%" PRIx64, value);
    }
    else
    {
        fputs((name[2] == '+') ? "true" : "false", out);
    }

    // notes without a range share the one of an earlier note
    const size_t word = addr_width(sElf) / 2;
    if (note->n_descsz >= 2 * word)
    {
        fprintf(out, "  [0x%" PRIx64 " - 0x%" PRIx64 "]", read_uint(sElf, desc, word), read_uint(sElf, desc + word, word));
    }

    fputc('\n', out);
}

void decode_note(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out)
{
    (void)sect_header;
    GElf_Nhdr note;
    size_t offset = 0;
    size_t name_offset;
    size_t desc_offset;

    while ((offset < elf_data->d_size)
           && ((offset = gelf_getnote(elf_data, offset, &note, &name_offset, &desc_offset)) > 0))
    {
        const char *buf = elf_data->d_buf;

        if (is_build_attribute(&note, buf + name_offset))
        {
            print_build_attribute(sElf, &note, buf + name_offset,
                                  (const unsigned char *)buf + desc_offset, out);
            continue;
        }

        char owner[32];
        snprintf(owner, sizeof(owner), "%.*s", (int)strnlen(buf + name_offset, note.n_namesz), buf + name_offset);

        fprintf(out, "Owner: %-10s Type: 0x%x\n", owner, note.n_type);
        print_note(sElf, owner, note.n_type, (const unsigned char *)buf + desc_offset, note.n_descsz, out);
    }
}

void decode_verneed(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out)
{
    GElf_Verneed need;
    int offset = 0;

    // sh_info holds the number of entries, which also stops a damaged chain
    for (size_t idx = 0; idx < sect_header->sh_info; idx++)
    {
        if (gelf_getverneed(elf_data, offset, &need) == NULL)
        {
            break;
        }

        fprintf(out, "%s\n", string_at(sElf, sect_header->sh_link, need.vn_file));

        GElf_Vernaux aux;
        int aux_offset = offset + need.vn_aux;
        for (int count = 0; count < need.vn_cnt; count++)
        {
            if (gelf_getvernaux(elf_data, aux_offset, &aux) == NULL)
            {
                break;
            }

            fprintf(out, "  %-24s index %u%s\n", string_at(sElf, sect_header->sh_link, aux.vna_name),
                    (unsigned)aux.vna_other, (aux.vna_flags & VER_FLG_WEAK) ? " (weak)" : "");
            aux_offset += aux.vna_next;
        }

        if (need.vn_next == 0)
        {
            break;
        }
        offset += need.vn_next;
    }
}

void decode_verdef(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out)
{
    GElf_Verdef def;
    int offset = 0;

    fprintf(out, "%-5s %-6s %s\n", "Index", "Flags", "Name (parents follow)");

    for (size_t idx = 0; idx < sect_header->sh_info; idx++)
    {
        if (gelf_getverdef(elf_data, offset, &def) == NULL)
        {
            break;
        }

        fprintf(out, "%5u %-6s", (unsigned)def.vd_ndx, (def.vd_flags & VER_FLG_BASE) ? "BASE" : "");

        // the first name is the version, the rest are its parents
        GElf_Verdaux aux;
        int aux_offset = offset + def.vd_aux;
        for (int count = 0; count < def.vd_cnt; count++)
        {
            if (gelf_getverdaux(elf_data, aux_offset, &aux) == NULL)
            {
                break;
            }

            fprintf(out, " %s", string_at(sElf, sect_header->sh_link, aux.vda_name));
            aux_offset += aux.vda_next;
        }
        fputc('\n', out);

        if (def.vd_next == 0)
        {
            break;
        }
        offset += def.vd_next;
    }
}

// Look for the version index in the needed and in the defined versions
static const char * version_name(Elf *sElf, const unsigned version)
{
    Elf_Scn *sect = NULL;

    while ((sect = elf_nextscn(sElf, sect)) != NULL)
    {
        GElf_Shdr header;
        if (gelf_getshdr(sect, &header) == NULL)
        {
            continue;
        }

        if ((header.sh_type != SHT_GNU_verneed) && (header.sh_type != SHT_GNU_verdef))
        {
            continue;
        }

        Elf_Data *data = elf_getdata(sect, NULL);
        if (data == NULL)
        {
            continue;
        }

        int offset = 0;
        for (size_t idx = 0; idx < header.sh_info; idx++)
        {
            unsigned next;

            if (header.sh_type == SHT_GNU_verneed)
            {
                GElf_Verneed need;
                GElf_Vernaux aux;
                if (gelf_getverneed(data, offset, &need) == NULL)
                {
                    break;
                }

                int aux_offset = offset + need.vn_aux;
                for (int count = 0; count < need.vn_cnt; count++)
                {
                    if (gelf_getvernaux(data, aux_offset, &aux) == NULL)
                    {
                        break;
                    }
                    if ((aux.vna_other & 0x7fff) == version)
                    {
                        return string_at(sElf, header.sh_link, aux.vna_name);
                    }
                    aux_offset += aux.vna_next;
                }
                next = need.vn_next;
            }
            else
            {
                GElf_Verdef def;
                GElf_Verdaux aux;
                if (gelf_getverdef(data, offset, &def) == NULL)
                {
                    break;
                }

                if ((def.vd_ndx == version) && (gelf_getverdaux(data, offset + def.vd_aux, &aux) != NULL))
                {
                    return string_at(sElf, header.sh_link, aux.vda_name);
                }
                next = def.vd_next;
            }

            if (next == 0)
            {
                break;
            }
            offset += next;
        }
    }

    return "<unknown>";
}

// There is one entry for every symbol of the linked symbol table
void decode_versym(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out)
{
    GElf_Shdr symtab_header;
    Elf_Data *symtab = section_data(sElf, sect_header->sh_link, &symtab_header);
    GElf_Versym versym;

    fprintf(out, "%6s %-24s %s\n", "Num", "Version", "Symbol");

    for (int idx = 0; gelf_getversym(elf_data, idx, &versym) != NULL; idx++)
    {
        const unsigned version = versym & 0x7fff;
        const char *name = (version == VER_NDX_LOCAL)    ? "*local*"
                           : (version == VER_NDX_GLOBAL) ? "*global*"
                                                         : version_name(sElf, version);
        GElf_Sym sym;
        const char *symbol = ((symtab != NULL) && (gelf_getsym(symtab, idx, &sym) != NULL))
                                 ? symbol_name(sElf, &symtab_header, &sym)
                                 : "<corrupt>";

        fprintf(out, "%6d %-24s %s%s\n", idx, name, symbol, (versym & 0x8000) ? " (hidden)" : "");
    }
}

// Find the dynamic relocation which is applied to the address.
// Relocatable files use section offsets, so they are not searched.
static bool find_reloc(Elf *sElf, const uint64_t addr, GElf_Shdr *header, GElf_Rela *rela)
{
    GElf_Ehdr elf_hdr;
    Elf_Scn *sect = NULL;

    if ((gelf_getehdr(sElf, &elf_hdr) == NULL) || (elf_hdr.e_type == ET_REL))
    {
        return false;
    }

    while ((sect = elf_nextscn(sElf, sect)) != NULL)
    {
        if ((gelf_getshdr(sect, header) == NULL) || !(header->sh_flags & SHF_ALLOC)
            || ((header->sh_type != SHT_REL) && (header->sh_type != SHT_RELA)))
        {
            continue;
        }

        Elf_Data *data = elf_getdata(sect, NULL);
        if (data == NULL)
        {
            continue;
        }

        for (int idx = 0; get_reloc(header, data, idx, rela); idx++)
        {
            if (rela->r_offset == addr)
            {
                return true;
            }
        }
    }

    return false;
}

// Return NULL if no function starts at the address
static const char * function_at(Elf *sElf, const uint64_t addr)
{
    Elf_Scn *sect = NULL;

    while ((sect = elf_nextscn(sElf, sect)) != NULL)
    {
        GElf_Shdr header;
        if ((gelf_getshdr(sect, &header) == NULL)
            || ((header.sh_type != SHT_SYMTAB) && (header.sh_type != SHT_DYNSYM)))
        {
            continue;
        }

        Elf_Data *data = elf_getdata(sect, NULL);
        GElf_Sym sym;

        for (int idx = 0; (data != NULL) && (gelf_getsym(data, idx, &sym) != NULL); idx++)
        {
            if ((sym.st_value == addr) && (sym.st_shndx != SHN_UNDEF) && (GELF_ST_TYPE(sym.st_info) == STT_FUNC))
            {
                return string_at(sElf, header.sh_link, sym.st_name);
            }
        }
    }

    return NULL;
}

void decode_func_array(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out)
{
    const int width = addr_width(sElf);
    const size_t word = width / 2;

    if (elf_data->d_buf == NULL)
    {
        fprintf(out, "The section has no entries.\n");
        return;
    }

    fprintf(out, "%5s %-*s %s\n", "Index", width, "Address", "Function");

    for (size_t idx = 0; (idx + 1) * word <= elf_data->d_size; idx++)
    {
        uint64_t value = read_uint(sElf, (const char *)elf_data->d_buf + idx * word, word);
        GElf_Shdr header;
        GElf_Rela rela;

        // the file may hold zero, with the address only in the relocation
        if ((value == 0) && find_reloc(sElf, sect_header->sh_addr + idx * word, &header, &rela)
            && (GELF_R_SYM(rela.r_info) == 0))
        {
            value = rela.r_addend;
        }

        const char *name = function_at(sElf, value);
        fprintf(out, "%5zu %0*" PRIx64 " %s\n", idx, width, value, (name != NULL) ? name : "");
    }
}

void decode_got(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out)
{
    const int width = addr_width(sElf);
    const size_t word = width / 2;

    if (elf_data->d_buf == NULL)
    {
        fprintf(out, "The section has no entries.\n");
        return;
    }

    fprintf(out, "%-*s %-*s %-24s %s\n", width, "Address", width, "Value", "Relocation", "Symbol + Addend");

    for (size_t offset = 0; offset + word <= elf_data->d_size; offset += word)
    {
        const uint64_t addr = sect_header->sh_addr + offset;
        const uint64_t value = read_uint(sElf, (const char *)elf_data->d_buf + offset, word);
        GElf_Shdr header;
        GElf_Rela rela;

        fprintf(out, "%0*" PRIx64 " %0*" PRIx64, width, addr, width, value);

        if (find_reloc(sElf, addr, &header, &rela))
        {
            fputc(' ', out);
            print_reloc_type(sElf, &rela, out);
            fputc(' ', out);
            print_reloc_target(sElf, &header, &rela, out);
        }
        fputc('\n', out);
    }
}
