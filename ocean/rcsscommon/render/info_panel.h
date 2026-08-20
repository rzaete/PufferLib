#ifndef INFO_PANEL_H
#define INFO_PANEL_H

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include "raylib.h"
#include "table.h"

#define INFO_MAX_SECTIONS 8
#define INFO_MAX_ITEMS    32
#define INFO_TITLE_LEN    48
#define INFO_SUMMARY_LEN  96
#define INFO_KEY_LEN      48
#define INFO_VAL_LEN      80
#define INFO_LINE_LEN     256
#define INFO_PAD          6

typedef enum {
    INFO_KV = 0,
    INFO_TABLE = 1,
} InfoKind;

typedef struct {
    InfoKind kind;
    char key[INFO_KEY_LEN];
    char value[INFO_VAL_LEN];
    Color color;
    Table table;
} InfoItem;

typedef struct {
    char title[INFO_TITLE_LEN];
    char summary[INFO_SUMMARY_LEN];
    Color title_color;
    InfoItem items[INFO_MAX_ITEMS];
    int n_items;
} InfoSection;

typedef struct {
    Font font;
    int font_size;
    Color bg;
    Color hover;
    int scroll;
    int content_h;
    bool closed[INFO_MAX_SECTIONS];
} InfoPanel;

static int info_clampi(int x, int lo, int hi) {
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

static int info_line_h(int font_size) {
    return font_size + 2;
}

static int info_count(int n) {
    if (n < 0) return 0;
    if (n > INFO_MAX_SECTIONS) return INFO_MAX_SECTIONS;
    return n;
}

static void info_section(InfoSection *s, const char *title, Color color) {
    if (!s) return;
    snprintf(s->title, sizeof(s->title), "%s", title ? title : "");
    s->summary[0] = '\0';
    s->title_color = color;
    s->n_items = 0;
}

static void info_summary(InfoSection *s, const char *fmt, ...) {
    if (!s) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s->summary, sizeof(s->summary), fmt, ap);
    va_end(ap);
}

static InfoItem *info_push(InfoSection *s) {
    if (!s || s->n_items >= INFO_MAX_ITEMS) return NULL;
    InfoItem *it = &s->items[s->n_items++];
    it->kind = INFO_KV;
    it->key[0] = '\0';
    it->value[0] = '\0';
    it->color = WHITE;
    it->table = (Table){0};
    return it;
}

static void info_kv(InfoSection *s, const char *key, const char *fmt, ...) {
    InfoItem *it = info_push(s);
    if (!it) return;
    it->kind = INFO_KV;
    snprintf(it->key, sizeof(it->key), "%s", key ? key : "");
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(it->value, sizeof(it->value), fmt, ap);
    va_end(ap);
}

static void info_table(InfoSection *s, const Table *t) {
    InfoItem *it = info_push(s);
    if (!it || !t) return;
    it->kind = INFO_TABLE;
    it->table = *t;
}

static void info_header_fmt(const InfoSection *s, bool open, char *buf, int n) {
    if (!open && s->summary[0] != '\0')
        snprintf(buf, n, "+ %s: %s", s->title, s->summary);
    else
        snprintf(buf, n, "%c %s:", open ? '-' : '+', s->title);
}

static int info_item_width(const InfoItem *it, Font font, int font_size) {
    if (it->kind == INFO_TABLE)
        return table_width(&it->table);
    char buf[INFO_LINE_LEN];
    snprintf(buf, sizeof(buf), "  %s: %s", it->key, it->value);
    return table_text_width(font, buf, font_size);
}

static int info_item_height(const InfoItem *it, int font_size) {
    if (it->kind == INFO_TABLE)
        return table_height(&it->table);
    return info_line_h(font_size);
}

static int info_sections_width(const InfoPanel *p, const InfoSection *sections, int n) {
    if (!p || !sections) return 0;
    n = info_count(n);
    int w = 0;
    char buf[INFO_LINE_LEN];
    for (int i = 0; i < n; i++) {
        const InfoSection *s = &sections[i];
        bool open = !p->closed[i];
        info_header_fmt(s, open, buf, sizeof(buf));
        int hw = table_text_width(p->font, buf, p->font_size);
        if (hw > w) w = hw;
        if (!open) continue;
        for (int j = 0; j < s->n_items; j++) {
            int iw = info_item_width(&s->items[j], p->font, p->font_size);
            if (iw > w) w = iw;
        }
    }
    return w;
}

static int info_sections_height(const InfoPanel *p, const InfoSection *sections, int n) {
    if (!p || !sections) return 0;
    n = info_count(n);
    int h = 0;
    int line_h = info_line_h(p->font_size);
    for (int i = 0; i < n; i++) {
        const InfoSection *s = &sections[i];
        h += line_h;
        if (p->closed[i]) continue;
        for (int j = 0; j < s->n_items; j++)
            h += info_item_height(&s->items[j], p->font_size);
    }
    return h;
}

static int info_hit_section(const InfoPanel *p, Rectangle pane, const InfoSection *sections,
                            int n, Vector2 mouse) {
    if (!CheckCollisionPointRec(mouse, pane)) return -1;
    int line_h = info_line_h(p->font_size);
    int y = (int)pane.y + INFO_PAD - p->scroll;
    int x0 = (int)pane.x;
    int pw = (int)pane.width;
    for (int i = 0; i < n; i++) {
        const InfoSection *s = &sections[i];
        Rectangle hit = { (float)x0, (float)y, (float)pw, (float)line_h };
        if (CheckCollisionPointRec(mouse, hit))
            return i;
        y += line_h;
        if (p->closed[i]) continue;
        for (int j = 0; j < s->n_items; j++)
            y += info_item_height(&s->items[j], p->font_size);
    }
    return -1;
}

static void info_draw_item(const InfoPanel *p, const InfoItem *it, int x, int y) {
    if (it->kind == INFO_TABLE) {
        table_draw(x, y, &it->table);
        return;
    }
    char buf[INFO_LINE_LEN];
    snprintf(buf, sizeof(buf), "  %s: %s", it->key, it->value);
    table_text(p->font, buf, x, y, p->font_size, it->color);
}

static void info_panel_draw(InfoPanel *p, Rectangle pane, const InfoSection *sections, int n) {
    if (!p || !sections || pane.width <= 1.0f || pane.height <= 1.0f) return;
    n = info_count(n);
    if (n < 1) return;

    Vector2 mouse = GetMousePosition();
    int hit = info_hit_section(p, pane, sections, n, mouse);
    if (hit >= 0 && IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
        p->closed[hit] = !p->closed[hit];

    p->content_h = info_sections_height(p, sections, n);
    int line_h = info_line_h(p->font_size);
    int view_h = (int)pane.height - INFO_PAD * 2;
    int max_scroll = p->content_h - view_h;
    if (max_scroll < 0) max_scroll = 0;
    if (CheckCollisionPointRec(mouse, pane))
        p->scroll -= (int)GetMouseWheelMove() * line_h;
    p->scroll = info_clampi(p->scroll, 0, max_scroll);

    int x0 = (int)pane.x;
    int y0 = (int)pane.y;
    int pw = (int)pane.width;
    int ph = (int)pane.height;
    DrawRectangle(x0, y0, pw, ph, p->bg);

    int clip_w = pw;
    int clip_h = ph;
    if (clip_w < 0) clip_w = 0;
    if (clip_h < 0) clip_h = 0;
    BeginScissorMode(x0, y0, clip_w, clip_h);

    int x = x0 + INFO_PAD;
    int y = y0 + INFO_PAD - p->scroll;
    char buf[INFO_LINE_LEN];
    for (int i = 0; i < n; i++) {
        const InfoSection *s = &sections[i];
        bool open = !p->closed[i];
        Rectangle header = { (float)x0, (float)y, (float)pw, (float)line_h };
        if (CheckCollisionPointRec(mouse, header))
            DrawRectangle(x0, y, pw, line_h, p->hover);
        info_header_fmt(s, open, buf, sizeof(buf));
        table_text(p->font, buf, x, y, p->font_size, s->title_color);
        y += line_h;
        if (!open) continue;
        for (int j = 0; j < s->n_items; j++) {
            const InfoItem *it = &s->items[j];
            info_draw_item(p, it, x, y);
            y += info_item_height(it, p->font_size);
        }
    }

    EndScissorMode();
}

#endif
