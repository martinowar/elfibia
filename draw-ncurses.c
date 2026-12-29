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

#define KEY_TAB '\t'
#define KEY_ESCAPE 27
#define WHEEL_LINES 3
#define SCROLL_COLUMNS 8

typedef enum
{
    FOCUS_MENU,
    FOCUS_CONTENT
} efb_focus;

typedef enum
{
    DRAG_NONE,
    DRAG_VERTICAL,
    DRAG_HORIZONTAL
} efb_drag;

// Terminals report the pointer movement while a button is held only in this mode
#define ENABLE_DRAG_REPORTS "\033[?1002h"
#define DISABLE_DRAG_REPORTS "\033[?1002l"

typedef struct
{
    efb_focus focus;
    int menu_items_count;
    int content_top_row;
    int content_row_count;
    int content_left_column;
    int content_width;
    efb_drag drag;
    int drag_grab; // distance from the thumb start to the pointer
    bool hex_view;
    item_data *it_data;
    WINDOW *wnd_menu;
    ITEM **menu_items;
    MENU *main_menu;
    WINDOW *wnd_content_box;
    WINDOW *wnd_content;
    const char *content;
    const char *file_name;
} efb_draw_context;

static void init_view(efb_draw_context *draw_ctx, item_data *it_data, const int menu_items_count)
{
    draw_ctx->it_data = it_data;
    draw_ctx->focus = FOCUS_MENU;
    draw_ctx->menu_items_count = menu_items_count;
    initscr();

    // Scrolling a region moves whole terminal rows, including the menu, which
    // then has to be painted again. Without this capability ncurses only
    // rewrites the characters which have changed.
    change_scroll_region = NULL;
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    mousemask(BUTTON1_PRESSED | BUTTON1_RELEASED | BUTTON4_PRESSED | BUTTON5_PRESSED | REPORT_MOUSE_POSITION, NULL);
    mouseinterval(0);
    putp(ENABLE_DRAG_REPORTS);
    fflush(stdout);

    start_color();
    init_pair(1, COLOR_WHITE, COLOR_BLACK);
    init_pair(2, COLOR_WHITE, COLOR_RED);
    init_pair(3, COLOR_WHITE, COLOR_GREEN);

    draw_ctx->wnd_menu = NULL;
    draw_ctx->menu_items = NULL;
    draw_ctx->wnd_content_box = NULL;
    draw_ctx->wnd_content = NULL;
    draw_ctx->content = "";
    draw_ctx->content_top_row = 0;
    draw_ctx->content_row_count = 0;
    draw_ctx->content_left_column = 0;
    draw_ctx->content_width = 0;
    draw_ctx->drag = DRAG_NONE;
    draw_ctx->drag_grab = 0;
    draw_ctx->hex_view = false;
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

static void draw_border(WINDOW *wnd, const bool focused)
{
    if (focused)
    {
        wattron(wnd, COLOR_PAIR(3));
    }

    box(wnd, 0, 0);
    wattroff(wnd, COLOR_PAIR(1));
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
    draw_border(draw_ctx->wnd_menu, draw_ctx->focus == FOCUS_MENU);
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

static void draw_status_line(efb_draw_context *draw_ctx)
{
    const int total = draw_ctx->content_row_count;
    const int first = (total > 0) ? draw_ctx->content_top_row + 1 : 0;
    int last = draw_ctx->content_top_row + CONTENT_HEIGHT;
    if (last > total)
    {
        last = total;
    }

    char status[512];
    snprintf(status, sizeof(status), "F1: Help | %s | Lines %d-%d of %d | %s view",
             draw_ctx->file_name, first, last, total, draw_ctx->hex_view ? "Hex" : "Decoded");

    attron(COLOR_PAIR(2));
    move(LINES - 1, 0);
    clrtoeol();
    addnstr(status, COLS);
    attroff(COLOR_PAIR(2));
}

// Position and size of the scrollbar thumb on a track as long as the view
static void get_thumb(const int total, const int view, const int offset, int *start, int *size)
{
    *size = (int)((long)view * view / total);
    if (*size < 1)
    {
        *size = 1;
    }

    *start = (int)((long)offset * (view - *size) / (total - view));
}

// The scrollbar is drawn over the bottom border, only if some line is too long
static void draw_horizontal_scrollbar(efb_draw_context *draw_ctx)
{
    if ((CONTENT_WIDTH <= 0) || (draw_ctx->content_width <= CONTENT_WIDTH))
    {
        return;
    }

    int start;
    int size;
    get_thumb(draw_ctx->content_width, CONTENT_WIDTH, draw_ctx->content_left_column, &start, &size);
    mvwhline(draw_ctx->wnd_content_box, CONTENT_BOX_HEIGHT - 1, CONTENT_INDENT + start, ACS_CKBOARD, size);
}

// The scrollbar is drawn over the right border, only if not all lines fit
static void draw_vertical_scrollbar(efb_draw_context *draw_ctx)
{
    if ((CONTENT_HEIGHT <= 0) || (draw_ctx->content_row_count <= CONTENT_HEIGHT))
    {
        return;
    }

    int start;
    int size;
    get_thumb(draw_ctx->content_row_count, CONTENT_HEIGHT, draw_ctx->content_top_row, &start, &size);
    mvwvline(draw_ctx->wnd_content_box, CONTENT_INDENT + start, CONTENT_BOX_WIDTH - 1, ACS_CKBOARD, size);
}

static void redraw_content_view(efb_draw_context *draw_ctx)
{
    destroy_content_view(draw_ctx);

    draw_ctx->wnd_content_box = newwin(CONTENT_BOX_HEIGHT, CONTENT_BOX_WIDTH, CONTENT_BOX_FIRST_ROW, CONTENT_BOX_FIRST_COLUMN);
    draw_border(draw_ctx->wnd_content_box, draw_ctx->focus == FOCUS_CONTENT);

    // a wider terminal may need less scrolling than before
    if (draw_ctx->content_left_column > draw_ctx->content_width - CONTENT_WIDTH)
    {
        draw_ctx->content_left_column = draw_ctx->content_width - CONTENT_WIDTH;
    }
    if (draw_ctx->content_left_column < 0)
    {
        draw_ctx->content_left_column = 0;
    }
    // the same for a taller terminal
    if (draw_ctx->content_top_row > draw_ctx->content_row_count - CONTENT_HEIGHT)
    {
        draw_ctx->content_top_row = draw_ctx->content_row_count - CONTENT_HEIGHT;
    }
    if (draw_ctx->content_top_row < 0)
    {
        draw_ctx->content_top_row = 0;
    }

    draw_horizontal_scrollbar(draw_ctx);
    draw_vertical_scrollbar(draw_ctx);

    draw_ctx->wnd_content = derwin(draw_ctx->wnd_content_box, CONTENT_HEIGHT, CONTENT_WIDTH, CONTENT_INDENT, CONTENT_INDENT);
    wbkgd(draw_ctx->wnd_content, (chtype) (' ' | COLOR_PAIR(1)));

    const char *line = draw_ctx->content;
    for (int row = 0; row < draw_ctx->content_top_row; row++)
    {
        line = next_line(line);
    }

    // only the visible part is drawn
    for (int row = 0; row < CONTENT_HEIGHT && *line != '\0'; row++)
    {
        const int len = (int)strcspn(line, "\n");
        const int visible = len - draw_ctx->content_left_column;
        if (visible > 0)
        {
            mvwaddnstr(draw_ctx->wnd_content, row, 0, line + draw_ctx->content_left_column,
                       visible < CONTENT_WIDTH ? visible : CONTENT_WIDTH);
        }
        line = next_line(line);
    }

    draw_status_line(draw_ctx);
    wnoutrefresh(stdscr);
    wnoutrefresh(draw_ctx->wnd_content_box);
    doupdate();
}

static void display_menu_item_content(efb_draw_context *draw_ctx, const int item_idx)
{
    draw_ctx->content = efb_get_menu_item_content(item_idx, draw_ctx->hex_view);
    draw_ctx->content_top_row = 0;
    draw_ctx->content_row_count = 0;
    draw_ctx->content_left_column = 0;
    draw_ctx->content_width = 0;

    for (const char *line = draw_ctx->content; *line != '\0'; line = next_line(line))
    {
        draw_ctx->content_row_count++;

        const int len = (int)strcspn(line, "\n");
        if (len > draw_ctx->content_width)
        {
            draw_ctx->content_width = len;
        }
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

// Move the content so that the given line is on top, within the limits
static void scroll_content_to(efb_draw_context *draw_ctx, int top_row)
{
    const int last = draw_ctx->content_row_count - CONTENT_HEIGHT;

    if (top_row > last)
    {
        top_row = last;
    }

    if (top_row < 0)
    {
        top_row = 0;
    }

    draw_ctx->content_top_row = top_row;
    redraw_content_view(draw_ctx);
}

// The limits are applied when the content is redrawn
static void scroll_content_sideways(efb_draw_context *draw_ctx, const int shift)
{
    draw_ctx->content_left_column += shift;
    redraw_content_view(draw_ctx);
}

// Apply a navigation key to the window which has the focus
static void navigate(efb_draw_context *draw_ctx, const int menu_request, const int content_row)
{
    if (draw_ctx->focus == FOCUS_MENU)
    {
        process_key_press(draw_ctx, menu_request);
    }
    else
    {
        scroll_content_to(draw_ctx, content_row);
    }
}

static void set_focus(efb_draw_context *draw_ctx, const efb_focus focus)
{
    if (draw_ctx->focus == focus)
    {
        return;
    }

    draw_ctx->focus = focus;

    draw_border(draw_ctx->wnd_menu, focus == FOCUS_MENU);
    wrefresh(draw_ctx->wnd_menu);
    redraw_content_view(draw_ctx);
}

static void toggle_focus(efb_draw_context *draw_ctx)
{
    set_focus(draw_ctx, (draw_ctx->focus == FOCUS_MENU) ? FOCUS_CONTENT : FOCUS_MENU);
}

// Make the menu item under the pointer the current one
static void select_menu_item_at(efb_draw_context *draw_ctx, int row, int column)
{
    // fails for a click outside the items area, for example on the border
    if (!wmouse_trafo(menu_sub(draw_ctx->main_menu), &row, &column, FALSE))
    {
        return;
    }

    // the menu may be scrolled, so the first visible item is not always 0
    const int item_idx = top_row(draw_ctx->main_menu) + row;

    if ((item_idx >= draw_ctx->menu_items_count) || (item_idx == item_index(current_item(draw_ctx->main_menu))))
    {
        return;
    }

    set_current_item(draw_ctx->main_menu, draw_ctx->menu_items[item_idx]);
    display_menu_item_content(draw_ctx, item_idx);
    wrefresh(draw_ctx->wnd_menu);
}

// Scroll so that the thumb follows the pointer, which is a position on the track
static void drag_scrollbar(efb_draw_context *draw_ctx, const int row, const int column)
{
    const bool vertical = (draw_ctx->drag == DRAG_VERTICAL);
    const int total = vertical ? draw_ctx->content_row_count : draw_ctx->content_width;
    const int view = vertical ? CONTENT_HEIGHT : CONTENT_WIDTH;
    const int pointer = vertical ? row - CONTENT_FIRST_ROW : column - CONTENT_FIRST_COLUMN;

    // the terminal may have been resized during the drag
    if (total <= view)
    {
        return;
    }

    int start;
    int size;
    get_thumb(total, view, 0, &start, &size);
    if (view <= size)
    {
        return;
    }

    int thumb = pointer - draw_ctx->drag_grab;
    if (thumb < 0)
    {
        thumb = 0;
    }
    if (thumb > view - size)
    {
        thumb = view - size;
    }

    // rounded up, so that the thumb is drawn exactly where it was dragged to
    const int offset = (int)(((long)thumb * (total - view) + view - size - 1) / (view - size));

    if (vertical)
    {
        scroll_content_to(draw_ctx, offset);
    }
    else
    {
        draw_ctx->content_left_column = offset;
        redraw_content_view(draw_ctx);
    }
}

// Return true if the button was pressed on a visible scrollbar
static bool press_scrollbar(efb_draw_context *draw_ctx, const int row, const int column)
{
    const int track_row = row - CONTENT_FIRST_ROW;
    const int track_column = column - CONTENT_FIRST_COLUMN;
    int pointer;
    int total;
    int view;
    int offset;

    if ((column == COLS - 1) && (track_row >= 0) && (track_row < CONTENT_HEIGHT))
    {
        draw_ctx->drag = DRAG_VERTICAL;
        pointer = track_row;
        total = draw_ctx->content_row_count;
        view = CONTENT_HEIGHT;
        offset = draw_ctx->content_top_row;
    }
    else if ((row == CONTENT_BOX_HEIGHT - 1) && (track_column >= 0) && (track_column < CONTENT_WIDTH))
    {
        draw_ctx->drag = DRAG_HORIZONTAL;
        pointer = track_column;
        total = draw_ctx->content_width;
        view = CONTENT_WIDTH;
        offset = draw_ctx->content_left_column;
    }
    else
    {
        return false;
    }

    // there is no scrollbar if everything fits
    if (total <= view)
    {
        draw_ctx->drag = DRAG_NONE;
        return false;
    }

    int start;
    int size;
    get_thumb(total, view, offset, &start, &size);

    if ((pointer >= start) && (pointer < start + size))
    {
        // grabbing the thumb does not move the content
        draw_ctx->drag_grab = pointer - start;
    }
    else
    {
        // a click elsewhere centers the thumb on the pointer
        draw_ctx->drag_grab = size / 2;
        drag_scrollbar(draw_ctx, row, column);
    }

    return true;
}

// The mouse acts on the window under the pointer
static void process_mouse(efb_draw_context *draw_ctx)
{
    MEVENT event;
    if (getmouse(&event) != OK)
    {
        return;
    }

    if (draw_ctx->drag != DRAG_NONE)
    {
        if (event.bstate & BUTTON1_RELEASED)
        {
            drag_scrollbar(draw_ctx, event.y, event.x);
            draw_ctx->drag = DRAG_NONE;
            return;
        }

        // the drag goes on wherever the pointer is, even outside the scrollbar
        if (!(event.bstate & (BUTTON4_PRESSED | BUTTON5_PRESSED)))
        {
            // movement is reported as a position or as a repeated press
            drag_scrollbar(draw_ctx, event.y, event.x);
            return;
        }

        // a wheel event means that the release got lost
        draw_ctx->drag = DRAG_NONE;
    }

    // ignore the status line
    if (event.y >= LINES - STATUS_LINE_HEIGHT)
    {
        return;
    }

    const bool over_content = (event.x >= CONTENT_BOX_FIRST_COLUMN);

    if (event.bstate & BUTTON1_PRESSED)
    {
        set_focus(draw_ctx, over_content ? FOCUS_CONTENT : FOCUS_MENU);

        if (over_content)
        {
            press_scrollbar(draw_ctx, event.y, event.x);
        }
        else
        {
            select_menu_item_at(draw_ctx, event.y, event.x);
        }
        return;
    }

    int direction = 0;
    if (event.bstate & BUTTON4_PRESSED)
    {
        direction = -1; // wheel up
    }
    else if (event.bstate & BUTTON5_PRESSED)
    {
        direction = 1; // wheel down
    }

    if (direction == 0)
    {
        return;
    }

    if (over_content)
    {
        scroll_content_to(draw_ctx, draw_ctx->content_top_row + direction * WHEEL_LINES);
    }
    else
    {
        process_key_press(draw_ctx, direction < 0 ? REQ_UP_ITEM : REQ_DOWN_ITEM);
    }
}

static const char * const help_lines[] = {
    "Tab              Switch between menu and content",
    "Up / Down        Move in the focused window",
    "PgUp / PgDown    Move one page",
    "Home / End       Go to the first / last entry",
    "j / k            Scroll the content down / up",
    "g / G            Go to the content start / end",
    "h / l            Scroll the content left / right",
    "Left / Right     Same, when the content is focused",
    "x                Switch between decoded and hex",
    "Left click       Focus a window, select an item",
    "Mouse wheel      Scroll",
    "Scrollbar        Click to jump, drag to scroll",
    "q                Quit",
    "",
    "F1, ?, Esc       Close this help",
};

#define HELP_LINE_COUNT ((int)(sizeof(help_lines) / sizeof(help_lines[0])))
#define HELP_WIDTH 56
#define HELP_HEIGHT (HELP_LINE_COUNT + 2 * BORDER)

// Create the help window centered on the screen, cut to fit small terminals
static WINDOW * create_help_window(void)
{
    const int height = (HELP_HEIGHT < LINES) ? HELP_HEIGHT : LINES;
    const int width = (HELP_WIDTH < COLS) ? HELP_WIDTH : COLS;
    WINDOW *wnd = newwin(height, width, (LINES - height) / 2, (COLS - width) / 2);

    keypad(wnd, TRUE);
    wbkgd(wnd, (chtype) (' ' | COLOR_PAIR(1)));

    for (int row = 0; row < HELP_LINE_COUNT && row < height - 2 * BORDER; row++)
    {
        mvwaddnstr(wnd, row + BORDER, BORDER + 1, help_lines[row], width - 2 * BORDER - 1);
    }

    box(wnd, 0, 0);
    mvwprintw(wnd, 0, 2, " elfibia %s ", ELFIBIA_VERSION);
    wrefresh(wnd);

    return wnd;
}

// The help is modal: all other input is ignored until it is closed
static void show_help(efb_draw_context *draw_ctx)
{
    WINDOW *wnd = create_help_window();
    int ch_key;

    while (((ch_key = wgetch(wnd)) != KEY_F(1)) && (ch_key != '?') && (ch_key != KEY_ESCAPE) && (ch_key != 'q'))
    {
        if (ch_key == KEY_MOUSE)
        {
            MEVENT event;
            getmouse(&event); // drop the event
        }
        else if (ch_key == KEY_RESIZE)
        {
            delwin(wnd);
            redraw_view(draw_ctx);
            wnd = create_help_window();
        }
    }

    delwin(wnd);

    // repaint what the help window has covered
    touchwin(stdscr);
    wnoutrefresh(stdscr);
    touchwin(draw_ctx->wnd_menu);
    wnoutrefresh(draw_ctx->wnd_menu);
    redraw_content_view(draw_ctx);
}

void efb_draw_view(item_data *it_data, const int menu_items_count, const char *file_path)
{
    efb_draw_context efb_draw_ctx;
    init_view(&efb_draw_ctx, it_data, menu_items_count);

    const char *slash = strrchr(file_path, '/');
    efb_draw_ctx.file_name = (slash != NULL) ? slash + 1 : file_path;
    display_menu_item_content(&efb_draw_ctx, FIRST_MENU_INDEX);
    redraw_view(&efb_draw_ctx);

    int ch_key;

    while((ch_key = wgetch(stdscr)) != 'q')
    {
        switch(ch_key)
        {
            case 'x': // switch between the decoded and the hex view
                efb_draw_ctx.hex_view = !efb_draw_ctx.hex_view;
                display_menu_item_content(&efb_draw_ctx, item_index(current_item(efb_draw_ctx.main_menu)));
                break;
            case KEY_F(1):
            case '?': // some terminals keep F1 for their own help
                show_help(&efb_draw_ctx);
                break;
            case KEY_TAB:
                toggle_focus(&efb_draw_ctx);
                break;
            case 'k': // scroll the content, whichever window has the focus
                scroll_content_to(&efb_draw_ctx, efb_draw_ctx.content_top_row - 1);
                break;
            case 'j':
                scroll_content_to(&efb_draw_ctx, efb_draw_ctx.content_top_row + 1);
                break;
            case 'g': // jump to the first line
                scroll_content_to(&efb_draw_ctx, 0);
                break;
            case 'G': // jump to the end
                scroll_content_to(&efb_draw_ctx, efb_draw_ctx.content_row_count);
                break;
            case KEY_DOWN:
                navigate(&efb_draw_ctx, REQ_DOWN_ITEM, efb_draw_ctx.content_top_row + 1);
                break;
            case KEY_UP:
                navigate(&efb_draw_ctx, REQ_UP_ITEM, efb_draw_ctx.content_top_row - 1);
                break;
            case 'h': // scroll the content sideways
                scroll_content_sideways(&efb_draw_ctx, -SCROLL_COLUMNS);
                break;
            case 'l':
                scroll_content_sideways(&efb_draw_ctx, SCROLL_COLUMNS);
                break;
            case KEY_LEFT:
                if (efb_draw_ctx.focus == FOCUS_CONTENT)
                {
                    scroll_content_sideways(&efb_draw_ctx, -SCROLL_COLUMNS);
                }
                break;
            case KEY_RIGHT:
                if (efb_draw_ctx.focus == FOCUS_CONTENT)
                {
                    scroll_content_sideways(&efb_draw_ctx, SCROLL_COLUMNS);
                }
                break;
            case KEY_NPAGE:
                navigate(&efb_draw_ctx, REQ_SCR_DPAGE, efb_draw_ctx.content_top_row + CONTENT_HEIGHT);
                break;
            case KEY_PPAGE:
                navigate(&efb_draw_ctx, REQ_SCR_UPAGE, efb_draw_ctx.content_top_row - CONTENT_HEIGHT);
                break;
            case KEY_HOME:
                navigate(&efb_draw_ctx, REQ_FIRST_ITEM, 0);
                break;
            case KEY_END:
                navigate(&efb_draw_ctx, REQ_LAST_ITEM, efb_draw_ctx.content_row_count);
                break;
            case KEY_MOUSE:
                process_mouse(&efb_draw_ctx);
                break;
            case KEY_RESIZE:
                redraw_view(&efb_draw_ctx);
                break;
		}

        refresh();
	}

    destroy_menu(&efb_draw_ctx);
    destroy_content_view(&efb_draw_ctx);

    putp(DISABLE_DRAG_REPORTS);
    fflush(stdout);
    endwin();
}
