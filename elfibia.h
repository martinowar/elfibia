#ifndef ELFIBIA_H_INCLUDED
#define ELFIBIA_H_INCLUDED

#include <stdbool.h>
#include <stdio.h>
#include <gelf.h>

typedef struct
{
    char * item_name;
    char * item_descr;
} item_data;

void efb_get_sect_name_and_type(Elf *sElf, item_data * it_data);
size_t efb_get_sect_count(Elf *sElf);

void efb_draw_view(item_data *it_data, const int menu_items_count, const char *file_path);

char * efb_get_menu_item_content(const int menu_item_idx, const bool hex_view);

void efb_get_section_content(Elf *sElf, const int section_idx, const bool hex_view, FILE * out);

void efb_get_elf_header(Elf * sElf, FILE * out);

void efb_get_sect_summary(Elf *sElf, FILE * out);

void efb_get_segment_content(Elf *sElf, FILE * out);

#endif // ELFIBIA_H_INCLUDED
