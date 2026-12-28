#include "elfibia.h"

#include <curses.h>
#include <menu.h>
#include <stdlib.h>
#include <string.h>
#include <term.h>

#define STATUS_LINE_HEIGHT 1

#define MENU_WIDTH 45
#define MENU_HEIGHT (LINES - STATUS_LINE_HEIGHT)
#define MENU_FIRST_ROW 0
#define MENU_FIRST_COLUMN 0

#define FIRST_MENU_INDEX 0

#define BORDER 1
#define MENU_INNER_HEIGHT (MENU_HEIGHT - 2 * BORDER)
#define MENU_INNER_WIDTH (MENU_WIDTH - 2 * BORDER)
#define MENU_COLUMNS 1

#define CONTENT_BOX_FIRST_ROW (MENU_FIRST_ROW)
#define CONTENT_BOX_FIRST_COLUMN (MENU_WIDTH)
#define CONTENT_BOX_WIDTH (COLS - CONTENT_BOX_FIRST_COLUMN)
#define CONTENT_BOX_HEIGHT (LINES - CONTENT_BOX_FIRST_ROW - STATUS_LINE_HEIGHT)

#define CONTENT_INDENT 1
#define CONTENT_FIRST_COLUMN (CONTENT_BOX_FIRST_COLUMN + CONTENT_INDENT)
#define CONTENT_FIRST_ROW (CONTENT_BOX_FIRST_ROW + CONTENT_INDENT)
#define CONTENT_WIDTH (CONTENT_BOX_WIDTH - 2 * CONTENT_INDENT)
#define CONTENT_HEIGHT (CONTENT_BOX_HEIGHT - 2 * CONTENT_INDENT)

typedef struct
{
    int menu_items_count;
    int content_top_row;
    int content_row_count;
    item_data *it_data;
    WINDOW *wnd_menu;
    ITEM **menu_items;
    MENU *main_menu;
    WINDOW *wnd_content_box;
    WINDOW *wnd_content;
    const char *content;
} efb_draw_context;

static void init_view(efb_draw_context *draw_ctx, item_data *it_data, const int menu_items_count)
{
    draw_ctx->it_data = it_data;
    draw_ctx->menu_items_count = menu_items_count;
    initscr();

    // Scrolling a region moves whole terminal rows, including the menu, which
    // then has to be painted again. Without this capability ncurses only
    // rewrites the characters which have changed.
    change_scroll_region = NULL;
    cbreak();
    noecho();
    keypad(stdscr, TRUE);

    start_color();
    init_pair(1, COLOR_WHITE, COLOR_GREEN);
    init_pair(2, COLOR_WHITE, COLOR_RED);

    draw_ctx->wnd_menu = NULL;
    draw_ctx->menu_items = NULL;
    draw_ctx->wnd_content_box = NULL;
    draw_ctx->wnd_content = NULL;
    draw_ctx->content = "";
    draw_ctx->content_top_row = 0;
}

static void destroy_menu(efb_draw_context *draw_ctx)
{
    if (draw_ctx->wnd_menu != NULL)
    {
        WINDOW *wnd_sub = menu_sub(draw_ctx->main_menu);

        // libmenu only frees items which are no longer connected to a menu
        unpost_menu(draw_ctx->main_menu);
        free_menu(draw_ctx->main_menu);

        for (int idx = 0; idx < draw_ctx->menu_items_count; idx++)
        {
            free_item(draw_ctx->menu_items[idx]);
        }

        delwin(wnd_sub);
        delwin(draw_ctx->wnd_menu);
        free(draw_ctx->menu_items);
        draw_ctx->wnd_menu = NULL;
        draw_ctx->menu_items = NULL;
    }
}

static void create_menu(efb_draw_context *draw_ctx)
{
    int idx;

    draw_ctx->menu_items = (ITEM **)calloc(draw_ctx->menu_items_count + 1, sizeof(ITEM *));
    for (idx = 0; idx < draw_ctx->menu_items_count; idx++)
    {
        char * str_name = "NULL";
        char * str_descr = "NULL";
        if (draw_ctx->it_data[idx].item_name != NULL)
        {
            str_name = draw_ctx->it_data[idx].item_name;
        }

        if (draw_ctx->it_data[idx].item_descr != NULL)
        {
            str_descr = draw_ctx->it_data[idx].item_descr;
        }

        draw_ctx->menu_items[idx] = new_item(str_name, str_descr);
    }

    draw_ctx->menu_items[idx] = NULL;

    draw_ctx->main_menu = new_menu((ITEM **)draw_ctx->menu_items);
    draw_ctx->wnd_menu = newwin(MENU_HEIGHT, MENU_WIDTH, MENU_FIRST_ROW, MENU_FIRST_COLUMN);
    set_menu_win(draw_ctx->main_menu, draw_ctx->wnd_menu);

    set_menu_sub(draw_ctx->main_menu, derwin(draw_ctx->wnd_menu, MENU_INNER_HEIGHT, MENU_INNER_WIDTH, BORDER, BORDER));
    set_menu_format(draw_ctx->main_menu, MENU_INNER_HEIGHT, MENU_COLUMNS);
    set_menu_mark(draw_ctx->main_menu, " > ");
    box(draw_ctx->wnd_menu, 0, 0);
    post_menu(draw_ctx->main_menu);
}

static void destroy_content_view(efb_draw_context *draw_ctx)
{
    // the subwindow has to be deleted before its parent
    if (draw_ctx->wnd_content != NULL)
    {
        delwin(draw_ctx->wnd_content);
        draw_ctx->wnd_content = NULL;
    }

    if (draw_ctx->wnd_content_box != NULL)
    {
        delwin(draw_ctx->wnd_content_box);
        draw_ctx->wnd_content_box = NULL;
    }
}

// Return the start of the line which follows, or the end of the text
static const char * next_line(const char *line)
{
    line += strcspn(line, "\n");
    return (*line == '\n') ? line + 1 : line;
}

static void redraw_content_view(efb_draw_context *draw_ctx)
{
    destroy_content_view(draw_ctx);

    draw_ctx->wnd_content_box = newwin(CONTENT_BOX_HEIGHT, CONTENT_BOX_WIDTH, CONTENT_BOX_FIRST_ROW, CONTENT_BOX_FIRST_COLUMN);
    box(draw_ctx->wnd_content_box, 0, 0);

    draw_ctx->wnd_content = derwin(draw_ctx->wnd_content_box, CONTENT_HEIGHT, CONTENT_WIDTH, CONTENT_INDENT, CONTENT_INDENT);
    wbkgd(draw_ctx->wnd_content, (chtype) (' ' | COLOR_PAIR(1)));

    const char *line = draw_ctx->content;
    for (int row = 0; row < draw_ctx->content_top_row; row++)
    {
        line = next_line(line);
    }

    // only the visible part is drawn, long lines are cut
    for (int row = 0; row < CONTENT_HEIGHT && *line != '\0'; row++)
    {
        const int len = (int)strcspn(line, "\n");
        mvwaddnstr(draw_ctx->wnd_content, row, 0, line, len < CONTENT_WIDTH ? len : CONTENT_WIDTH);
        line = next_line(line);
    }

    wnoutrefresh(stdscr);
    wnoutrefresh(draw_ctx->wnd_content_box);
    doupdate();
}

static void display_menu_item_content(efb_draw_context *draw_ctx, const int item_idx)
{
    draw_ctx->content = efb_get_menu_item_content(item_idx);
    draw_ctx->content_top_row = 0;
    draw_ctx->content_row_count = 0;

    for (const char *line = draw_ctx->content; *line != '\0'; line = next_line(line))
    {
        draw_ctx->content_row_count++;
    }

    redraw_content_view(draw_ctx);
}

static void redraw_view(efb_draw_context *draw_ctx)
{
    const int selected = (draw_ctx->wnd_menu != NULL) ? item_index(current_item(draw_ctx->main_menu)) : FIRST_MENU_INDEX;

    destroy_menu(draw_ctx);
    create_menu(draw_ctx);
    set_current_item(draw_ctx->main_menu, draw_ctx->menu_items[selected]);

    clear();
    attron(COLOR_PAIR(2));
    mvprintw(LINES - 1, 0, "Menu: KeyUp / KeyDown / PgUp / PgDown / Home / End; Content: k (UP) / j (DOWN); Exit: q");
    attroff(COLOR_PAIR(2));

    refresh();
    wrefresh(draw_ctx->wnd_menu);

    redraw_content_view(draw_ctx);
}

static void process_key_press(efb_draw_context *draw_ctx, const int pressed_key)
{
    menu_driver(draw_ctx->main_menu, pressed_key);
    display_menu_item_content(draw_ctx, item_index(current_item(draw_ctx->main_menu)));
    wrefresh(draw_ctx->wnd_menu);
}

void efb_draw_view(item_data *it_data, const int menu_items_count)
{
    efb_draw_context efb_draw_ctx;
    init_view(&efb_draw_ctx, it_data, menu_items_count);
    display_menu_item_content(&efb_draw_ctx, FIRST_MENU_INDEX);
    redraw_view(&efb_draw_ctx);

    int ch_key;

    while((ch_key = wgetch(stdscr)) != 'q')
    {
        switch(ch_key)
        {
            case 'k': // scroll the menu item content
                if (efb_draw_ctx.content_top_row > 0)
                {
                    efb_draw_ctx.content_top_row--;
                }
                redraw_content_view(&efb_draw_ctx);
                break;
            case 'j': // scroll the menu item content
                if (efb_draw_ctx.content_top_row < (efb_draw_ctx.content_row_count - CONTENT_HEIGHT))
                {
                    efb_draw_ctx.content_top_row++;
                }
                redraw_content_view(&efb_draw_ctx);
                break;
            case 'g': // jump to the first line
            {
                const int last = efb_draw_ctx.content_row_count - CONTENT_HEIGHT;
                efb_draw_ctx.content_top_row = 0;
                redraw_content_view(&efb_draw_ctx);
                break;
            }
            case 'G': // jump to the end
            {
                const int last = efb_draw_ctx.content_row_count - CONTENT_HEIGHT;
                efb_draw_ctx.content_top_row = last > 0 ? last : 0;
                redraw_content_view(&efb_draw_ctx);
                break;
            }
            case KEY_DOWN:
                process_key_press(&efb_draw_ctx, REQ_DOWN_ITEM);
                break;
            case KEY_UP:
                process_key_press(&efb_draw_ctx, REQ_UP_ITEM);
                break;
            case KEY_NPAGE:
                process_key_press(&efb_draw_ctx, REQ_SCR_DPAGE);
                break;
            case KEY_PPAGE:
                process_key_press(&efb_draw_ctx, REQ_SCR_UPAGE);
                break;
            case KEY_HOME:
                process_key_press(&efb_draw_ctx, REQ_FIRST_ITEM);
                break;
            case KEY_END:
                process_key_press(&efb_draw_ctx, REQ_LAST_ITEM);
                break;
            case KEY_RESIZE:
                redraw_view(&efb_draw_ctx);
                break;
		}

        refresh();
	}

    destroy_menu(&efb_draw_ctx);
    destroy_content_view(&efb_draw_ctx);

    endwin();
}
