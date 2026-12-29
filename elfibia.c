#include "elfibia.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <gelf.h>

#define MENU_IDX_ELF_HEADER 0
#define MENU_IDX_SEGMENTS_SUMMARY 1
#define MENU_IDX_SECTIONS_SUMMARY 2
#define MENU_IDX_FIRST_SECTION (MENU_IDX_SECTIONS_SUMMARY + 1)

static char *content_buf = NULL;

typedef struct
{
    int elf_file_desc;
    size_t menu_item_count;
    Elf *sElf;
    item_data *main_menu_data;
} efb_context;

efb_context efb_ctx;

static void print_usage(FILE *out, const char *program)
{
    fprintf(out,
            "Usage: %s elf-file\n"
            "       %s --help | --version\n\n"
            "View the headers, segments and sections of an ELF file.\n\n"
            "Options:\n"
            "  -h, --help     show this help and exit\n"
            "  -v, --version  show the version and exit\n",
            program, program);
}

static void efb_init(efb_context *efb_ctx, int argc, char **argv)
{
    if (argc != 2)
    {
        print_usage(stderr, argv[0]);
        exit(EXIT_FAILURE);
    }

    if ((strcmp(argv[1], "-h") == 0) || (strcmp(argv[1], "--help") == 0))
    {
        print_usage(stdout, argv[0]);
        exit(EXIT_SUCCESS);
    }

    if ((strcmp(argv[1], "-v") == 0) || (strcmp(argv[1], "--version") == 0))
    {
        printf("elfibia %s\n", ELFIBIA_VERSION);
        exit(EXIT_SUCCESS);
    }

    if (elf_version(EV_CURRENT) == EV_NONE)
    {
        printf("ELF library initialization failed: %s\n", elf_errmsg(-1));
        exit(EXIT_FAILURE);
    }

    if ((efb_ctx->elf_file_desc = open(argv[1], O_RDONLY, 0)) < 0)
    {
        printf("Cannot open %s\n", argv[1]);
        exit(EXIT_FAILURE);
    }

    if ((efb_ctx->sElf = elf_begin(efb_ctx->elf_file_desc, ELF_C_READ, NULL)) == NULL)
    {
        printf("elf_begin() failed: %s\n", elf_errmsg(-1));
        exit(EXIT_FAILURE);
    }

    if (elf_kind(efb_ctx->sElf) != ELF_K_ELF)
    {
        printf("%s is not an ELF object\n", argv[1]);
        exit(EXIT_FAILURE);
    }

    efb_ctx->main_menu_data = NULL;
}

char * efb_get_menu_item_content(const int menu_item_idx, const bool hex_view)
{
    size_t content_size = 0;

    free(content_buf);
    content_buf = NULL;

    // The stream grows the buffer as needed
    FILE *out = open_memstream(&content_buf, &content_size);
    if (out == NULL)
    {
        return "open_memstream() failed";
    }

    if (menu_item_idx == MENU_IDX_ELF_HEADER)
    {
        efb_get_elf_header(efb_ctx.sElf, out);
    }
    else if (menu_item_idx == MENU_IDX_SEGMENTS_SUMMARY)
    {
        efb_get_segment_content(efb_ctx.sElf, out);
    }
    else if (menu_item_idx == MENU_IDX_SECTIONS_SUMMARY)
    {
        efb_get_sect_summary(efb_ctx.sElf, out);
    }
    else
    {
        efb_get_section_content(efb_ctx.sElf, menu_item_idx - MENU_IDX_FIRST_SECTION, hex_view, out);
    }

    // content_buf is complete only after the stream is closed
    if (fclose(out) != 0)
    {
        return "fclose() failed";
    }

    return content_buf;
}

static void efb_close(efb_context *efb_ctx)
{
    if (efb_ctx->sElf != NULL)
    {
        elf_end(efb_ctx->sElf);
    }

    close(efb_ctx->elf_file_desc);
    free(content_buf);

    if (efb_ctx->main_menu_data != NULL)
    {
        free(efb_ctx->main_menu_data);
    }
}

int main(int argc, char **argv)
{
    efb_init(&efb_ctx, argc, argv);

    efb_ctx.menu_item_count = MENU_IDX_FIRST_SECTION + efb_get_sect_count(efb_ctx.sElf);
    efb_ctx.main_menu_data = calloc(efb_ctx.menu_item_count, sizeof(item_data));
    efb_ctx.main_menu_data[MENU_IDX_ELF_HEADER] = (item_data) {"ELF Header", "<info>"};
    efb_ctx.main_menu_data[MENU_IDX_SEGMENTS_SUMMARY] = (item_data) {"Segments", "<info>"};
    efb_ctx.main_menu_data[MENU_IDX_SECTIONS_SUMMARY] = (item_data) {"Sections", "<info>"};
    efb_get_sect_name_and_type(efb_ctx.sElf, &efb_ctx.main_menu_data[MENU_IDX_FIRST_SECTION]);

    efb_draw_view(efb_ctx.main_menu_data, efb_ctx.menu_item_count, argv[1]);

    efb_close(&efb_ctx);
    return 0;
}
