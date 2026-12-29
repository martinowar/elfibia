#include "elfdecoders.h"
#include "elfibia.h"

#include <elf.h>
#include <err.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define DUMP_ROW_WIDTH 16
#define DUMP_COL_WIDTH 4
#define BUF_HEX_SIZE   (2 * DUMP_ROW_WIDTH + DUMP_COL_WIDTH + 1)

static size_t get_secthdr_strtbl_idx(Elf *sElf)
{
    size_t sect_hdr_strtbl_idx;

    if (elf_getshdrstrndx(sElf, &sect_hdr_strtbl_idx) != 0)
    {
        printf("elf_getshdrstrndx() failed: %s", elf_errmsg(-1));
        exit(EXIT_FAILURE);
    }

    return sect_hdr_strtbl_idx;
}

static int get_addr_width(Elf *sElf)
{
    return gelf_getclass(sElf) == ELFCLASS32 ? 8 : 16;
}

static void get_secthdr_struct(GElf_Shdr *elfShdr, FILE * out)
{
    fprintf(out,
        "sh_addr      = %lx\n"
        "sh_addralign = %ld\n"
        "sh_entsize   = %ld\n"
        "sh_flags     = %lx\n"
        "sh_info      = %d\n"
        "sh_link      = %d\n"
        "sh_name      = %d\n"
        "sh_offset    = %ld\n"
        "sh_size      = %ld\n"
        "sh_type      = 0x%x\n\n",
        elfShdr->sh_addr, elfShdr->sh_addralign, elfShdr->sh_entsize,
        elfShdr->sh_flags, elfShdr->sh_info, elfShdr->sh_link,
        elfShdr->sh_name, elfShdr->sh_offset, elfShdr->sh_size, elfShdr->sh_type);
}

static void get_elf_data_struct(Elf_Data *elf_data, FILE * out)
{
    fprintf(out,
        "d_buf     = %p\n"
        "d_type    = %d\n"
        "d_version = %d\n"
        "d_size    = %ld\n"
        "d_off     = %ld\n"
        "d_align   = %ld\n\n",
        elf_data->d_buf, elf_data->d_type, elf_data->d_version,
        elf_data->d_size, elf_data->d_off, elf_data->d_align);
}

static void dump_sect_data(Elf_Data *elf_data, GElf_Addr sect_addr, const int addr_width, FILE * out)
{
    size_t data_index = 0;
    size_t row_index = 0;
    size_t buf_hex_index = 0;
    size_t buf_char_index = 0;
    const unsigned char *ptr_data = elf_data->d_buf;
    char buf_hex[BUF_HEX_SIZE];
    char buf_char[DUMP_ROW_WIDTH + 1];

    if (elf_data->d_buf != NULL)
    {
        while (ptr_data < ((unsigned char *)elf_data->d_buf + elf_data->d_size))
        {
            sprintf(&buf_hex[buf_hex_index], "%02x", *ptr_data);
            buf_hex_index += 2;
            sprintf(&buf_char[buf_char_index++], "%c", (*ptr_data < ' ' || *ptr_data > '~') ? '.' : *ptr_data);
            data_index++;
            row_index++;
            ptr_data++;
            if ((data_index % DUMP_COL_WIDTH) == 0)
            {
                sprintf(&buf_hex[buf_hex_index++], "%c", ' ');
            }

            if (((row_index % DUMP_ROW_WIDTH) == 0) || (data_index >= elf_data->d_size))
            {
                buf_hex_index = 0;
                buf_char_index = 0;
                fprintf(out, "  0x%0*" PRIx64 " %-*s%s\n", addr_width, (uint64_t)(sect_addr + data_index - row_index),
                        BUF_HEX_SIZE, buf_hex, buf_char);
                row_index = 0;
            }
        }
    }
    else
    {
        fprintf(out, "The section has no data to dump.\n");
    }
}

static void dump_sect_strings(Elf_Data *elf_data, FILE * out)
{
    const char *data = elf_data->d_buf;

    if ((data == NULL) || (elf_data->d_size == 0))
    {
        fprintf(out, "The section has no strings to show.\n");
        return;
    }

    size_t data_index = 0;

    if (data[0] == '\0')
    {
        fprintf(out, "  [%6d]  %s\n", 0, "(empty string)");
        data_index++;
    }

    while (data_index < elf_data->d_size)
    {
        // a damaged table may lack the terminating zero of the last string
        const size_t len = strnlen(&data[data_index], elf_data->d_size - data_index);
        fprintf(out, "  [%6zu]  %.*s\n", data_index, (int)len, &data[data_index]);
        data_index += len + 1;
    }
}

static char * efb_get_section_type(const long int sect_type)
{
    switch (sect_type)
    {
        case SHT_NULL:
            return "NULL";
        case SHT_PROGBITS:
            return "PROGBITS";
        case SHT_SYMTAB:
            return "SYMTAB";
        case SHT_STRTAB:
            return "STRTAB";
        case SHT_RELA:
            return "RELA";
        case SHT_HASH:
            return "HASH";
        case SHT_DYNAMIC:
            return "DYNAMIC";
        case SHT_NOTE:
            return "NOTE";
        case SHT_NOBITS:
            return "NOBITS";
        case SHT_REL:
            return "REL";
        case SHT_SHLIB:
            return "SHLIB";
        case SHT_DYNSYM:
            return "DYNSYM";
        case SHT_INIT_ARRAY:
            return "INIT_ARRAY";
        case SHT_FINI_ARRAY:
            return "FINI_ARRAY";
        case SHT_PREINIT_ARRAY:
            return "PREINIT_ARRAY";
        case SHT_GROUP:
            return "GROUP";
        case SHT_SYMTAB_SHNDX:
            return "SYMTAB_SHNDX";
        case SHT_RELR:
            return "RELR";
        case SHT_GNU_ATTRIBUTES:
            return "GNU_ATTRIBUTES";
        case SHT_GNU_HASH:
            return "GNU_HASH";
        case SHT_GNU_LIBLIST:
            return "GNU_LIBLIST";
        case SHT_GNU_verdef:
            return "VERDEF";
        case SHT_GNU_verneed:
            return "VERNEED";
        case SHT_GNU_versym:
            return "VERSYM";
        default:
            return "<unknown>";
    }
}

char * get_dynamic_type(const long int dyn_type)
{
    switch (dyn_type)
    {
        case DT_NULL:
            return "NULL";
        case DT_NEEDED:
            return "NEEDED";
        case DT_PLTRELSZ:
            return "PLTRELSZ";
        case DT_PLTGOT:
            return "PLTGOT";
        case DT_HASH:
            return "HASH";
        case DT_STRTAB:
            return "STRTAB";
        case DT_SYMTAB:
            return "SYMTAB";
        case DT_RELA:
            return "RELA";
        case DT_RELASZ:
            return "RELASZ";
        case DT_RELAENT:
            return "RELAENT";
        case DT_STRSZ:
            return "STRSZ";
        case DT_SYMENT:
            return "SYMENT";
        case DT_INIT:
            return "INIT";
        case DT_FINI:
            return "FINI";
        case DT_SONAME:
            return "SONAME";
        case DT_RPATH:
            return "RPATH";
        case DT_SYMBOLIC:
            return "SYMBOLIC";
        case DT_REL:
            return "REL";
        case DT_RELSZ:
            return "RELSZ";
        case DT_RELENT:
            return "RELENT";
        case DT_PLTREL:
            return "PLTREL";
        case DT_DEBUG:
            return "DEBUG";
        case DT_TEXTREL:
            return "TEXTREL";
        case DT_JMPREL:
            return "JMPREL";
        case DT_BIND_NOW:
            return "BIND_NOW";
        case DT_INIT_ARRAY:
            return "INIT_ARRAY";
        case DT_FINI_ARRAY:
            return "FINI_ARRAY";
        case DT_INIT_ARRAYSZ:
            return "INIT_ARRAYSZ";
        case DT_FINI_ARRAYSZ:
            return "FINI_ARRAYSZ";
        case DT_RUNPATH:
            return "RUNPATH";
        case DT_FLAGS:
            return "FLAGS";
        case DT_PREINIT_ARRAY:
            return "PREINIT_ARRAY";
        case DT_PREINIT_ARRAYSZ:
            return "PREINIT_ARRAYSZ";
        case DT_SYMTAB_SHNDX:
            return "SYMTAB_SHNDX";
        case DT_NUM:
            return "NUM";
        case DT_GNU_HASH:
            return "GNU_HASH";
        case DT_VERNEEDNUM:
            return "VERNEEDNUM";
        case DT_VERNEED:
            return "VERNEED";
        case DT_VERSYM:
            return "VERSYM";
        case DT_RELACOUNT:
            return "RELACOUNT";
        case DT_RELCOUNT:
            return "RELCOUNT";
        case DT_FLAGS_1:
            return "FLAGS_1";
        case DT_VERDEF:
            return "VERDEF";
        case DT_VERDEFNUM:
            return "VERDEFNUM";
        case DT_RELRSZ:
            return "RELRSZ";
        case DT_RELR:
            return "RELR";
        case DT_RELRENT:
            return "RELRENT";
        case DT_TLSDESC_PLT:
            return "TLSDESC_PLT";
        case DT_TLSDESC_GOT:
            return "TLSDESC_GOT";
        default:
            return "<unknown>";
    }
}

typedef struct
{
    unsigned long bit;
    const char *name;
} flag_name;

static const flag_name dyn_flags[] = {
    {DF_ORIGIN, "ORIGIN"}, {DF_SYMBOLIC, "SYMBOLIC"}, {DF_TEXTREL, "TEXTREL"},
    {DF_BIND_NOW, "BIND_NOW"}, {DF_STATIC_TLS, "STATIC_TLS"}, {0, NULL}
};

static const flag_name dyn_flags_1[] = {
    {DF_1_NOW, "NOW"}, {DF_1_GLOBAL, "GLOBAL"}, {DF_1_NODELETE, "NODELETE"},
    {DF_1_INITFIRST, "INITFIRST"}, {DF_1_NOOPEN, "NOOPEN"}, {DF_1_ORIGIN, "ORIGIN"},
    {DF_1_INTERPOSE, "INTERPOSE"}, {DF_1_NODEFLIB, "NODEFLIB"}, {DF_1_PIE, "PIE"}, {0, NULL}
};

// Print the names of the set bits, and the remaining bits as a number
static void print_flags(unsigned long value, const flag_name *flags, FILE * out)
{
    for (; flags->name != NULL; flags++)
    {
        if (value & flags->bit)
        {
            fprintf(out, "%s ", flags->name);
            value &= ~flags->bit;
        }
    }

    if (value != 0)
    {
        fprintf(out, "0x%lx", value);
    }
}

static void print_dyn_value(Elf *sElf, GElf_Shdr *sect_header, GElf_Dyn * elf_dyn_symbol, FILE * out)
{
    switch (elf_dyn_symbol->d_tag)
    {
        case DT_INIT:
            fprintf(out, "0x%lx", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_FINI:
            fprintf(out, "0x%lx", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_INIT_ARRAY:
            fprintf(out, "0x%lx", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_INIT_ARRAYSZ:
            fprintf(out, "%ld (bytes)", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_FINI_ARRAY:
            fprintf(out, "0x%lx", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_FINI_ARRAYSZ:
            fprintf(out, "%ld (bytes)", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_GNU_HASH:
            fprintf(out, "0x%lx", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_PLTREL:
            fprintf(out, "%s", get_dynamic_type(elf_dyn_symbol->d_un.d_val));
            break;
        case DT_STRTAB:
            fprintf(out, "0x%lx", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_SYMTAB:
            fprintf(out, "0x%lx", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_STRSZ:
            fprintf(out, "%ld (bytes)", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_SYMENT:
            fprintf(out, "%ld (bytes)", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_DEBUG:
            fprintf(out, "0x%lx", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_PLTGOT:
            fprintf(out, "0x%lx", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_PLTRELSZ:
            fprintf(out, "%ld (bytes)", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_JMPREL:
            fprintf(out, "0x%lx", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_RELA:
            fprintf(out, "0x%lx", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_RELASZ:
            fprintf(out, "%ld (bytes)", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_RELAENT:
            fprintf(out, "%ld (bytes)", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_VERNEED:
            fprintf(out, "0x%lx", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_VERNEEDNUM:
            fprintf(out, "%ld", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_VERSYM:
            fprintf(out, "0x%lx", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_FLAGS:
            print_flags(elf_dyn_symbol->d_un.d_val, dyn_flags, out);
            break;
        case DT_FLAGS_1:
            print_flags(elf_dyn_symbol->d_un.d_val, dyn_flags_1, out);
            break;
        case DT_RELACOUNT:
        case DT_RELCOUNT:
        case DT_VERDEFNUM:
            fprintf(out, "%ld", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_RELRSZ:
        case DT_RELRENT:
            fprintf(out, "%ld (bytes)", elf_dyn_symbol->d_un.d_val);
            break;
        case DT_SONAME:
        case DT_RPATH:
        case DT_RUNPATH:
        {
            const char *str = elf_strptr(sElf, sect_header->sh_link, elf_dyn_symbol->d_un.d_val);
            fprintf(out, "[%s]", (str != NULL) ? str : "<corrupt>");
            break;
        }
        case DT_NEEDED:
        {
            char *sym_name;
            if ((sym_name = elf_strptr(sElf, sect_header->sh_link, elf_dyn_symbol->d_un.d_val)) == NULL)
            {
                errx(EXIT_FAILURE, "elf_strptr() failed: %s.", elf_errmsg(-1));
            }

            fprintf(out, "Shared library: [%s]", sym_name);
            break;
        }
        default:
            fprintf(out, "0x%lx", elf_dyn_symbol->d_un.d_val);
            break;
    }
}

static void decode_dynamic(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out)
{
    fprintf(out, "%-19s %-18s %s\n", " Tag", "Type", "Name / Value");
    GElf_Dyn elf_dyn_symbol;
    for (size_t idx = 0; idx < (sect_header->sh_size / sect_header->sh_entsize); idx++)
    {
        if (gelf_getdyn(elf_data, idx, &elf_dyn_symbol) == NULL)
        {
            errx(EXIT_FAILURE, "gelf_getdyn() failed: %s.", elf_errmsg(-1));
        }

        if (elf_dyn_symbol.d_tag != DT_NULL)
        {
            fprintf(out, " 0x%016lx %-18s ", elf_dyn_symbol.d_tag, get_dynamic_type(elf_dyn_symbol.d_tag));
            print_dyn_value(sElf, sect_header, &elf_dyn_symbol, out);
            fputc('\n', out);
        }
    }
}

static void decode_strtab(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out)
{
    (void)sElf;
    (void)sect_header;
    dump_sect_strings(elf_data, out);
}

typedef void (*sect_decoder)(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out);

// Return NULL for the sections which only have the hex view
static sect_decoder get_sect_decoder(Elf *sElf, const GElf_Shdr *sect_header)
{
    // these are PROGBITS sections, so only the name tells what they hold
    size_t strtab_idx;
    const char *name = NULL;
    if (elf_getshdrstrndx(sElf, &strtab_idx) == 0)
    {
        name = elf_strptr(sElf, strtab_idx, sect_header->sh_name);
    }

    if ((name != NULL) && (sect_header->sh_type == SHT_PROGBITS))
    {
        if ((strcmp(name, ".interp") == 0) || (strcmp(name, ".comment") == 0))
        {
            return decode_strtab;
        }

        if ((strcmp(name, ".got") == 0) || (strcmp(name, ".got.plt") == 0))
        {
            return decode_got;
        }
    }

    switch (sect_header->sh_type)
    {
        case SHT_SYMTAB:
        case SHT_DYNSYM:
            return decode_symtab;
        case SHT_REL:
        case SHT_RELA:
            return decode_reloc;
        case SHT_RELR:
            return decode_relr;
        case SHT_NOTE:
            return decode_note;
        case SHT_GNU_verneed:
            return decode_verneed;
        case SHT_GNU_verdef:
            return decode_verdef;
        case SHT_GNU_versym:
            return decode_versym;
        case SHT_INIT_ARRAY:
        case SHT_FINI_ARRAY:
        case SHT_PREINIT_ARRAY:
            return decode_func_array;
        case SHT_DYNAMIC:
            return decode_dynamic;
        case SHT_STRTAB:
            return decode_strtab;
        default:
            return NULL;
    }
}

static char * efb_get_sect_name(Elf *sElf, Elf64_Word sect_name_offset)
{
    char *sect_name = NULL;

    if ((sect_name = elf_strptr(sElf, get_secthdr_strtbl_idx(sElf), sect_name_offset)) == NULL)
    {
        printf("elf_strptr() failed: %s\n", elf_errmsg(-1));
        exit(EXIT_FAILURE);
    }

    return sect_name;
}

void efb_get_sect_name_and_type(Elf *sElf, item_data * it_data)
{
    Elf_Scn *sect = NULL;
    while ((sect = elf_nextscn(sElf, sect)) != NULL)
    {
        GElf_Shdr sect_header;
        if (gelf_getshdr(sect, &sect_header) != &sect_header)
        {
            printf("getshdr() failed: %s\n", elf_errmsg(-1));
            exit(EXIT_FAILURE);
        }

        it_data[elf_ndxscn(sect)].item_name = efb_get_sect_name(sElf, sect_header.sh_name);
        it_data[elf_ndxscn(sect)].item_descr = efb_get_section_type(sect_header.sh_type);
    }
}

size_t efb_get_sect_count(Elf *sElf)
{
    size_t section_count;
    if (elf_getshdrnum(sElf, &section_count) != 0)
    {
        printf("elf_getshdrnum() failed: %s", elf_errmsg(-1));
        exit(EXIT_FAILURE);
    }

    return section_count;
}

void efb_get_sect_summary(Elf *sElf, FILE * out)
{
    const int width = get_addr_width(sElf);
    Elf_Scn *sect = NULL;

    fprintf(out, "[Nr] %-20s %-14s %-*s %-8s %-8s\n", "Name", "Type", width, "Address", "Offset", "Size");

    while ((sect = elf_nextscn(sElf, sect)) != NULL)
    {
        GElf_Shdr sect_header;
        if (gelf_getshdr(sect, &sect_header) != &sect_header)
        {
            errx(EXIT_FAILURE, "getshdr() failed: %s.", elf_errmsg(-1));
        }

        fprintf(out, "[%2zu] %-20.20s %-14s %0*" PRIx64 " %08" PRIx64 " %08" PRIx64 "\n",
                elf_ndxscn(sect), efb_get_sect_name(sElf, sect_header.sh_name),
                efb_get_section_type(sect_header.sh_type), width, (uint64_t)sect_header.sh_addr,
                (uint64_t)sect_header.sh_offset, (uint64_t)sect_header.sh_size);
    }
}

void efb_get_section_content(Elf *sElf, const int section_idx, const bool hex_view, FILE * out)
{
    Elf_Scn *sect = elf_getscn(sElf, section_idx);
    if (sect == NULL)
    {
        fprintf(out, "Section %d\n(empty)", section_idx);
        return;
    }

    GElf_Shdr sect_header;
    if (gelf_getshdr(sect, &sect_header) != &sect_header)
    {
        errx(EXIT_FAILURE, "getshdr() failed: %s.", elf_errmsg(-1));
    }

    Elf_Data *elf_data = elf_getdata(sect, NULL);
    if ((elf_data == NULL) && (section_idx != SHN_UNDEF))
    {
        errx(EXIT_FAILURE, "elf_getdata() failed: %s.", elf_errmsg(-1));
    }

    const sect_decoder decoder = get_sect_decoder(sElf, &sect_header);
    const bool decoded = (decoder != NULL) && !hex_view;

    fprintf(out, "Section %d\n", section_idx);
    if (decoder != NULL)
    {
        fprintf(out, "View: %s (x: toggle)\n\n", decoded ? "decoded" : "hex");
    }
    else
    {
        fprintf(out, "View: hex (no decoder for this section)\n\n");
    }

    get_secthdr_struct(&sect_header, out);

    if (elf_data == NULL)
    {
        return;
    }

    get_elf_data_struct(elf_data, out);

    if (decoded)
    {
        decoder(sElf, &sect_header, elf_data, out);
    }
    else
    {
        dump_sect_data(elf_data, sect_header.sh_addr, get_addr_width(sElf), out);
    }
}
