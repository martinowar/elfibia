#include "elfibia.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define CUSTOM_BUFFER_SIZE 50
static char custom_buf[CUSTOM_BUFFER_SIZE];

static char * get_elf_data(const int elf_data)
{
    switch (elf_data)
    {
    case ELFDATANONE:
        return "none";
        break;
    case ELFDATA2LSB:
        return "2's complement, little endian";
        break;
    case ELFDATA2MSB:
        return "2's complement, big endian";
        break;
    default:
        sprintf(custom_buf, "<unknown: %x>", elf_data);
        return custom_buf;
        break;
    }
}

static char * get_elf_version(const int elf_version)
{
    sprintf(custom_buf, "%d%s", elf_version, (elf_version == EV_CURRENT ? " (current)" : (elf_version != EV_NONE ? " <unknown>" : "")));
    return custom_buf;
}

static char * get_elf_ssabi(unsigned int elf_osabi)
{
    switch (elf_osabi)
    {
    case ELFOSABI_NONE:
        return "UNIX - System V";
    case ELFOSABI_HPUX:
        return "UNIX - HP-UX";
    case ELFOSABI_NETBSD:
        return "UNIX - NetBSD";
    case ELFOSABI_GNU:
        return "UNIX - GNU";
    case ELFOSABI_SOLARIS:
        return "UNIX - Solaris";
    case ELFOSABI_AIX:
        return "UNIX - AIX";
    case ELFOSABI_IRIX:
        return "UNIX - IRIX";
    case ELFOSABI_FREEBSD:
        return "UNIX - FreeBSD";
    case ELFOSABI_TRU64:
        return "UNIX - TRU64";
    case ELFOSABI_MODESTO:
        return "Novell - Modesto";
    case ELFOSABI_OPENBSD:
        return "UNIX - OpenBSD";
    default:
        sprintf(custom_buf, "Not set in elfibia (%d)", elf_osabi);
        return custom_buf;
    }
}

// Same test as readelf: a PIE has DF_1_PIE set in DT_FLAGS_1
static bool is_pie(Elf *sElf)
{
    size_t count;
    if (elf_getphdrnum(sElf, &count) != 0)
    {
        return false;
    }

    for (size_t i = 0; i < count; i++)
    {
        GElf_Phdr phdr;
        if ((gelf_getphdr(sElf, i, &phdr) == NULL) || (phdr.p_type != PT_DYNAMIC))
        {
            continue;
        }

        Elf_Data *data = elf_getdata_rawchunk(sElf, phdr.p_offset, phdr.p_filesz, ELF_T_DYN);
        GElf_Dyn dyn;
        for (int idx = 0; data != NULL && gelf_getdyn(data, idx, &dyn) != NULL && dyn.d_tag != DT_NULL; idx++)
        {
            if (dyn.d_tag == DT_FLAGS_1)
            {
                return (dyn.d_un.d_val & DF_1_PIE) != 0;
            }
        }
    }

    return false;
}

static char * get_elf_type(Elf *sElf, const int elf_type)
{
    switch (elf_type)
    {
    case ET_NONE:
        return "NONE (None)";
    case ET_REL:
        return "REL (Relocatable file)";
    case ET_EXEC:
        return "EXEC (Executable file)";
    case ET_DYN:
        return is_pie(sElf) ? "DYN (Position-Independent Executable file)" : "DYN (Shared object file)";
    case ET_CORE:
        return "CORE (Core file)";
        break;
    default:
        if ((elf_type >= ET_LOOS) && (elf_type <= ET_HIOS))
        {
            sprintf(custom_buf, "OS Specific: (%x)", elf_type);
        }
        else if ((elf_type >= ET_LOPROC) && (elf_type <= ET_HIPROC))
        {
            sprintf(custom_buf, "Processor Specific: (%x)", elf_type);
        }
        else
        {
            sprintf(custom_buf, "<unknown>: %x", elf_type);
        }

        return custom_buf;
    }
}

static char * get_machine(const int machine)
{
    switch (machine)
    {
    case EM_NONE:
        return "No machine";
    case EM_386:
        return "Intel 80386";
    case EM_PPC64:
        return "PowerPC64";
    case EM_S390:
        return "IBM S/390";
    case EM_ARM:
        return "ARM";
    case EM_X86_64:
        return "Advanced Micro Devices X86-64";
    case EM_AARCH64:
        return "AArch64";
    case EM_RISCV:
        return "RISC-V";
    default:
        sprintf(custom_buf, "Not set in elfibia (%d)", machine);
        return custom_buf;
    }
}

void efb_get_elf_header(Elf * sElf, FILE * out)
{
    int elf_class;
    char * elf_ident;
    GElf_Ehdr elf_hdr;

    if (gelf_getehdr(sElf, &elf_hdr) == NULL)
    {
        printf("gelf_getehdr() failed: %s.\n", elf_errmsg(-1));
        exit(EXIT_FAILURE);
    }

    fprintf(out, "ELF Header:\n");

    if ((elf_ident = elf_getident(sElf, NULL)) == NULL)
    {
        printf("elf_getident() failed: %s.\n", elf_errmsg(-1));
        exit(EXIT_FAILURE);
    }

    fprintf(out, "  Magic:                             ");

    for (int idx = 0; idx < EI_NIDENT; idx++)
    {
        fprintf(out, "%02X ", elf_ident[idx]);
    }

    fprintf(out, "\n");

    if ((elf_class = gelf_getclass(sElf)) == ELFCLASSNONE)
    {
        printf("gelf_getclass() failed: %s.\n", elf_errmsg(-1));
        exit(EXIT_FAILURE);
    }

    fprintf(out, "  Class:                             ELF%d\n", elf_class == ELFCLASS32 ? 32 : 64);

    fprintf(out, "  Data:                              %s\n", get_elf_data(elf_ident[EI_DATA]));
    fprintf(out, "  Version:                           %s\n", get_elf_version(elf_ident[EI_VERSION]));
    fprintf(out, "  OS/ABI:                            %s\n", get_elf_ssabi(elf_ident[EI_OSABI]));
    fprintf(out, "  ABI Version:                       %d\n", elf_ident[EI_ABIVERSION]);
    fprintf(out, "  Type:                              %s\n", get_elf_type(sElf, elf_hdr.e_type));
    fprintf(out, "  Machine:                           %s\n", get_machine(elf_hdr.e_machine));
    fprintf(out, "  Version:                           0x%x\n", elf_hdr.e_version);
    fprintf(out, "  Entry point address:               0x%lx\n", elf_hdr.e_entry);
    fprintf(out, "  Start of program headers:          %lu (bytes into file)\n", elf_hdr.e_phoff);
    fprintf(out, "  Start of section headers:          %lu (bytes into file)\n", elf_hdr.e_shoff);
    fprintf(out, "  Flags:                             0x%x\n", elf_hdr.e_flags);
    fprintf(out, "  Size of this header:               %d (bytes)\n", elf_hdr.e_ehsize);
    fprintf(out, "  Size of program headers:           %d (bytes)\n", elf_hdr.e_phentsize);
    fprintf(out, "  Number of program headers:         %d\n", elf_hdr.e_phnum);
    fprintf(out, "  Size of section headers:           %d (bytes)\n", elf_hdr.e_shentsize);
    fprintf(out, "  Number of section headers:         %d\n", elf_hdr.e_shnum);
    fprintf(out, "  Section header string table index: %d\n", elf_hdr.e_shstrndx);
}
