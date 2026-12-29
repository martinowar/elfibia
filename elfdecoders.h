#ifndef ELFDECODERS_H_INCLUDED
#define ELFDECODERS_H_INCLUDED

#include "elfibia.h"
void decode_symtab(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out);
void decode_reloc(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out);
void decode_relr(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out);
void decode_note(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out);
void decode_verneed(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out);
void decode_verdef(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out);
void decode_versym(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out);
void decode_func_array(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out);
void decode_got(Elf *sElf, GElf_Shdr *sect_header, Elf_Data *elf_data, FILE * out);

#endif // ELFDECODERS_H_INCLUDED
