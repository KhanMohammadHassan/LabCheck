#include "ui.h"

#include <errno.h>
#include <ncurses.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

enum {
    PAIR_NONE = 0,
    PAIR_PASS = 1,
    PAIR_ERR = 2,
    PAIR_WARN = 3,
    PAIR_ACCENT = 4,
    PAIR_DIM = 5
};

enum {
    INTRO_FRAMES = 14,
    INTRO_FRAME_NS = 45000000L
};

struct UiContext {
    bool initialized;
    bool has_colors;
    bool intro_played;
};

typedef struct {
    char **lines;
    int *kinds; /* 0 = normal, 1 = section banner, 2 = muted/rule */
    size_t count;
    size_t cap;
} LineVec;

typedef struct {
    bool is_header;
    size_t challenge_idx;
    char text[128];
} ListRow;

static chtype ui_attr(const UiContext *ui, int pair_id, chtype attrs)
{
    if (ui != NULL && ui->has_colors && pair_id > 0) {
        return (chtype)COLOR_PAIR(pair_id) | attrs;
    }
    return attrs;
}

static int attempt_status_pair(AttemptStatus status)
{
    switch (status) {
        case ATTEMPT_ACCEPTED:
            return PAIR_PASS;
        case ATTEMPT_PARTIAL:
            return PAIR_WARN;
        case ATTEMPT_COMPILE_ERROR:
        case ATTEMPT_FAILED:
        case ATTEMPT_INFRA_ERROR:
            return PAIR_ERR;
        default:
            return PAIR_DIM;
    }
}

static int test_status_pair(TestStatus status)
{
    switch (status) {
        case TEST_PASS:
            return PAIR_PASS;
        case TEST_WRONG_ANSWER:
        case TEST_RUNTIME_ERROR:
        case TEST_TIME_LIMIT_EXCEEDED:
        case TEST_OUTPUT_LIMIT_EXCEEDED:
        case TEST_FILE_OUTPUT_MISMATCH:
        case TEST_INFRA_ERROR:
            return PAIR_ERR;
        default:
            return PAIR_DIM;
    }
}

static void line_vec_free(LineVec *lv)
{
    if (lv == NULL) {
        return;
    }
    for (size_t i = 0; i < lv->count; i++) {
        free(lv->lines[i]);
    }
    free(lv->lines);
    free(lv->kinds);
    lv->lines = NULL;
    lv->kinds = NULL;
    lv->count = 0;
    lv->cap = 0;
}

static int line_vec_push_kind(LineVec *lv, const char *s, int kind)
{
    size_t len = (s != NULL) ? strlen(s) : 0;
    char *copy;

    if (lv->count == lv->cap) {
        size_t new_cap = (lv->cap == 0) ? 32U : lv->cap * 2U;
        char **grown = realloc(lv->lines, new_cap * sizeof(char *));
        int *grown_kinds = NULL;
        if (grown == NULL) {
            return -1;
        }
        lv->lines = grown;
        grown_kinds = realloc(lv->kinds, new_cap * sizeof(int));
        if (grown_kinds == NULL) {
            return -1;
        }
        lv->kinds = grown_kinds;
        lv->cap = new_cap;
    }
    copy = malloc(len + 1U);
    if (copy == NULL) {
        return -1;
    }
    if (len > 0) {
        memcpy(copy, s, len);
    }
    copy[len] = '\0';
    lv->lines[lv->count] = copy;
    lv->kinds[lv->count] = kind;
    lv->count++;
    return 0;
}

/*
 * Convert one line segment (no embedded '\n') into pure printable 7-bit ASCII.
 * Normalizes common UTF-8 punctuation (em/en dashes, smart quotes, bullets,
 * arrows, comparisons, NBSP), expands tabs to 4 spaces, and replaces other
 * multi-byte UTF-8 runes cleanly without splitting byte sequences.
 */
static char *sanitize_segment_to_ascii(const char *src, size_t seg_len)
{
    size_t max_out = seg_len * 4U + 1U;
    char *out = malloc(max_out);
    size_t i = 0;
    size_t o = 0;

    if (out == NULL) {
        return NULL;
    }

    while (i < seg_len) {
        unsigned char b = (unsigned char)src[i];

        if (b < 0x80U) {
            if (b == '\t') {
                for (int k = 0; k < 4; k++) {
                    out[o++] = ' ';
                }
            } else if (b >= 0x20U && b != 0x7FU) {
                out[o++] = (char)b;
            }
            i++;
            continue;
        }

        /* Common 2-byte UTF-8 */
        if (b == 0xC2U && i + 1U < seg_len && (unsigned char)src[i + 1U] == 0xA0U) {
            out[o++] = ' ';
            i += 2U;
            continue;
        }

        /* Common 3-byte UTF-8 punctuation and symbols */
        if (b == 0xE2U && i + 2U < seg_len) {
            unsigned char b1 = (unsigned char)src[i + 1U];
            unsigned char b2 = (unsigned char)src[i + 2U];

            if (b1 == 0x80U) {
                if (b2 == 0x94U) { /* em-dash */
                    out[o++] = '-';
                    out[o++] = '-';
                    i += 3U;
                    continue;
                }
                if (b2 == 0x93U) { /* en-dash */
                    out[o++] = '-';
                    i += 3U;
                    continue;
                }
                if (b2 == 0x98U || b2 == 0x99U) { /* single curly quotes */
                    out[o++] = '\'';
                    i += 3U;
                    continue;
                }
                if (b2 == 0x9CU || b2 == 0x9DU) { /* double curly quotes */
                    out[o++] = '"';
                    i += 3U;
                    continue;
                }
                if (b2 == 0xA2U) { /* bullet */
                    out[o++] = '*';
                    i += 3U;
                    continue;
                }
                if (b2 == 0xA6U) { /* ellipsis */
                    out[o++] = '.';
                    out[o++] = '.';
                    out[o++] = '.';
                    i += 3U;
                    continue;
                }
            } else if (b1 == 0x86U && b2 == 0x92U) { /* right arrow */
                out[o++] = '-';
                out[o++] = '>';
                i += 3U;
                continue;
            } else if (b1 == 0x89U) {
                if (b2 == 0xA4U) { /* <= */
                    out[o++] = '<';
                    out[o++] = '=';
                    i += 3U;
                    continue;
                }
                if (b2 == 0xA5U) { /* >= */
                    out[o++] = '>';
                    out[o++] = '=';
                    i += 3U;
                    continue;
                }
                if (b2 == 0xA0U) { /* != */
                    out[o++] = '!';
                    out[o++] = '=';
                    i += 3U;
                    continue;
                }
            }
        }

        /* Skip remaining UTF-8 lead/continuation rune cleanly as '?' */
        if ((b & 0xE0U) == 0xC0U && i + 1U < seg_len) {
            i += 2U;
        } else if ((b & 0xF0U) == 0xE0U && i + 2U < seg_len) {
            i += 3U;
        } else if ((b & 0xF8U) == 0xF0U && i + 3U < seg_len) {
            i += 4U;
        } else {
            i += 1U;
        }
        out[o++] = '?';
    }

    out[o] = '\0';
    return out;
}

static void sanitize_inline_ascii(const char *src, char *dst, size_t dst_size)
{
    char *clean;
    size_t len;

    if (dst == NULL || dst_size == 0) {
        return;
    }
    dst[0] = '\0';
    if (src == NULL || src[0] == '\0') {
        return;
    }
    clean = sanitize_segment_to_ascii(src, strlen(src));
    if (clean == NULL) {
        return;
    }
    len = strlen(clean);
    if (len >= dst_size) {
        len = dst_size - 1U;
    }
    memcpy(dst, clean, len);
    dst[len] = '\0';
    free(clean);
}

static void truncate_with_dots(const char *src, size_t max_chars, char *dst, size_t dst_size)
{
    char clean[256];
    size_t len;

    if (dst == NULL || dst_size == 0) {
        return;
    }
    dst[0] = '\0';
    if (max_chars == 0) {
        return;
    }
    sanitize_inline_ascii(src, clean, sizeof(clean));
    len = strlen(clean);
    if (max_chars >= dst_size) {
        max_chars = dst_size - 1U;
    }
    if (len <= max_chars) {
        memcpy(dst, clean, len + 1U);
        return;
    }
    if (max_chars <= 2U) {
        memcpy(dst, clean, max_chars);
        dst[max_chars] = '\0';
        return;
    }
    memcpy(dst, clean, max_chars - 2U);
    dst[max_chars - 2U] = '.';
    dst[max_chars - 1U] = '.';
    dst[max_chars] = '\0';
}

static int line_vec_push_wrapped_kind(LineVec *lv, const char *text, int max_width, int kind)
{
    const char *p;
    int width = (max_width > 8) ? max_width : 8;

    if (text == NULL || text[0] == '\0') {
        return line_vec_push_kind(lv, "(none)", kind);
    }

    p = text;
    while (*p != '\0') {
        const char *nl = strchr(p, '\n');
        size_t raw_len = (nl != NULL) ? (size_t)(nl - p) : strlen(p);
        char *clean;
        size_t clean_len;

        if (raw_len > 0 && p[raw_len - 1U] == '\r') {
            raw_len--;
        }

        clean = sanitize_segment_to_ascii(p, raw_len);
        if (clean == NULL) {
            return -1;
        }
        clean_len = strlen(clean);

        if (clean_len == 0) {
            free(clean);
            if (line_vec_push_kind(lv, "", kind) != 0) {
                return -1;
            }
        } else {
            size_t off = 0;
            while (off < clean_len) {
                size_t chunk = clean_len - off;
                char *slice;
                if (chunk > (size_t)width) {
                    size_t split = (size_t)width;
                    while (split > 0 && clean[off + split] != ' ') {
                        split--;
                    }
                    if (split > (size_t)(width / 3)) {
                        chunk = split;
                    } else {
                        chunk = (size_t)width;
                    }
                }
                slice = malloc(chunk + 1U);
                if (slice == NULL) {
                    free(clean);
                    return -1;
                }
                memcpy(slice, clean + off, chunk);
                slice[chunk] = '\0';
                if (line_vec_push_kind(lv, slice, kind) != 0) {
                    free(slice);
                    free(clean);
                    return -1;
                }
                free(slice);
                off += chunk;
                while (off < clean_len && clean[off] == ' ') {
                    off++;
                }
            }
            free(clean);
        }

        if (nl == NULL) {
            break;
        }
        p = nl + 1;
    }
    return 0;
}

static int push_section_banner(LineVec *lv, const char *label, int width)
{
    char buf[256];
    int target_w = (width > 16) ? width : 16;
    int pos;

    if (target_w >= (int)sizeof(buf)) {
        target_w = (int)sizeof(buf) - 1;
    }
    pos = snprintf(buf, sizeof(buf), "+--[ %s ]", label);
    if (pos < 0) {
        return -1;
    }
    while (pos < target_w - 1) {
        buf[pos++] = '-';
    }
    if (pos < target_w) {
        buf[pos++] = '+';
    }
    buf[pos] = '\0';
    return line_vec_push_kind(lv, buf, 1);
}

static void draw_clipped_line(int row, int col, int max_cols, const char *text, chtype attrs)
{
    int avail = max_cols - col;
    if (row < 0 || col < 0 || avail <= 0 || text == NULL) {
        return;
    }
    if (attrs != A_NORMAL) {
        attron((attr_t)attrs);
    }
    mvaddnstr(row, col, text, avail);
    if (attrs != A_NORMAL) {
        attroff((attr_t)attrs);
    }
}

static void draw_header_and_footer(const UiContext *ui,
                                   int rows,
                                   int cols,
                                   const char *left_title,
                                   const char *right_badge,
                                   chtype right_attrs,
                                   const char *footer)
{
    int rlen = (right_badge != NULL) ? (int)strlen(right_badge) : 0;
    chtype bar_attr = A_REVERSE | A_BOLD;

    attron((attr_t)bar_attr);
    mvhline(0, 0, ' ', cols);
    if (left_title != NULL) {
        int max_l = (cols > rlen + 4) ? (cols - rlen - 3) : (cols - 2);
        if (max_l > 0) {
            mvaddnstr(0, 1, left_title, max_l);
        }
    }
    attroff((attr_t)bar_attr);

    if (right_badge != NULL && rlen > 0 && cols > rlen + 2) {
        chtype rattr = (right_attrs != A_NORMAL)
                           ? right_attrs
                           : ui_attr(ui, PAIR_ACCENT, A_REVERSE | A_BOLD);
        attron((attr_t)rattr);
        mvaddnstr(0, cols - rlen - 1, right_badge, rlen);
        attroff((attr_t)rattr);
    }

    if (rows >= 2) {
        chtype f_attr = ui_attr(ui, PAIR_DIM, A_REVERSE);
        attron((attr_t)f_attr);
        mvhline(rows - 1, 0, ' ', cols);
        if (footer != NULL) {
            mvaddnstr(rows - 1, 1, footer, (cols > 2) ? (cols - 2) : cols);
        }
        attroff((attr_t)f_attr);
    }
}

static void draw_segmented_meter(const UiContext *ui,
                                 int row,
                                 int col,
                                 int inner_segs,
                                 double ratio,
                                 int fill_pair)
{
    int filled;

    if (inner_segs < 4) {
        inner_segs = 4;
    }
    if (ratio < 0.0) {
        ratio = 0.0;
    } else if (ratio > 1.0) {
        ratio = 1.0;
    }
    filled = (int)((ratio * (double)inner_segs) + 0.5);
    if (filled > inner_segs) {
        filled = inner_segs;
    }
    if (ratio > 0.0 && filled == 0) {
        filled = 1;
    }

    draw_clipped_line(row, col, col + 1, "[", ui_attr(ui, PAIR_DIM, A_DIM));
    for (int i = 0; i < inner_segs; i++) {
        if (i < filled) {
            draw_clipped_line(row, col + 1 + i, col + 2 + i, "|", ui_attr(ui, fill_pair, A_BOLD));
        } else {
            char ch = ((i + 1) % 5 == 0 && i + 1 < inner_segs) ? ':' : '.';
            char s[2] = { ch, '\0' };
            draw_clipped_line(row, col + 1 + i, col + 2 + i, s, ui_attr(ui, PAIR_DIM, A_DIM));
        }
    }
    draw_clipped_line(row, col + 1 + inner_segs, col + 2 + inner_segs, "]", ui_attr(ui, PAIR_DIM, A_DIM));
}

static void draw_split_box_outline(const UiContext *ui,
                                   int top_row,
                                   int total_cols,
                                   int split_x,
                                   const char *left_label,
                                   const char *right_label)
{
    int left_c = 1;
    int right_c = total_cols - 2;
    chtype border_attr = ui_attr(ui, PAIR_DIM, A_DIM);
    chtype title_attr = ui_attr(ui, PAIR_ACCENT, A_BOLD);

    if (right_c - left_c < 20 || split_x <= left_c + 4 || split_x >= right_c - 4) {
        return;
    }

    attron((attr_t)border_attr);
    mvhline(top_row, left_c, '-', right_c - left_c + 1);
    mvhline(top_row + 2, left_c, '-', right_c - left_c + 1);
    mvaddch(top_row, left_c, '+');
    mvaddch(top_row, split_x, '+');
    mvaddch(top_row, right_c, '+');
    mvaddch(top_row + 1, left_c, '|');
    mvaddch(top_row + 1, split_x, '|');
    mvaddch(top_row + 1, right_c, '|');
    mvaddch(top_row + 2, left_c, '+');
    mvaddch(top_row + 2, split_x, '+');
    mvaddch(top_row + 2, right_c, '+');
    attroff((attr_t)border_attr);

    if (left_label != NULL) {
        char lbl[48];
        snprintf(lbl, sizeof(lbl), " %s ", left_label);
        draw_clipped_line(top_row, left_c + 2, split_x - 1, lbl, title_attr);
    }
    if (right_label != NULL) {
        char lbl[48];
        snprintf(lbl, sizeof(lbl), " %s ", right_label);
        draw_clipped_line(top_row, split_x + 2, right_c - 1, lbl, title_attr);
    }
}

/*
 * Enforce minimum 80x24 terminal dimensions. Returns true if terminal is ready,
 * or false if user pressed 'q' to quit while terminal was undersized.
 */
static bool ensure_min_terminal_size(const UiContext *ui, int *out_rows, int *out_cols)
{
    for (;;) {
        int rows = 0;
        int cols = 0;
        getmaxyx(stdscr, rows, cols);
        if (rows >= LABCHECK_MIN_TERM_ROWS && cols >= LABCHECK_MIN_TERM_COLS) {
            *out_rows = rows;
            *out_cols = cols;
            return true;
        }
        erase();
        draw_clipped_line(0, 0, cols, "LabCheck - Terminal Too Small",
                          ui_attr(ui, PAIR_WARN, A_BOLD));
        if (rows > 2) {
            char msg[128];
            snprintf(msg, sizeof(msg),
                     "Current size: %dx%d. Minimum required: %dx%d.",
                     cols, rows, LABCHECK_MIN_TERM_COLS, LABCHECK_MIN_TERM_ROWS);
            draw_clipped_line(2, 0, cols, msg, 0);
        }
        if (rows > 4) {
            draw_clipped_line(4, 0, cols, "Resize terminal window or press 'q' to quit.",
                              ui_attr(ui, PAIR_DIM, A_DIM));
        }
        refresh();
        {
            int ch = getch();
            if (ch == 'q' || ch == 'Q') {
                return false;
            }
        }
    }
}

static const char *comparator_label(ComparatorType comp)
{
    switch (comp) {
        case COMP_EXACT:
            return "exact";
        case COMP_NORM_WS:
            return "norm_ws";
        case COMP_FLOAT_TOL:
            return "float_tol";
        default:
            return "unknown";
    }
}

static const char *output_mode_label(OutputMode mode)
{
    switch (mode) {
        case OUTPUT_MODE_STDOUT:
            return "stdout";
        case OUTPUT_MODE_STDOUT_FILES:
            return "stdout_files";
        default:
            return "unknown";
    }
}

static void draw_intro_frame(const UiContext *ui, int frame, int rows, int cols)
{
    static const char k_ramp[] = " .,:;+=*#%@";
    static const char *const k_wordmark[5] = {
        "#       #   ####   #### #   # #####  #### #   #",
        "#      # #  #   # #     #   # #     #     #  # ",
        "#     ##### ####  #     ##### ####  #     ###  ",
        "#     #   # #   # #     #   # #     #     #  # ",
        "##### #   # ####   #### #   # #####  #### #   #"
    };
    static const char k_subtitle[] = "FE1VSEC1 // C PROGRAMMING ENVIRONMENT";
    static const struct {
        int base_r;
        int base_c;
        int speed;
        char glyph;
    } k_particles[14] = {
        {  5, -18, 1, '.' }, {  7,  19, 1, '*' }, { 10, -21, 2, ':' },
        { 13,  22, 1, '.' }, { 16, -16, 1, '+' }, { 17,  17, 2, '.' },
        {  6, -34, 1, ':' }, { 11,  35, 1, ',' }, { 18, -11, 1, '/' },
        { 18,  12, 1, '\\' }, {  4,  -9, 1, '.' }, {  4,   9, 1, '.' },
        { 15,  -7, 2, ',' }, { 15,   7, 2, ',' }
    };

    const int wm_w = 47;
    const int wm_h = 5;
    const int sub_len = (int)(sizeof(k_subtitle) - 1U);
    int cx = cols / 2;
    int cy = rows / 2;
    int wm_top = cy - 4;
    int wm_left = cx - (wm_w / 2);
    int sub_row = wm_top + wm_h + 2;
    int sub_left = cx - (sub_len / 2);
    int px_l = wm_left - 9;
    int px_r = wm_left + wm_w + 8;

    erase();

    /* Architectural ASCII gate, directional stone shading, threshold ripple, wordmark */
    for (int r = 0; r < rows - 1; r++) {
        for (int c = 0; c < cols; c++) {
            int in_wm = (r >= wm_top && r < wm_top + wm_h &&
                         c >= wm_left && c < wm_left + wm_w);
            int in_sanctuary = (r >= wm_top - 1 && r <= sub_row + 1 &&
                                c >= wm_left - 2 && c < wm_left + wm_w + 2);
            int level = 0;
            chtype attr = ui_attr(ui, PAIR_DIM, A_DIM);
            char ch = ' ';

            if (in_wm) {
                int wr = r - wm_top;
                int wc = c - wm_left;
                if (k_wordmark[wr][wc] == '#') {
                    int dist = (c > cx) ? (c - cx) : (cx - c);
                    if (frame >= 8) {
                        int threshold = (frame - 8) * 14;
                        if (dist <= threshold + 16) {
                            ch = '#';
                            attr = ui_attr(ui, (frame >= 11) ? PAIR_ACCENT : PAIR_NONE, A_BOLD);
                        } else {
                            ch = '%';
                            attr = A_BOLD;
                        }
                    } else if (frame >= 6) {
                        int threshold = (frame - 5) * 9;
                        if (dist <= threshold) {
                            int idx = 4 + ((wr + wc + frame) % 5);
                            ch = k_ramp[idx];
                            attr = (idx >= 7) ? (chtype)A_NORMAL : ui_attr(ui, PAIR_DIM, A_DIM);
                        }
                    }
                    if (ch != ' ') {
                        mvaddch(r, c, (chtype)(unsigned char)ch | attr);
                    }
                }
                continue;
            }

            if (in_sanctuary) {
                continue;
            }

            /* Twin sculpted stone pillars with inward highlight falloff + tapered plinth */
            if (r >= 2 && r <= rows - 2) {
                int flare = (r >= rows - 4) ? 2 : ((r <= 3) ? 1 : 0);
                int inner_l = px_l + 4;
                int outer_l = px_l - (6 + flare);
                int inner_r = px_r - 4;
                int outer_r = px_r + (6 + flare);
                int reveal_row = (rows - 2) - (frame * rows) / 6;
                int d_in = -1;
                int span_w = 10 + flare;

                if (c >= outer_l && c <= inner_l + (flare > 0 ? 1 : 0)) {
                    d_in = (c <= inner_l) ? (inner_l - c) : 0;
                } else if (c >= inner_r - (flare > 0 ? 1 : 0) && c <= outer_r) {
                    d_in = (c >= inner_r) ? (c - inner_r) : 0;
                }

                if (d_in >= 0 && d_in <= span_w) {
                    if (frame >= 2 && (frame >= 6 || r >= reveal_row)) {
                        int shade = 9 - (d_in * 9) / (span_w + 1);
                        int flute = (d_in == 3 && r > 3 && r < rows - 4) ? -2 : 0;
                        int pit = (((unsigned)(r * 29 + c * 53) & 31U) == 7U) ? -2 : 0;
                        level = shade + flute + pit + (r >= rows - 3 ? 1 : 0);
                        if (frame < 5) {
                            level = (level * (frame - 1)) / 4;
                        }
                        if (d_in <= 1 && r >= 4 && r <= rows - 4 && frame >= 6) {
                            attr = ui_attr(ui, (frame >= 10) ? PAIR_ACCENT : PAIR_NONE,
                                           (d_in == 0 && frame >= 8) ? A_NORMAL : A_DIM);
                        }
                    } else if (frame <= 1 && d_in <= 3 && r >= rows - 5) {
                        level = 1 + frame;
                    }
                } else if (cols >= 102 && r >= 4 && r <= rows - 2) {
                    int bx_l = px_l - 14;
                    int bx_r = px_r + 14;
                    int bd_l = (c >= bx_l) ? (c - bx_l) : (bx_l - c);
                    int bd_r = (c >= bx_r) ? (c - bx_r) : (bx_r - c);
                    int bd = (bd_l < bd_r) ? bd_l : bd_r;
                    if (bd <= 3 && frame >= 4) {
                        level = 4 - bd;
                    }
                }
            }

            /* Curved stone archway spanning overhead between the pillars */
            if (level == 0 && frame >= 3 && r >= 1 && r <= 4) {
                int span = (px_r - cx) + 4;
                int dist_c = (c >= cx) ? (c - cx) : (cx - c);
                if (dist_c <= span) {
                    int arch_bot = 1 + (dist_c * dist_c) / 280;
                    if (arch_bot > 4) {
                        arch_bot = 4;
                    }
                    if (r <= arch_bot) {
                        int d_rim = arch_bot - r;
                        int base_a = (frame < 6) ? 4 : 8;
                        level = base_a - d_rim * 2;
                        if (d_rim == 0 && frame >= 7) {
                            attr = ui_attr(ui, PAIR_ACCENT, A_DIM);
                        }
                    }
                }
            }

            /* Sparse organic threshold ground mist + ripple pulse (leaves center corridor dark) */
            if (level == 0 && r >= rows - 5 && r < rows - 1) {
                int dist_c = (c >= cx) ? (c - cx) : (cx - c);
                unsigned h = (((unsigned)c * 41U + (unsigned)r * 19U) ^ ((unsigned)c >> 2)) & 31U;
                int ripple_coord = dist_c + (rows - 2 - r) * 3 + (14 - frame) * 2;
                int phase = ripple_coord % 18;
                int tri = (phase < 9) ? phase : (18 - phase);
                bool corridor_clear = (dist_c < 9 + (rows - 2 - r) * 2);

                if (!corridor_clear && (h < 7U || (r == rows - 2 && h < 12U)) && frame >= 1) {
                    level = (r == rows - 2) ? 3 : 2;
                    if (tri <= 1 && frame >= 3) {
                        level += 2;
                    }
                    if ((h & 3U) == 0U && frame >= 5) {
                        attr = ui_attr(ui, PAIR_PASS, A_DIM);
                    }
                } else if (corridor_clear && tri == 0 && (h & 7U) == 0U && frame >= 2) {
                    level = 1;
                }
            }

            if (level > 0) {
                if (level > 10) {
                    level = 10;
                }
                ch = k_ramp[level];
                if (ch != ' ') {
                    mvaddch(r, c, (chtype)(unsigned char)ch | attr);
                }
            }
        }
    }

    /* Sparse drifting ambient particles strictly in empty dark space */
    if (frame >= 2) {
        for (size_t p = 0; p < sizeof(k_particles) / sizeof(k_particles[0]); p++) {
            int pr = k_particles[p].base_r - ((frame * k_particles[p].speed) / 3);
            int pc = cx + k_particles[p].base_c + ((frame + (int)p) % 3 - 1);
            if (pr >= 2 && pr < rows - 2 && pc >= 1 && pc < cols - 1) {
                bool in_sanc = (pr >= wm_top - 1 && pr <= sub_row + 1 &&
                                pc >= wm_left - 2 && pc < wm_left + wm_w + 2);
                if (!in_sanc && (mvinch(pr, pc) & A_CHARTEXT) == ' ') {
                    chtype pattr = (p % 3U == 0U) ? ui_attr(ui, PAIR_WARN, A_DIM)
                                                  : ui_attr(ui, PAIR_ACCENT, A_DIM);
                    mvaddch(pr, pc, (chtype)(unsigned char)k_particles[p].glyph | pattr);
                }
            }
        }
    }

    /* Reveal subtitle cleanly in frames 10..13 */
    if (frame >= 10 && sub_row < rows - 2 && sub_left >= 1 && sub_left + sub_len < cols) {
        int half_sub = sub_len / 2;
        int reveal = (frame - 9) * 8;
        if (reveal > half_sub + 2 || frame >= 12) {
            reveal = half_sub + 2;
        }
        for (int i = 0; i < sub_len; i++) {
            int d = (i >= half_sub) ? (i - half_sub) : (half_sub - i);
            if (d <= reveal) {
                chtype sattr = (frame >= 12) ? ui_attr(ui, PAIR_ACCENT, A_BOLD)
                                             : ui_attr(ui, PAIR_NONE, A_NORMAL);
                mvaddch(sub_row, sub_left + i, (chtype)(unsigned char)k_subtitle[i] | sattr);
            }
        }
        if (frame >= 12 && sub_row - 1 > wm_top + wm_h && sub_left - 4 >= 1 && sub_left + sub_len + 4 < cols) {
            draw_clipped_line(sub_row - 1, sub_left - 2, sub_left + sub_len + 2,
                              "------------------------------------------",
                              ui_attr(ui, PAIR_DIM, A_DIM));
        }
    }

    if (rows >= 2) {
        static const char k_skip_msg[] = "Press any key to enter environment...";
        int skip_len = (int)(sizeof(k_skip_msg) - 1U);
        int skip_col = (cols > skip_len) ? ((cols - skip_len) / 2) : 1;
        draw_clipped_line(rows - 1, skip_col, cols - 1, k_skip_msg,
                          ui_attr(ui, PAIR_DIM, A_DIM));
    }
}

static void play_startup_intro(UiContext *ui)
{
    if (ui == NULL || !ui->initialized) {
        return;
    }

    nodelay(stdscr, TRUE);
    for (int f = 0; f < INTRO_FRAMES; f++) {
        int rows = 0;
        int cols = 0;
        int key;
        bool skipped = false;

        getmaxyx(stdscr, rows, cols);
        if (rows < LABCHECK_MIN_TERM_ROWS || cols < LABCHECK_MIN_TERM_COLS) {
            break;
        }

        draw_intro_frame(ui, f, rows, cols);
        refresh();

        key = getch();
        if (key != ERR && key != KEY_RESIZE) {
            break;
        }

        {
            struct timespec req = { 0, INTRO_FRAME_NS };
            struct timespec rem = { 0, 0 };
            while (nanosleep(&req, &rem) == -1 && errno == EINTR) {
                int intr_key = getch();
                if (intr_key == KEY_RESIZE) {
                    break;
                }
                if (intr_key != ERR) {
                    skipped = true;
                    break;
                }
                req = rem;
            }
        }
        if (skipped) {
            break;
        }
        key = getch();
        if (key != ERR && key != KEY_RESIZE) {
            break;
        }
    }
    nodelay(stdscr, FALSE);
}

UiContext *ui_create(void)
{
    UiContext *ui = calloc(1, sizeof(*ui));
    if (ui == NULL) {
        return NULL;
    }

    if (initscr() == NULL) {
        free(ui);
        return NULL;
    }

    (void)cbreak();
    (void)noecho();
    (void)keypad(stdscr, TRUE);
    (void)curs_set(0);

    if (has_colors()) {
        if (start_color() == OK) {
            (void)use_default_colors();
            (void)init_pair(PAIR_PASS, COLOR_GREEN, -1);
            (void)init_pair(PAIR_ERR, COLOR_RED, -1);
            (void)init_pair(PAIR_WARN, COLOR_YELLOW, -1);
            (void)init_pair(PAIR_ACCENT, COLOR_CYAN, -1);
            (void)init_pair(PAIR_DIM, COLOR_WHITE, -1);
            ui->has_colors = true;
        }
    }

    ui->initialized = true;
    return ui;
}

void ui_destroy(UiContext *ui)
{
    if (ui == NULL) {
        return;
    }
    if (ui->initialized) {
        (void)nodelay(stdscr, FALSE);
        (void)curs_set(1);
        (void)endwin();
        ui->initialized = false;
    }
    free(ui);
}

int ui_suspend_for_child(UiContext *ui)
{
    if (ui == NULL || !ui->initialized) {
        return -1;
    }
    if (def_prog_mode() == ERR) {
        return -1;
    }
    if (endwin() == ERR) {
        return -1;
    }
    return 0;
}

int ui_resume_after_child(UiContext *ui)
{
    struct winsize ws;

    if (ui == NULL || !ui->initialized) {
        return -1;
    }
    if (reset_prog_mode() == ERR) {
        return -1;
    }
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 &&
        ws.ws_row > 0 && ws.ws_col > 0) {
        (void)resizeterm((int)ws.ws_row, (int)ws.ws_col);
    }
    (void)curs_set(0);
    (void)clearok(curscr, TRUE);
    (void)refresh();
    return 0;
}

static void draw_challenge_list_row(const UiContext *ui,
                                    int screen_row,
                                    int term_cols,
                                    const Challenge *ch,
                                    const ChallengeProgress *cp,
                                    bool is_selected)
{
    char title_buf[128];
    char score_buf[24];
    char status_buf[24];
    char q_buf[16];
    char id_buf[32];
    const char *latest_str = "NOT_ATTEMPTED";
    int status_pair = PAIR_DIM;
    bool solved = (cp != NULL && cp->ever_accepted);
    double best = (cp != NULL && cp->has_latest) ? cp->best_marks : 0.0;
    int inner_w = term_cols - 2;
    int fixed_w;
    int title_w;
    int x = 1;

    if (cp != NULL && cp->has_latest) {
        latest_str = evaluator_attempt_status_str(cp->latest_status);
        status_pair = attempt_status_pair(cp->latest_status);
    }

    sanitize_inline_ascii(ch->id, id_buf, sizeof(id_buf));
    sanitize_inline_ascii(ch->question, q_buf, sizeof(q_buf));
    snprintf(score_buf, sizeof(score_buf), "| %5.2f/%-2d", best, ch->marks);
    snprintf(status_buf, sizeof(status_buf), " | %-13.13s", latest_str);

    /* Prefix(2) + Solved(4) + ID(9) + sp(1) + Q(5) + sp(1) + sp_before_score(1) + score + status */
    fixed_w = 23 + (int)strlen(score_buf) + (int)strlen(status_buf);
    title_w = inner_w - fixed_w;
    if (title_w < 8) {
        title_w = 8;
    }
    if ((size_t)title_w >= sizeof(title_buf)) {
        title_w = (int)sizeof(title_buf) - 1;
    }
    truncate_with_dots(ch->title, (size_t)title_w, title_buf, sizeof(title_buf));

    if (is_selected) {
        char full[256];
        chtype sel_attr = ui_attr(ui, PAIR_ACCENT, A_REVERSE | A_BOLD);
        snprintf(full, sizeof(full),
                 "> %s %-9.9s Q%-4.4s %-*.*s %s%s",
                 solved ? "[*]" : "[ ]",
                 id_buf,
                 q_buf,
                 title_w,
                 title_w,
                 title_buf,
                 score_buf,
                 status_buf);
        attron((attr_t)sel_attr);
        mvhline(screen_row, 1, ' ', inner_w);
        mvaddnstr(screen_row, 1, full, inner_w);
        attroff((attr_t)sel_attr);
        return;
    }

    draw_clipped_line(screen_row, x, term_cols - 1, "  ", 0);
    x += 2;
    draw_clipped_line(screen_row, x, term_cols - 1,
                      solved ? "[*] " : "[ ] ",
                      solved ? ui_attr(ui, PAIR_PASS, A_BOLD) : ui_attr(ui, PAIR_DIM, A_DIM));
    x += 4;
    {
        char idq[24];
        snprintf(idq, sizeof(idq), "%-9.9s Q%-4.4s ", id_buf, q_buf);
        draw_clipped_line(screen_row, x, term_cols - 1, idq, ui_attr(ui, PAIR_ACCENT, 0));
        x += 16;
    }
    {
        char tcol[136];
        snprintf(tcol, sizeof(tcol), "%-*.*s ", title_w, title_w, title_buf);
        draw_clipped_line(screen_row, x, term_cols - 1, tcol, 0);
        x += title_w + 1;
    }
    draw_clipped_line(screen_row, x, term_cols - 1, score_buf,
                      (best > 0.0) ? ui_attr(ui, PAIR_WARN, 0) : ui_attr(ui, PAIR_DIM, A_DIM));
    x += (int)strlen(score_buf);
    draw_clipped_line(screen_row, x, term_cols - 1, status_buf,
                      ui_attr(ui, status_pair, (cp != NULL && cp->has_latest) ? A_BOLD : A_DIM));
}

UiAction ui_show_challenge_list(UiContext *ui,
                                const ChallengeList *challenges,
                                const ProgressSummary *progress,
                                size_t *in_out_selected_index)
{
    ListRow *rows_buf = NULL;
    size_t row_count = 0;
    size_t selected = 0;
    size_t scroll_top = 0;
    size_t solved_count = 0;
    int total_max_marks = 0;
    double total_best_marks = 0.0;

    if (ui == NULL || !ui->initialized) {
        return UI_ACTION_QUIT;
    }
    if (challenges == NULL || challenges->count == 0) {
        ui_show_message(ui, "LabCheck", "No challenges available. Press any key to quit.", false);
        return UI_ACTION_QUIT;
    }

    if (in_out_selected_index != NULL && *in_out_selected_index < challenges->count) {
        selected = *in_out_selected_index;
    }

    {
        int init_rows = 0;
        int init_cols = 0;
        if (!ensure_min_terminal_size(ui, &init_rows, &init_cols)) {
            return UI_ACTION_QUIT;
        }
        if (!ui->intro_played) {
            ui->intro_played = true;
            play_startup_intro(ui);
        }
    }

    rows_buf = calloc(challenges->count * 2U, sizeof(ListRow));
    if (rows_buf == NULL) {
        return UI_ACTION_QUIT;
    }

    {
        int prev_exp = -1;
        for (size_t i = 0; i < challenges->count; i++) {
            const Challenge *ch = &challenges->items[i];
            const ChallengeProgress *cp = storage_find_progress(progress, ch->id);

            total_max_marks += ch->marks;
            if (cp != NULL) {
                if (cp->ever_accepted) {
                    solved_count++;
                }
                total_best_marks += cp->best_marks;
            }

            if (ch->experiment != prev_exp) {
                prev_exp = ch->experiment;
                rows_buf[row_count].is_header = true;
                rows_buf[row_count].challenge_idx = i;
                snprintf(rows_buf[row_count].text, sizeof(rows_buf[row_count].text),
                         "=== Experiment %02d ===", ch->experiment);
                row_count++;
            }

            rows_buf[row_count].is_header = false;
            rows_buf[row_count].challenge_idx = i;
            rows_buf[row_count].text[0] = '\0';
            row_count++;
        }
    }

    for (;;) {
        int term_rows = 0;
        int term_cols = 0;
        int body_rows;
        size_t selected_display_row = 0;
        int ch_key;

        if (!ensure_min_terminal_size(ui, &term_rows, &term_cols)) {
            free(rows_buf);
            return UI_ACTION_QUIT;
        }

        for (size_t r = 0; r < row_count; r++) {
            if (!rows_buf[r].is_header && rows_buf[r].challenge_idx == selected) {
                selected_display_row = r;
                break;
            }
        }

        /* 4 top HUD rows (0..3) + 1 footer row (term_rows - 1) */
        body_rows = term_rows - 5;
        if (body_rows < 1) {
            body_rows = 1;
        }
        if (selected_display_row < scroll_top) {
            scroll_top = (selected_display_row > 0 && rows_buf[selected_display_row - 1U].is_header)
                             ? (selected_display_row - 1U)
                             : selected_display_row;
        } else if (selected_display_row >= scroll_top + (size_t)body_rows) {
            scroll_top = selected_display_row - (size_t)body_rows + 1U;
        }

        erase();
        {
            char hdr_l[128];
            char hdr_r[64];
            int split_x = (term_cols / 2) - 1;
            const Challenge *sel_ch = &challenges->items[selected];
            const ChallengeProgress *sel_cp = storage_find_progress(progress, sel_ch->id);
            double solved_ratio = (challenges->count > 0)
                                      ? ((double)solved_count / (double)challenges->count)
                                      : 0.0;
            int meter_w = split_x - 19;

            snprintf(hdr_l, sizeof(hdr_l),
                     "LabCheck - Official Practical Challenges (%zu loaded)",
                     challenges->count);
            snprintf(hdr_r, sizeof(hdr_r), "[FE1VSEC1 // %zu LABS]", challenges->count);
            draw_header_and_footer(ui, term_rows, term_cols, hdr_l, hdr_r, 0,
                                   "[Up/Down] Select  [PgUp/PgDn] Page  [Enter] Open  [q] Quit  ([*] = solved)");

            draw_split_box_outline(ui, 1, term_cols, split_x, "PROGRESS", "QUEST TARGET");

            /* Left HUD panel: SOLVED meter + ratio */
            draw_clipped_line(2, 3, split_x - 1, "SOLVED", A_BOLD);
            if (meter_w > 20) {
                meter_w = 20;
            }
            if (meter_w < 8) {
                meter_w = 8;
            }
            draw_segmented_meter(ui, 2, 10, meter_w, solved_ratio, PAIR_PASS);
            {
                char sratio[24];
                snprintf(sratio, sizeof(sratio), "%2zu/%-2zu", solved_count, challenges->count);
                draw_clipped_line(2, 10 + meter_w + 3, split_x - 1, sratio, A_BOLD);
            }

            /* Right HUD panel: total marks + highlighted quest */
            {
                char r_info[128];
                char sid[24];
                char sq[12];
                sanitize_inline_ascii(sel_ch->id, sid, sizeof(sid));
                sanitize_inline_ascii(sel_ch->question, sq, sizeof(sq));
                snprintf(r_info, sizeof(r_info),
                         "MARKS %5.1f/%-3d | %s Q%s %s",
                         total_best_marks,
                         total_max_marks,
                         sid,
                         sq,
                         (sel_cp != NULL && sel_cp->ever_accepted) ? "[*]" : "   ");
                draw_clipped_line(2, split_x + 2, term_cols - 2, r_info, 0);
            }
        }

        for (int line = 0; line < body_rows; line++) {
            size_t r = scroll_top + (size_t)line;
            int y = 4 + line;
            if (r >= row_count) {
                break;
            }
            if (rows_buf[r].is_header) {
                int exp_len = (int)strlen(rows_buf[r].text);
                draw_clipped_line(y, 1, term_cols - 1, rows_buf[r].text,
                                  ui_attr(ui, PAIR_ACCENT, A_BOLD));
                if (1 + exp_len + 1 < term_cols - 1) {
                    attron(ui_attr(ui, PAIR_DIM, A_DIM));
                    mvhline(y, 1 + exp_len + 1, '-', term_cols - 2 - (1 + exp_len));
                    attroff(ui_attr(ui, PAIR_DIM, A_DIM));
                }
            } else {
                const Challenge *ch = &challenges->items[rows_buf[r].challenge_idx];
                const ChallengeProgress *cp = storage_find_progress(progress, ch->id);
                draw_challenge_list_row(ui, y, term_cols, ch, cp,
                                        rows_buf[r].challenge_idx == selected);
            }
        }

        refresh();
        ch_key = getch();
        if (ch_key == KEY_RESIZE) {
            continue;
        } else if (ch_key == KEY_UP || ch_key == 'k') {
            if (selected > 0) {
                selected--;
            }
        } else if (ch_key == KEY_DOWN || ch_key == 'j') {
            if (selected + 1U < challenges->count) {
                selected++;
            }
        } else if (ch_key == KEY_PPAGE) {
            selected = (selected > 5U) ? (selected - 5U) : 0;
        } else if (ch_key == KEY_NPAGE) {
            selected = (selected + 5U < challenges->count) ? (selected + 5U)
                                                           : (challenges->count - 1U);
        } else if (ch_key == KEY_HOME) {
            selected = 0;
        } else if (ch_key == KEY_END) {
            selected = challenges->count - 1U;
        } else if (ch_key == '\n' || ch_key == '\r' || ch_key == KEY_ENTER) {
            if (in_out_selected_index != NULL) {
                *in_out_selected_index = selected;
            }
            free(rows_buf);
            return UI_ACTION_SELECT_CHALLENGE;
        } else if (ch_key == 'q' || ch_key == 'Q') {
            free(rows_buf);
            return UI_ACTION_QUIT;
        }
    }
}

static bool apply_scroll_key(int ch_key, size_t line_count, int body_rows, size_t *scroll_top)
{
    if (ch_key == KEY_UP || ch_key == 'k') {
        if (*scroll_top > 0) {
            (*scroll_top)--;
        }
        return true;
    }
    if (ch_key == KEY_DOWN || ch_key == 'j') {
        if (line_count > (size_t)body_rows && *scroll_top + (size_t)body_rows < line_count) {
            (*scroll_top)++;
        }
        return true;
    }
    if (ch_key == KEY_PPAGE) {
        size_t step = (size_t)((body_rows > 2) ? (body_rows - 2) : 1);
        *scroll_top = (*scroll_top > step) ? (*scroll_top - step) : 0;
        return true;
    }
    if (ch_key == KEY_NPAGE) {
        size_t step = (size_t)((body_rows > 2) ? (body_rows - 2) : 1);
        if (line_count > (size_t)body_rows) {
            size_t max_top = line_count - (size_t)body_rows;
            *scroll_top = (*scroll_top + step < max_top) ? (*scroll_top + step) : max_top;
        }
        return true;
    }
    if (ch_key == KEY_HOME) {
        *scroll_top = 0;
        return true;
    }
    if (ch_key == KEY_END) {
        if (line_count > (size_t)body_rows) {
            *scroll_top = line_count - (size_t)body_rows;
        }
        return true;
    }
    return false;
}

static int build_detail_lines(const Challenge *challenge,
                              const ChallengeProgress *progress,
                              bool has_saved_source,
                              int wrap_cols,
                              LineVec *out_lv)
{
    char line[640];

    if (progress != NULL && progress->has_latest) {
        snprintf(line, sizeof(line),
                 "Marks: %d | Saved Source: %s | Best: %.2f/%d | Latest: %s (%.2f) | Solved: %s",
                 challenge->marks,
                 has_saved_source ? "Yes" : "No",
                 progress->best_marks,
                 challenge->marks,
                 evaluator_attempt_status_str(progress->latest_status),
                 progress->latest_marks,
                 progress->ever_accepted ? "Yes" : "No");
    } else {
        snprintf(line, sizeof(line),
                 "Marks: %d | Saved Source: %s | Best: 0.00/%d | Latest: NOT_ATTEMPTED",
                 challenge->marks,
                 has_saved_source ? "Yes" : "No",
                 challenge->marks);
    }
    if (line_vec_push_wrapped_kind(out_lv, line, wrap_cols, 0) != 0 ||
        line_vec_push_kind(out_lv, "", 0) != 0) {
        return -1;
    }

    if (push_section_banner(out_lv, "Official Question", wrap_cols) != 0 ||
        line_vec_push_wrapped_kind(out_lv, challenge->problem_text, wrap_cols, 0) != 0 ||
        line_vec_push_kind(out_lv, "", 0) != 0) {
        return -1;
    }

    if (push_section_banner(out_lv, "LabCheck I/O Contract", wrap_cols) != 0) {
        return -1;
    }
    if (challenge->comparator == COMP_FLOAT_TOL) {
        snprintf(line, sizeof(line),
                 "Input: stdin | Output: %s | Comparator: %s (tol=%.6g) | Tests: %d",
                 output_mode_label(challenge->output_mode),
                 comparator_label(challenge->comparator),
                 challenge->float_tolerance,
                 challenge->test_count);
    } else {
        snprintf(line, sizeof(line),
                 "Input: stdin | Output: %s | Comparator: %s | Tests: %d",
                 output_mode_label(challenge->output_mode),
                 comparator_label(challenge->comparator),
                 challenge->test_count);
    }
    if (line_vec_push_wrapped_kind(out_lv, line, wrap_cols, 0) != 0) {
        return -1;
    }
    snprintf(line, sizeof(line),
             "Limits: %d ms timeout, %d MiB memory, %d bytes output, %d open FDs",
             challenge->limits.timeout_ms,
             challenge->limits.memory_limit_mb,
             challenge->limits.output_limit_bytes,
             challenge->limits.max_open_fds);
    if (line_vec_push_wrapped_kind(out_lv, line, wrap_cols, 0) != 0) {
        return -1;
    }
    if (challenge->output_mode == OUTPUT_MODE_STDOUT_FILES && challenge->file_check_count > 0) {
        for (int f = 0; f < challenge->file_check_count; f++) {
            snprintf(line, sizeof(line), "Declared output file %d: %s",
                     f + 1, challenge->file_checks[f]);
            if (line_vec_push_wrapped_kind(out_lv, line, wrap_cols, 0) != 0) {
                return -1;
            }
        }
    }
    if (line_vec_push_kind(out_lv, "", 0) != 0) {
        return -1;
    }

    if (challenge->source_note != NULL && challenge->source_note[0] != '\0') {
        if (push_section_banner(out_lv, "Source & Provenance Note", wrap_cols) != 0 ||
            line_vec_push_wrapped_kind(out_lv, challenge->source_note, wrap_cols, 0) != 0 ||
            line_vec_push_kind(out_lv, "", 0) != 0) {
            return -1;
        }
    }

    if (push_section_banner(out_lv, "Samples", wrap_cols) != 0) {
        return -1;
    }
    if (challenge->sample_count == 0) {
        if (line_vec_push_kind(out_lv, "(No sample test cases in bundle)", 2) != 0) {
            return -1;
        }
    } else {
        for (int s = 0; s < challenge->sample_count; s++) {
            const ChallengeSample *smp = &challenge->samples[s];
            snprintf(line, sizeof(line), "Sample %02d Input:", smp->index);
            if (line_vec_push_kind(out_lv, line, 2) != 0 ||
                line_vec_push_wrapped_kind(out_lv,
                                           (smp->input_text != NULL && smp->input_text[0] != '\0')
                                               ? smp->input_text
                                               : "(empty stdin)",
                                           wrap_cols, 0) != 0) {
                return -1;
            }
            snprintf(line, sizeof(line), "Sample %02d Expected Output:", smp->index);
            if (line_vec_push_kind(out_lv, line, 2) != 0 ||
                line_vec_push_wrapped_kind(out_lv,
                                           (smp->expected_text != NULL && smp->expected_text[0] != '\0')
                                               ? smp->expected_text
                                               : "(empty stdout)",
                                           wrap_cols, 0) != 0 ||
                line_vec_push_kind(out_lv, "", 0) != 0) {
                return -1;
            }
        }
    }

    if (push_section_banner(out_lv, "Vim Controls", wrap_cols) != 0 ||
        line_vec_push_wrapped_kind(out_lv,
                                   "Press [e] to open persistent source in Vim. "
                                   "Inside Vim: :w saves, :wq saves and exits, :q! exits without saving.",
                                   wrap_cols, 0) != 0) {
        return -1;
    }

    return 0;
}

UiAction ui_show_challenge_detail(UiContext *ui,
                                  const Challenge *challenge,
                                  const ChallengeProgress *progress,
                                  bool has_saved_source)
{
    size_t scroll_top = 0;
    int last_cols = -1;
    LineVec lv;

    if (ui == NULL || !ui->initialized || challenge == NULL) {
        return UI_ACTION_BACK;
    }

    memset(&lv, 0, sizeof(lv));

    for (;;) {
        int term_rows = 0;
        int term_cols = 0;
        int body_rows;
        int ch_key;

        if (!ensure_min_terminal_size(ui, &term_rows, &term_cols)) {
            line_vec_free(&lv);
            return UI_ACTION_QUIT;
        }

        if (term_cols != last_cols) {
            line_vec_free(&lv);
            if (build_detail_lines(challenge, progress, has_saved_source,
                                   term_cols - 2, &lv) != 0) {
                line_vec_free(&lv);
                return UI_ACTION_QUIT;
            }
            last_cols = term_cols;
        }

        /* Rows 0..3: RPG Quest HUD; Rows 4..term_rows-2: body; Row term_rows-1: footer */
        body_rows = term_rows - 5;
        if (body_rows < 1) {
            body_rows = 1;
        }
        if (lv.count <= (size_t)body_rows) {
            scroll_top = 0;
        } else if (scroll_top > lv.count - (size_t)body_rows) {
            scroll_top = lv.count - (size_t)body_rows;
        }

        erase();
        {
            char hdr_l[256];
            char hdr_r[64];
            char sid[32];
            char sq[16];
            char stitle[128];
            int split_x = (term_cols / 2) - 1;
            double best = (progress != NULL && progress->has_latest) ? progress->best_marks : 0.0;
            double best_ratio = (challenge->marks > 0) ? (best / (double)challenge->marks) : 0.0;
            int best_pair = (progress != NULL && progress->ever_accepted)
                                ? PAIR_PASS
                                : ((best > 0.0) ? PAIR_WARN : PAIR_DIM);

            sanitize_inline_ascii(challenge->id, sid, sizeof(sid));
            sanitize_inline_ascii(challenge->question, sq, sizeof(sq));
            sanitize_inline_ascii(challenge->title, stitle, sizeof(stitle));

            snprintf(hdr_l, sizeof(hdr_l), "[%s] Exp %d Q%s - %s",
                     sid, challenge->experiment, sq, stitle);
            snprintf(hdr_r, sizeof(hdr_r), "[%d PTS]", challenge->marks);
            draw_header_and_footer(ui, term_rows, term_cols, hdr_l, hdr_r, 0,
                                   "[Up/Down/Pg] Scroll  [e] Edit(Vim)  [r] Run/Eval  [b] Back  [q] Quit");

            draw_split_box_outline(ui, 1, term_cols, split_x, "SCORE & PROGRESS", "SOURCE & LATEST");

            /* Left box: BEST meter */
            {
                int meter_w = split_x - 20;
                char sbuf[24];
                if (meter_w > 18) {
                    meter_w = 18;
                }
                if (meter_w < 8) {
                    meter_w = 8;
                }
                draw_clipped_line(2, 3, split_x - 1, "BEST", A_BOLD);
                draw_segmented_meter(ui, 2, 8, meter_w, best_ratio, best_pair);
                snprintf(sbuf, sizeof(sbuf), "%5.2f/%-2d", best, challenge->marks);
                draw_clipped_line(2, 8 + meter_w + 3, split_x - 1, sbuf,
                                  ui_attr(ui, best_pair, A_BOLD));
            }

            /* Right box: Saved source + latest status */
            {
                int rx = split_x + 2;
                const char *latest_lbl = (progress != NULL && progress->has_latest)
                                             ? evaluator_attempt_status_str(progress->latest_status)
                                             : "NOT_ATTEMPTED";
                int lpair = (progress != NULL && progress->has_latest)
                                ? attempt_status_pair(progress->latest_status)
                                : PAIR_DIM;

                draw_clipped_line(2, rx, term_cols - 2, "SRC:", A_BOLD);
                draw_clipped_line(2, rx + 5, term_cols - 2,
                                  has_saved_source ? "Saved " : "Empty ",
                                  ui_attr(ui, has_saved_source ? PAIR_PASS : PAIR_WARN, A_BOLD));
                draw_clipped_line(2, rx + 11, term_cols - 2, "| ", ui_attr(ui, PAIR_DIM, A_DIM));
                draw_clipped_line(2, rx + 13, term_cols - 2, latest_lbl,
                                  ui_attr(ui, lpair, A_BOLD));
            }
        }

        for (int i = 0; i < body_rows; i++) {
            size_t idx = scroll_top + (size_t)i;
            chtype attr = A_NORMAL;
            if (idx >= lv.count) {
                break;
            }
            if (lv.kinds[idx] == 1) {
                attr = ui_attr(ui, PAIR_ACCENT, A_BOLD);
            } else if (lv.kinds[idx] == 2) {
                attr = ui_attr(ui, PAIR_WARN, A_BOLD);
            }
            draw_clipped_line(4 + i, 1, term_cols - 1, lv.lines[idx], attr);
        }

        refresh();
        ch_key = getch();
        if (ch_key == KEY_RESIZE || apply_scroll_key(ch_key, lv.count, body_rows, &scroll_top)) {
            continue;
        } else if (ch_key == 'e' || ch_key == 'E') {
            line_vec_free(&lv);
            return UI_ACTION_EDIT_VIM;
        } else if (ch_key == 'r' || ch_key == 'R') {
            line_vec_free(&lv);
            return UI_ACTION_RUN_EVALUATION;
        } else if (ch_key == 'b' || ch_key == 'B') {
            line_vec_free(&lv);
            return UI_ACTION_BACK;
        } else if (ch_key == 'q' || ch_key == 'Q') {
            line_vec_free(&lv);
            return UI_ACTION_QUIT;
        }
    }
}

static int build_result_lines(const Challenge *challenge,
                              const AttemptResult *result,
                              int wrap_cols,
                              LineVec *out_lv)
{
    char line[768];
    int test_limit = result->total_tests;

    if (test_limit > LABCHECK_MAX_TESTS) {
        test_limit = LABCHECK_MAX_TESTS;
    }

    snprintf(line, sizeof(line),
             "Status: %s | Passed: %d/%d | Marks: %.2f / %d | Warnings: %s",
             evaluator_attempt_status_str(result->status),
             result->passed_tests,
             result->total_tests,
             result->earned_marks,
             result->max_marks,
             result->has_warnings ? "Yes" : "No");
    if (line_vec_push_wrapped_kind(out_lv, line, wrap_cols, 0) != 0) {
        return -1;
    }

    if (result->summary[0] != '\0') {
        snprintf(line, sizeof(line), "Summary: %s", result->summary);
        if (line_vec_push_wrapped_kind(out_lv, line, wrap_cols, 0) != 0) {
            return -1;
        }
    }
    if (line_vec_push_kind(out_lv, "", 0) != 0) {
        return -1;
    }

    if (result->compile_diagnostics != NULL && result->compile_diagnostics[0] != '\0') {
        if (push_section_banner(out_lv, "Compiler Diagnostics", wrap_cols) != 0 ||
            line_vec_push_wrapped_kind(out_lv, result->compile_diagnostics, wrap_cols, 0) != 0 ||
            line_vec_push_kind(out_lv, "", 0) != 0) {
            return -1;
        }
    }

    if (result->status != ATTEMPT_COMPILE_ERROR) {
        if (push_section_banner(out_lv, "Per-Test Results", wrap_cols) != 0) {
            return -1;
        }
        for (int i = 0; i < test_limit; i++) {
            const TestResult *tr = &result->tests[i];
            int idx = (tr->test_index > 0) ? tr->test_index : (i + 1);
            int kind = (tr->status == TEST_PASS) ? 3 : 4;
            snprintf(line, sizeof(line),
                     "Test %02d: %-20s (exit=%d, sig=%d, %ld ms)%s%s",
                     idx,
                     evaluator_test_status_str(tr->status),
                     tr->exit_code,
                     tr->term_signal,
                     tr->elapsed_ms,
                     (tr->detail[0] != '\0') ? " - " : "",
                     tr->detail);
            if (line_vec_push_wrapped_kind(out_lv, line, wrap_cols, kind) != 0) {
                return -1;
            }
        }
    } else {
        if (line_vec_push_kind(out_lv, "No tests executed because compilation failed.", 4) != 0) {
            return -1;
        }
    }

    (void)challenge;
    return 0;
}

UiAction ui_show_attempt_result(UiContext *ui,
                                const Challenge *challenge,
                                const AttemptResult *result)
{
    size_t scroll_top = 0;
    int last_cols = -1;
    LineVec lv;

    if (ui == NULL || !ui->initialized || challenge == NULL || result == NULL) {
        return UI_ACTION_BACK;
    }

    memset(&lv, 0, sizeof(lv));

    for (;;) {
        int term_rows = 0;
        int term_cols = 0;
        int body_rows;
        int ch_key;

        if (!ensure_min_terminal_size(ui, &term_rows, &term_cols)) {
            line_vec_free(&lv);
            return UI_ACTION_QUIT;
        }

        if (term_cols != last_cols) {
            line_vec_free(&lv);
            if (build_result_lines(challenge, result, term_cols - 2, &lv) != 0) {
                line_vec_free(&lv);
                return UI_ACTION_QUIT;
            }
            last_cols = term_cols;
        }

        body_rows = term_rows - 5;
        if (body_rows < 1) {
            body_rows = 1;
        }
        if (lv.count <= (size_t)body_rows) {
            scroll_top = 0;
        } else if (scroll_top > lv.count - (size_t)body_rows) {
            scroll_top = lv.count - (size_t)body_rows;
        }

        erase();
        {
            char hdr_l[256];
            char hdr_r[48];
            char sid[32];
            char stitle[128];
            int split_x = (term_cols / 2) - 1;
            int vpair = attempt_status_pair(result->status);
            chtype rattr = ui_attr(ui, vpair, A_REVERSE | A_BOLD);
            double test_ratio = (result->total_tests > 0)
                                    ? ((double)result->passed_tests / (double)result->total_tests)
                                    : 0.0;
            double score_ratio = (result->max_marks > 0)
                                     ? (result->earned_marks / (double)result->max_marks)
                                     : 0.0;

            sanitize_inline_ascii(challenge->id, sid, sizeof(sid));
            sanitize_inline_ascii(challenge->title, stitle, sizeof(stitle));

            snprintf(hdr_l, sizeof(hdr_l), "Attempt Result - [%s] %s", sid, stitle);
            snprintf(hdr_r, sizeof(hdr_r), " [[ %s ]] ",
                     evaluator_attempt_status_str(result->status));
            draw_header_and_footer(ui, term_rows, term_cols, hdr_l, hdr_r, rattr,
                                   "[Up/Down/Pg] Scroll  [b] Question  [l] Challenge List  [q] Quit");

            draw_split_box_outline(ui, 1, term_cols, split_x, "TEST PASS METER", "SCORE METER");

            /* Left box: Pass count meter */
            {
                int meter_w = split_x - 20;
                char pbuf[24];
                int p_pair = (result->passed_tests == result->total_tests && result->total_tests > 0)
                                 ? PAIR_PASS
                                 : ((result->passed_tests > 0) ? PAIR_WARN : PAIR_ERR);
                if (meter_w > 18) {
                    meter_w = 18;
                }
                if (meter_w < 8) {
                    meter_w = 8;
                }
                draw_clipped_line(2, 3, split_x - 1, "PASS", A_BOLD);
                draw_segmented_meter(ui, 2, 8, meter_w, test_ratio, p_pair);
                snprintf(pbuf, sizeof(pbuf), "%2d/%-2d", result->passed_tests, result->total_tests);
                draw_clipped_line(2, 8 + meter_w + 3, split_x - 1, pbuf,
                                  ui_attr(ui, p_pair, A_BOLD));
            }

            /* Right box: Marks earned meter */
            {
                int rx = split_x + 2;
                int meter_w = (term_cols - 2) - (rx + 18);
                char mbuf[24];
                if (meter_w > 18) {
                    meter_w = 18;
                }
                if (meter_w < 8) {
                    meter_w = 8;
                }
                draw_clipped_line(2, rx, term_cols - 2, "SCORE", A_BOLD);
                draw_segmented_meter(ui, 2, rx + 6, meter_w, score_ratio, vpair);
                snprintf(mbuf, sizeof(mbuf), "%5.2f/%-2d", result->earned_marks, result->max_marks);
                draw_clipped_line(2, rx + 6 + meter_w + 3, term_cols - 2, mbuf,
                                  ui_attr(ui, vpair, A_BOLD));
            }
        }

        for (int i = 0; i < body_rows; i++) {
            size_t idx = scroll_top + (size_t)i;
            chtype attr = A_NORMAL;
            if (idx >= lv.count) {
                break;
            }
            if (lv.kinds[idx] == 1) {
                attr = ui_attr(ui, PAIR_ACCENT, A_BOLD);
            } else if (lv.kinds[idx] == 3) {
                attr = ui_attr(ui, test_status_pair(TEST_PASS), 0);
            } else if (lv.kinds[idx] == 4) {
                attr = ui_attr(ui, PAIR_ERR, 0);
            }
            draw_clipped_line(4 + i, 1, term_cols - 1, lv.lines[idx], attr);
        }

        refresh();
        ch_key = getch();
        if (ch_key == KEY_RESIZE || apply_scroll_key(ch_key, lv.count, body_rows, &scroll_top)) {
            continue;
        } else if (ch_key == 'b' || ch_key == 'B') {
            line_vec_free(&lv);
            return UI_ACTION_BACK;
        } else if (ch_key == 'l' || ch_key == 'L') {
            line_vec_free(&lv);
            return UI_ACTION_SELECT_CHALLENGE;
        } else if (ch_key == 'q' || ch_key == 'Q') {
            line_vec_free(&lv);
            return UI_ACTION_QUIT;
        }
    }
}

void ui_show_message(UiContext *ui,
                     const char *title,
                     const char *message,
                     bool is_error)
{
    int last_cols = -1;
    LineVec lv;

    if (ui == NULL || !ui->initialized) {
        return;
    }

    memset(&lv, 0, sizeof(lv));

    for (;;) {
        int term_rows = 0;
        int term_cols = 0;
        int body_rows;
        int ch_key;
        char hdr[256];
        char stitle[128];
        int pair = is_error ? PAIR_ERR : PAIR_WARN;

        if (!ensure_min_terminal_size(ui, &term_rows, &term_cols)) {
            line_vec_free(&lv);
            return;
        }

        if (term_cols != last_cols) {
            line_vec_free(&lv);
            if (line_vec_push_wrapped_kind(&lv,
                                           (message != NULL) ? message : "",
                                           term_cols - 6, 0) != 0) {
                line_vec_free(&lv);
                return;
            }
            last_cols = term_cols;
        }

        sanitize_inline_ascii((title != NULL) ? title : "LabCheck", stitle, sizeof(stitle));
        snprintf(hdr, sizeof(hdr), "%s: %s",
                 is_error ? "ERROR" : "NOTICE",
                 stitle);

        erase();
        draw_header_and_footer(ui, term_rows, term_cols, hdr,
                               is_error ? " [[ ERROR ]] " : " [[ NOTICE ]] ",
                               ui_attr(ui, pair, A_REVERSE | A_BOLD),
                               "[Enter / Space / b] Continue");

        {
            int box_top = 2;
            int max_msg_rows = term_rows - 6;
            int box_h;
            chtype battr = ui_attr(ui, pair, A_BOLD);

            if (max_msg_rows < 1) {
                max_msg_rows = 1;
            }
            body_rows = ((int)lv.count < max_msg_rows) ? (int)lv.count : max_msg_rows;
            if (body_rows < 1) {
                body_rows = 1;
            }
            box_h = body_rows + 2;

            attron((attr_t)ui_attr(ui, PAIR_DIM, A_DIM));
            mvhline(box_top, 2, '-', term_cols - 4);
            mvhline(box_top + box_h - 1, 2, '-', term_cols - 4);
            for (int rr = box_top + 1; rr < box_top + box_h - 1; rr++) {
                mvaddch(rr, 2, '|');
                mvaddch(rr, term_cols - 3, '|');
            }
            mvaddch(box_top, 2, '+');
            mvaddch(box_top, term_cols - 3, '+');
            mvaddch(box_top + box_h - 1, 2, '+');
            mvaddch(box_top + box_h - 1, term_cols - 3, '+');
            attroff((attr_t)ui_attr(ui, PAIR_DIM, A_DIM));

            draw_clipped_line(box_top, 4, term_cols - 4,
                              is_error ? " SYSTEM ERROR " : " SYSTEM NOTICE ", battr);

            for (int i = 0; i < body_rows && (size_t)i < lv.count; i++) {
                draw_clipped_line(box_top + 1 + i, 4, term_cols - 4, lv.lines[i], 0);
            }
        }

        refresh();
        ch_key = getch();
        if (ch_key == KEY_RESIZE) {
            continue;
        }
        if (ch_key == '\n' || ch_key == '\r' || ch_key == KEY_ENTER ||
            ch_key == ' ' || ch_key == 'b' || ch_key == 'B' ||
            ch_key == 'q' || ch_key == 'Q') {
            line_vec_free(&lv);
            return;
        }
    }
}
