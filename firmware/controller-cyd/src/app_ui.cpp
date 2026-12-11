#include <Arduino.h>
#include <lvgl.h>
#include "fonts.h"
#include "hal_cyd.h"
#include "panel_cfg.h"
#include "now_link.h"
#include "i18n.h"
#include "app_ui.h"

// Kapi paneli arayuzu (320x240, yatay).
//  - Ana ekran: 4'lu / 3'lu / 2'li / 1'li duzen; karolar tek ortak siraya gore dizilir. 3'lu, 2'li, 1'li duzende
//    sayfalar yana kaydirilir (alttaki noktalara dokunmak da sayfa degistirir).
//  - Ayar menusu (sag ustteki disli): DUZEN (duzen secimi + siralama + gizleme), EKRAN (parlaklik, otomatik parlaklik,
//    ekran kapanma), DURUM (sinyal gucu, kanal, dokunmatik kalibrasyonu).
//  - Komutlar mutlak degerdir; karsi cihazin ayni seq ile dondurdugu STATE ile onaylanir (now_link.cpp).

// Koyu, sade tema: notr gri kartlar, tek sicak vurgu rengi (acik durum). Kirmizi/yesil sadece uyari ve baglanti icin.
static const uint32_t C_BG = 0x0A0B0D, C_CARD = 0x15171A, C_CARD2 = 0x23262B, C_BORDER = 0x24272C, C_ACCENT = 0xFFB547;
static const uint32_t C_ACCENT_BG = 0x1F1A10, C_ACCENT_INK = 0x1A1200, C_TXT = 0xF2F3F5, C_TXT2 = 0x9A9EA6, C_TXT3 = 0x5C6068;
static const uint32_t C_GREEN = 0x34C759, C_RED = 0xFF453A, C_AMBER = 0xFFB547, C_SEG = 0x2E3138;
static const uint32_t C_WHITE = C_TXT, C_GREY = C_TXT2;
static const char *ITEM_ICO[4] = {ICO_BULB, ICO_BED, ICO_BOLT, ICO_SUN};
static const char *NAME_FULL[IT_COUNT] = T_ITEM_FULL;
static const char *NAME_SHORT[IT_COUNT] = T_ITEM_SHORT;

// ---------------------------------------------------------------- yardimcilar
static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t bg, int radius = 0, bool opaque = true) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
  lv_obj_set_style_bg_opa(o, opaque ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  lv_obj_set_style_radius(o, radius, 0);
  lv_obj_clear_flag(o, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));   // varsayilan: tiklanamaz
  return o;
}

static lv_obj_t *text(lv_obj_t *parent, const char *s, const lv_font_t *f, uint32_t col, int x, int y, int w = 0,
                      lv_text_align_t al = LV_TEXT_ALIGN_LEFT) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_text(l, s);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(col), 0);
  lv_obj_set_style_text_align(l, al, 0);
  lv_obj_set_pos(l, x, y);
  if (w) { lv_obj_set_width(l, w); lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP); }
  return l;
}

// Renk degisimlerini yumusatan ortak gecis (acik/kapali, secili/degil)
static lv_style_t s_trans;
static bool s_transInit = false;
static void add_trans(lv_obj_t *o) {
  if (!s_transInit) {
    static const lv_style_prop_t props[] = {LV_STYLE_BG_COLOR, LV_STYLE_BORDER_COLOR, LV_STYLE_TEXT_COLOR, LV_STYLE_SHADOW_OPA, LV_STYLE_PROP_INV};
    static lv_style_transition_dsc_t dsc;
    lv_style_transition_dsc_init(&dsc, props, lv_anim_path_ease_out, 220, 0, nullptr);
    lv_style_init(&s_trans);
    lv_style_set_transition(&s_trans, &dsc);
    s_transInit = true;
  }
  lv_obj_add_style(o, &s_trans, 0);
}

// simge (Font Awesome) etiketi
static lv_obj_t *icon(lv_obj_t *parent, const char *glyph, const lv_font_t *f, uint32_t col) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_text(l, glyph);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(col), 0);
  return l;
}

static void clickable(lv_obj_t *o, lv_event_cb_t cb, intptr_t user, lv_event_code_t code = LV_EVENT_CLICKED) {
  lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(o, cb, code, (void *)user);
}

// ayar ekranlarinda gruplu kart ve ince ayirici cizgi
static lv_obj_t *card(lv_obj_t *parent, int x, int y, int w, int h) {
  lv_obj_t *c = box(parent, x, y, w, h, C_CARD, 14);
  lv_obj_set_style_border_width(c, 1, 0);
  lv_obj_set_style_border_color(c, lv_color_hex(C_BORDER), 0);
  return c;
}
static void sep(lv_obj_t *parent, int x, int y, int w) { box(parent, x, y, w, 1, C_BORDER); }

// ---------------------------------------------------------------- durum
static bool s_on[3] = {false, false, false};     // ekranda gosterilen durum
static bool s_conf[3] = {false, false, false};   // cihazin son bildirdigi durum (komut ulasmazsa buna doneriz)
static lv_obj_t *s_main = nullptr, *s_set = nullptr;

static bool hidden(int it) { return g_set.hiddenMask & (1 << it); }

// gorunen karolar (siraya gore, gizliler cikarilmis)
static int s_vis[IT_COUNT];
static int s_nvis = 0;
static void compute_vis() {
  s_nvis = 0;
  for (int i = 0; i < IT_COUNT; i++) if (!hidden(g_set.order[i])) s_vis[s_nvis++] = g_set.order[i];
}

// "Tum isiklar" sadece gorunen cihazlari sayar ve onlari yonetir.
static void count_devices(int &cnt, int &tot) {
  cnt = 0; tot = 0;
  for (int d = 0; d < 3; d++) if (!hidden(d)) { tot++; if (s_on[d]) cnt++; }
}

static void item_state(int it, bool &on, char *stat, size_t n) {
  if (it < IT_ALL) {
    on = s_on[it];
    snprintf(stat, n, "%s", on ? T_ON : T_OFF);
  } else {
    int cnt, tot;
    count_devices(cnt, tot);
    on = cnt > 0;
    if (on) snprintf(stat, n, T_N_ON, cnt, tot);
    else snprintf(stat, n, "%s", T_OFF);
  }
}

// ---------------------------------------------------------------- ana ekran: karolar
struct TileUi { lv_obj_t *tile, *circle, *icon, *name, *stat; };
static TileUi s_t[IT_COUNT];

static void refresh_tile(int it) {
  TileUi &t = s_t[it];
  if (!t.tile) return;
  bool on;
  char stat[24];
  item_state(it, on, stat, sizeof(stat));
  lv_obj_set_style_bg_color(t.tile, lv_color_hex(on ? C_ACCENT_BG : C_CARD), 0);
  lv_obj_set_style_border_color(t.tile, lv_color_hex(on ? 0x8A6424 : C_BORDER), 0);
  lv_obj_set_style_bg_color(t.circle, lv_color_hex(on ? C_ACCENT : C_CARD2), 0);
  lv_obj_set_style_shadow_opa(t.circle, on ? LV_OPA_40 : LV_OPA_TRANSP, 0);
  lv_obj_set_style_text_color(t.icon, lv_color_hex(on ? C_ACCENT_INK : C_TXT3), 0);
  lv_obj_set_style_text_color(t.name, lv_color_hex(on ? C_TXT : 0xC9CBD0), 0);
  lv_label_set_text(t.stat, stat);
  lv_obj_set_style_text_color(t.stat, lv_color_hex(on ? C_ACCENT : C_TXT3), 0);
}

static void refresh_tiles() { for (int i = 0; i < IT_COUNT; i++) refresh_tile(i); }

static void tile_cb(lv_event_t *e) {
  const int it = (int)(intptr_t)lv_event_get_user_data(e);
  if (it < IT_ALL) {
    s_on[it] = !s_on[it];
    now_send_set(it, s_on[it]);
    Serial.printf("[ui] %s -> %s\n", NAME_SHORT[it], s_on[it] ? "ACIK" : "KAPALI");
  } else {
    int cnt, tot;
    count_devices(cnt, tot);
    if (!tot) return;
    const bool target = (cnt == 0);   // hic aciksa hepsini ac, degilse hepsini kapat
    for (int d = 0; d < 3; d++) if (!hidden(d)) { s_on[d] = target; now_send_set(d, target); }
    Serial.printf("[ui] TUM ISIKLAR -> %s\n", target ? "ACIK" : "KAPALI");
  }
  refresh_tiles();
}

// j: sayfadaki sira; duzene gore konum ve gorunum modu (s = kucuk yatay, c = dar sutun, b = buyuk)
static void geom(int j, int &x, int &y, int &w, int &h, char &mode) {
  switch (g_set.layout) {
    case 4: x = 10 + (j % 2) * 154; y = 4 + (j / 2) * 104; w = 146; h = 96; mode = 's'; break;
    case 3: x = 11 + j * 102; y = 4; w = 96; h = 184; mode = 'c'; break;
    case 2: x = 10 + j * 154; y = 4; w = 146; h = 184; mode = 'b'; break;
    default: x = 34; y = 4; w = 252; h = 184; mode = 'b'; break;
  }
}

static void make_tile(lv_obj_t *parent, int it, int j) {
  int x, y, w, h;
  char mode;
  geom(j, x, y, w, h, mode);
  TileUi &t = s_t[it];
  t.tile = box(parent, x, y, w, h, C_CARD, 18);
  lv_obj_set_style_border_width(t.tile, 1, 0);
  lv_obj_set_style_border_color(t.tile, lv_color_hex(C_BORDER), 0);
  lv_obj_set_style_bg_color(t.tile, lv_color_hex(0x202328), LV_STATE_PRESSED);
  add_trans(t.tile);
  clickable(t.tile, tile_cb, it);

  const lv_font_t *icoFont;
  int d, cy;
  if (mode == 's') {
    d = 46; icoFont = &lv_font_ico_24;
    t.circle = box(t.tile, 14, (h - d) / 2 - 1, d, d, C_CARD2, LV_RADIUS_CIRCLE);
    t.name = text(t.tile, NAME_SHORT[it], &lv_font_tr_14, C_TXT, 70, h / 2 - 20, w - 76);
    t.stat = text(t.tile, "", &lv_font_tr_12, C_TXT3, 70, h / 2 + 3, w - 76);
  } else if (mode == 'c') {
    d = 60; icoFont = &lv_font_ico_24; cy = 34;
    t.circle = box(t.tile, (w - d) / 2, cy, d, d, C_CARD2, LV_RADIUS_CIRCLE);
    t.name = text(t.tile, NAME_SHORT[it], &lv_font_tr_14, C_TXT, 2, cy + d + 14, w - 4, LV_TEXT_ALIGN_CENTER);
    t.stat = text(t.tile, "", &lv_font_tr_12, C_TXT3, 2, cy + d + 36, w - 4, LV_TEXT_ALIGN_CENTER);
  } else {
    d = (w > 200) ? 84 : 72; icoFont = &lv_font_ico_40;
    cy = (h - (d + 12 + 20 + 6 + 16)) / 2;
    t.circle = box(t.tile, (w - d) / 2, cy, d, d, C_CARD2, LV_RADIUS_CIRCLE);
    t.name = text(t.tile, NAME_FULL[it], &lv_font_tr_16, C_TXT, 4, cy + d + 12, w - 8, LV_TEXT_ALIGN_CENTER);
    t.stat = text(t.tile, "", &lv_font_tr_14, C_TXT3, 4, cy + d + 38, w - 8, LV_TEXT_ALIGN_CENTER);
  }
  lv_obj_set_style_shadow_color(t.circle, lv_color_hex(C_ACCENT), 0);
  lv_obj_set_style_shadow_width(t.circle, 20, 0);
  lv_obj_set_style_shadow_opa(t.circle, LV_OPA_TRANSP, 0);
  add_trans(t.circle);
  add_trans(t.name);
  add_trans(t.stat);
  t.icon = icon(t.circle, ITEM_ICO[it], icoFont, C_TXT3);
  lv_obj_center(t.icon);
  add_trans(t.icon);
}

// ---------------------------------------------------------------- ana ekran: ust cubuk, noktalar, oklar
static lv_obj_t *s_tv = nullptr, *s_pageTile[IT_COUNT];
static lv_obj_t *s_dotObj[IT_COUNT], *s_arrL = nullptr, *s_arrR = nullptr;
static lv_obj_t *s_linkDot = nullptr, *s_linkWarn = nullptr, *s_linkText = nullptr;
static int s_pages = 1, s_page = 0;
static uint8_t s_lastDown = 0xFF;

static void update_page_ui() {
  for (int p = 0; p < s_pages; p++) {
    const bool a = p == s_page;
    lv_obj_set_style_bg_color(s_dotObj[p], lv_color_hex(a ? C_ACCENT : 0x3A3D44), 0);
    lv_obj_set_width(s_dotObj[p], a ? 18 : 6);
    lv_obj_align(s_dotObj[p], LV_ALIGN_CENTER, 0, 0);
  }
  if (s_arrL) lv_obj_set_style_text_color(s_arrL, lv_color_hex(s_page > 0 ? C_TXT2 : 0x33363B), 0);
  if (s_arrR) lv_obj_set_style_text_color(s_arrR, lv_color_hex(s_page < s_pages - 1 ? C_TXT2 : 0x33363B), 0);
}

static void goto_page(int p) {
  if (p < 0 || p >= s_pages || !s_tv) return;
  lv_obj_set_tile_id(s_tv, p, 0, LV_ANIM_ON);
}

static void page_changed_cb(lv_event_t *) {
  lv_obj_t *act = lv_tileview_get_tile_act(s_tv);
  for (int p = 0; p < s_pages; p++) if (s_pageTile[p] == act) s_page = p;
  update_page_ui();
}

static void dot_cb(lv_event_t *e) { goto_page((int)(intptr_t)lv_event_get_user_data(e)); }
static void arrow_cb(lv_event_t *e) { goto_page(s_page + (int)(intptr_t)lv_event_get_user_data(e)); }

static void update_link_bar() {
  if (!s_linkText) return;
  const uint8_t down = now_link_down_mask();
  if (down == s_lastDown) return;
  s_lastDown = down;
  if (!down) {
    lv_obj_clear_flag(s_linkDot, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_linkWarn, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(s_linkText, T_CONNECTED);
    lv_obj_set_style_text_color(s_linkText, lv_color_hex(C_TXT3), 0);
    lv_obj_set_x(s_linkText, 24);
  } else {
    lv_obj_add_flag(s_linkDot, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_linkWarn, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(s_linkText, down == 3 ? T_WARN_BOTH : (down & 1) ? T_WARN_HUB : T_WARN_BED);
    lv_obj_set_style_text_color(s_linkText, lv_color_hex(C_AMBER), 0);
    lv_obj_set_x(s_linkText, 30);
  }
}

static void show_settings();

static void gear_cb(lv_event_t *) { show_settings(); }

static void build_main() {
  memset(s_t, 0, sizeof(s_t));
  s_main = lv_obj_create(nullptr);
  lv_obj_remove_style_all(s_main);
  lv_obj_set_size(s_main, SCREEN_W, SCREEN_H);
  lv_obj_set_style_bg_color(s_main, lv_color_hex(C_BG), 0);
  lv_obj_set_style_bg_opa(s_main, LV_OPA_COVER, 0);
  lv_obj_clear_flag(s_main, LV_OBJ_FLAG_SCROLLABLE);

  compute_vis();
  const int per = g_set.layout;
  s_pages = (s_nvis + per - 1) / per;
  if (s_pages < 1) s_pages = 1;
  s_page = 0;

  s_tv = lv_tileview_create(s_main);
  lv_obj_remove_style_all(s_tv);
  lv_obj_set_pos(s_tv, 0, 30);
  lv_obj_set_size(s_tv, SCREEN_W, SCREEN_H - 30);
  lv_obj_set_style_bg_opa(s_tv, LV_OPA_TRANSP, 0);
  lv_obj_set_scrollbar_mode(s_tv, LV_SCROLLBAR_MODE_OFF);
  for (int p = 0; p < s_pages; p++) {
    lv_dir_t dir = (s_pages == 1) ? LV_DIR_NONE : (p == 0) ? LV_DIR_RIGHT : (p == s_pages - 1) ? LV_DIR_LEFT : LV_DIR_HOR;
    s_pageTile[p] = lv_tileview_add_tile(s_tv, p, 0, dir);
    // remove_style_all burada KULLANMA: tileview'in verdigi boyut/konum yerel stil oldugu icin onunla silinir
    lv_obj_set_style_bg_opa(s_pageTile[p], LV_OPA_TRANSP, 0);
  }
  for (int k = 0; k < s_nvis; k++) make_tile(s_pageTile[k / per], s_vis[k], k % per);
  lv_obj_add_event_cb(s_tv, page_changed_cb, LV_EVENT_VALUE_CHANGED, nullptr);

  // ust cubuk: baglanti durumu + disli
  s_linkDot = box(s_main, 14, 12, 6, 6, C_GREEN, LV_RADIUS_CIRCLE);
  s_linkWarn = icon(s_main, ICO_WARN, &lv_font_ico_16, C_AMBER);
  lv_obj_set_pos(s_linkWarn, 12, 7);
  s_linkText = text(s_main, "", &lv_font_tr_12, C_TXT3, 24, 8, 230);
  s_lastDown = 0xFF;
  update_link_bar();
  lv_obj_t *gear = box(s_main, SCREEN_W - 52, 0, 52, 40, 0, 0, false);
  clickable(gear, gear_cb, 0);
  lv_obj_t *gl = icon(gear, ICO_GEAR, &lv_font_ico_16, C_TXT2);
  lv_obj_align(gl, LV_ALIGN_CENTER, 0, -2);

  // sayfa noktalari (dokununca sayfa degisir)
  memset(s_dotObj, 0, sizeof(s_dotObj));
  if (s_pages > 1) {
    const int pitch = 18, w = s_pages * pitch;
    for (int p = 0; p < s_pages; p++) {
      lv_obj_t *hit = box(s_main, (SCREEN_W - w) / 2 + p * pitch, 208, pitch, 28, 0, 0, false);
      clickable(hit, dot_cb, p);
      s_dotObj[p] = box(hit, (pitch - 6) / 2, 11, 6, 6, 0x3A3D44, LV_RADIUS_CIRCLE);
      lv_obj_set_style_radius(s_dotObj[p], 3, 0);
    }
  }
  // 1'li duzende kenarlarda ok alanlari
  s_arrL = s_arrR = nullptr;
  if (g_set.layout == 1 && s_pages > 1) {
    for (int k = 0; k < 2; k++) {
      lv_obj_t *z = box(s_main, k ? SCREEN_W - 30 : 2, 90, 28, 72, 0, 0, false);
      clickable(z, arrow_cb, k ? 1 : -1);
      lv_obj_t *l = lv_label_create(z);
      lv_label_set_text(l, k ? LV_SYMBOL_RIGHT : LV_SYMBOL_LEFT);
      lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0);
      lv_obj_center(l);
      (k ? s_arrR : s_arrL) = l;
    }
  }
  if (s_pages > 1) update_page_ui();
  refresh_tiles();
}

// ---------------------------------------------------------------- ekran kapanma / parlaklik
extern bool g_ui_freeze;   // gelistirme: ekran goruntusu alirken durum degisimi/ekran kapanmasi durur
static bool s_off = false;
static float s_autoPct = 70;
static int s_lastBl = -1;

static void apply_backlight() {
  int p = s_off ? 0 : (g_set.autoBright ? (int)s_autoPct : g_set.brightness);
  if (p == s_lastBl) return;
  s_lastBl = p;
  hal_set_backlight(p);
}

static void wake_cb() {
  if (!s_off) return;
  s_off = false;
  hal_set_screen_off(false);
  apply_backlight();
  lv_disp_trig_activity(nullptr);
  now_query();
}

static void idle_tick(lv_timer_t *) {
  if (g_ui_freeze) return;
  if (g_set.autoBright) s_autoPct += (hal_light_percent() - s_autoPct) * 0.25f;
  const uint16_t secs = OFF_SECS[g_set.offIdx];
  const bool want = secs > 0 && lv_disp_get_inactive_time(nullptr) >= (uint32_t)secs * 1000UL;
  if (want != s_off) {
    s_off = want;
    hal_set_screen_off(s_off);
    if (!s_off) now_query();
    Serial.printf("[scr] ekran %s\n", s_off ? "kapali" : "acik");
  }
  apply_backlight();
}

// ---------------------------------------------------------------- ESP-NOW durum akisi
bool g_ui_freeze = false;

static void now_tick(lv_timer_t *) {
  if (g_ui_freeze) return;
  uint8_t st[4];
  if (now_take_state(st)) {
    for (int k = 0; k < 3; k++) {
      if (st[k] == 0xFF) continue;   // bu cihaz henuz bildirilmedi: son bilinen durumu koru
      s_conf[k] = st[k];
      s_on[k] = st[k];
    }
    refresh_tiles();
  }
  if (now_take_failed()) {           // komut ulasmadi: ekrani gercek duruma dondur
    for (int k = 0; k < 3; k++) s_on[k] = s_conf[k];
    refresh_tiles();
  }
  update_link_bar();
}

// ================================================================ AYAR MENUSU
static lv_obj_t *s_tabBtn[3], *s_tabLbl[3], *s_tabBox[3];
static lv_obj_t *s_card[4], *s_cardIcon[4][4], *s_cardLbl[4], *s_rows = nullptr;
static lv_obj_t *s_slider = nullptr, *s_switch = nullptr, *s_btnm = nullptr, *s_stVal[3];
static lv_timer_t *s_stTimer = nullptr;
static int s_tab = 0;

static void leave_settings();

static void back_cb(lv_event_t *) { leave_settings(); }

// ---- DUZEN sekmesi ----
static const int CARD_LAYOUT[4] = {4, 3, 2, 1};

static void style_cards() {
  for (int k = 0; k < 4; k++) {
    const bool sel = g_set.layout == CARD_LAYOUT[k];
    lv_obj_set_style_bg_color(s_card[k], lv_color_hex(sel ? C_ACCENT_BG : C_CARD), 0);
    lv_obj_set_style_border_color(s_card[k], lv_color_hex(sel ? 0x8A6424 : C_BORDER), 0);
    lv_obj_set_style_text_color(s_cardLbl[k], lv_color_hex(sel ? C_TXT : C_TXT2), 0);
    for (int r = 0; r < 4; r++) if (s_cardIcon[k][r]) lv_obj_set_style_bg_color(s_cardIcon[k][r], lv_color_hex(sel ? C_ACCENT : 0x4A4D54), 0);
  }
}

static void card_cb(lv_event_t *e) {
  g_set.layout = CARD_LAYOUT[(int)(intptr_t)lv_event_get_user_data(e)];
  settings_save();
  style_cards();
}

static void rows_rebuild();
static void rows_async(void *) { rows_rebuild(); }

static void move_cb(lv_event_t *e) {
  const int code = (int)(intptr_t)lv_event_get_user_data(e);   // pos*2 + (1 = asagi)
  const int pos = code >> 1, np = pos + ((code & 1) ? 1 : -1);
  if (np < 0 || np >= IT_COUNT) return;
  const uint8_t t = g_set.order[pos];
  g_set.order[pos] = g_set.order[np];
  g_set.order[np] = t;
  settings_save();
  lv_async_call(rows_async, nullptr);
}

static void eye_cb(lv_event_t *e) {
  const int it = (int)(intptr_t)lv_event_get_user_data(e);
  if (!hidden(it)) {
    int visible = 0;
    for (int i = 0; i < IT_COUNT; i++) if (!hidden(i)) visible++;
    if (visible <= 1) return;                 // en az bir karo gorunur kalir
    g_set.hiddenMask |= (1 << it);
  } else {
    g_set.hiddenMask &= ~(1 << it);
  }
  settings_save();
  lv_async_call(rows_async, nullptr);
}

static void rows_rebuild() {
  if (!s_rows) return;
  lv_obj_clean(s_rows);
  for (int pos = 0; pos < IT_COUNT; pos++) {
    const int it = g_set.order[pos];
    const int y = 4 + pos * 38;
    const bool hid = hidden(it);
    lv_obj_t *r = card(s_rows, 118, y, 194, 34);
    lv_obj_set_style_radius(r, 12, 0);
    icon(r, ITEM_ICO[it], &lv_font_ico_16, hid ? C_TXT3 : C_ACCENT);
    lv_obj_set_pos(lv_obj_get_child(r, -1), 10, 8);
    text(r, NAME_SHORT[it], &lv_font_tr_14, hid ? C_TXT3 : C_TXT, 34, 8, 66);
    for (int k = 0; k < 2; k++) {
      const bool ok = k ? pos < IT_COUNT - 1 : pos > 0;
      lv_obj_t *b = box(r, k ? 132 : 102, 4, 28, 26, C_CARD2, 8);
      lv_obj_t *l = icon(b, k ? ICO_DOWN : ICO_UP, &lv_font_ico_16, ok ? C_TXT : 0x40434A);
      lv_obj_center(l);
      if (ok) { clickable(b, move_cb, pos * 2 + k); lv_obj_set_style_bg_color(b, lv_color_hex(0x30343B), LV_STATE_PRESSED); }
    }
    lv_obj_t *eye = box(r, 162, 0, 32, 34, 0, 0, false);
    clickable(eye, eye_cb, it);
    lv_obj_t *el = icon(eye, hid ? ICO_EYE_OFF : ICO_EYE, &lv_font_ico_16, hid ? C_TXT3 : C_TXT2);
    lv_obj_center(el);
  }
}

static void build_tab_layout(lv_obj_t *tab) {
  static const char *LAY[4] = T_LAYOUTS;
  memset(s_cardIcon, 0, sizeof(s_cardIcon));
  for (int k = 0; k < 4; k++) {
    s_card[k] = card(tab, 8, 4 + k * 38, 102, 34);
    lv_obj_set_style_radius(s_card[k], 12, 0);
    clickable(s_card[k], card_cb, k);
    lv_obj_t *ic = box(s_card[k], 12, 7, 26, 18, 0, 0, false);
    const int lay = CARD_LAYOUT[k];
    if (lay == 4) for (int r = 0; r < 4; r++) s_cardIcon[k][r] = box(ic, (r % 2) * 13, (r / 2) * 10, 11, 7, 0x4A4D54, 2);
    if (lay == 3) for (int r = 0; r < 3; r++) s_cardIcon[k][r] = box(ic, r * 9, 0, 7, 17, 0x4A4D54, 2);
    if (lay == 2) for (int r = 0; r < 2; r++) s_cardIcon[k][r] = box(ic, r * 13, 0, 11, 17, 0x4A4D54, 2);
    if (lay == 1) s_cardIcon[k][0] = box(ic, 0, 0, 24, 17, 0x4A4D54, 2);
    s_cardLbl[k] = text(s_card[k], LAY[k], &lv_font_tr_14, C_TXT2, 48, 7, 50);
  }
  style_cards();
  s_rows = box(tab, 0, 0, 320, 168, 0, 0, false);
  rows_rebuild();
}

// ---- EKRAN sekmesi ----
static void slider_cb(lv_event_t *e) {
  g_set.brightness = lv_slider_get_value(s_slider);
  apply_backlight();
  if (lv_event_get_code(e) == LV_EVENT_RELEASED) settings_save();
}

static void style_slider() {
  const bool dis = g_set.autoBright;
  lv_obj_set_style_opa(s_slider, dis ? LV_OPA_40 : LV_OPA_COVER, 0);
}

static void auto_cb(lv_event_t *) {
  g_set.autoBright = lv_obj_has_state(s_switch, LV_STATE_CHECKED);
  s_lastBl = -1;
  apply_backlight();
  settings_save();
  style_slider();
}

static void off_cb(lv_event_t *) {
  const uint32_t id = lv_btnmatrix_get_selected_btn(s_btnm);
  if (id < 4) { g_set.offIdx = id; settings_save(); }
}

static void flip_cb(lv_event_t *e) {
  g_set.flip = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);
  settings_save();
  hal_set_flip(g_set.flip);
}

static lv_obj_t *make_switch(lv_obj_t *tab, int x, int y, bool on, lv_event_cb_t cb) {
  lv_obj_t *sw = lv_switch_create(tab);
  lv_obj_set_pos(sw, x, y);
  lv_obj_set_size(sw, 44, 24);
  lv_obj_set_style_bg_color(sw, lv_color_hex(0x3A3D44), LV_PART_MAIN);
  lv_obj_set_style_bg_color(sw, lv_color_hex(C_ACCENT), (lv_style_selector_t)(LV_PART_INDICATOR | LV_STATE_CHECKED));
  lv_obj_set_style_bg_color(sw, lv_color_hex(C_WHITE), LV_PART_KNOB);
  lv_obj_set_style_anim_time(sw, 180, 0);
  if (on) lv_obj_add_state(sw, LV_STATE_CHECKED);
  lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, nullptr);
  return sw;
}

static void build_tab_screen(lv_obj_t *tab) {
  static const char *OFF4[4] = T_OFF_OPTS;
  static const char *OPTS[5];
  for (int i = 0; i < 4; i++) OPTS[i] = OFF4[i];
  OPTS[4] = "";

  lv_obj_t *c = card(tab, 8, 2, 304, 102);
  sep(c, 14, 33, 276);
  sep(c, 14, 67, 276);
  text(c, T_BRIGHT, &lv_font_tr_14, C_TXT, 14, 8);
  s_slider = lv_slider_create(c);
  lv_obj_set_pos(s_slider, 120, 14);
  lv_obj_set_size(s_slider, 166, 6);
  lv_slider_set_range(s_slider, 5, 100);
  lv_slider_set_value(s_slider, g_set.brightness, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(s_slider, lv_color_hex(0x33363D), LV_PART_MAIN);
  lv_obj_set_style_bg_color(s_slider, lv_color_hex(C_ACCENT), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(s_slider, lv_color_hex(C_WHITE), LV_PART_KNOB);
  lv_obj_set_style_pad_all(s_slider, 6, LV_PART_KNOB);
  lv_obj_add_event_cb(s_slider, slider_cb, LV_EVENT_VALUE_CHANGED, nullptr);
  lv_obj_add_event_cb(s_slider, slider_cb, LV_EVENT_RELEASED, nullptr);

  text(c, T_AUTO, &lv_font_tr_14, C_TXT, 14, 37);
  text(c, T_AUTO_SUB, &lv_font_tr_12, C_TXT3, 14, 52);
  s_switch = make_switch(c, 246, 39, g_set.autoBright, auto_cb);
  style_slider();

  text(c, T_FLIP, &lv_font_tr_14, C_TXT, 14, 76);
  make_switch(c, 246, 73, g_set.flip, flip_cb);

  text(tab, T_SCREEN_OFF, &lv_font_tr_12, C_TXT2, 12, 111);
  s_btnm = lv_btnmatrix_create(tab);
  lv_btnmatrix_set_map(s_btnm, OPTS);
  lv_obj_set_pos(s_btnm, 8, 130);
  lv_obj_set_size(s_btnm, 304, 32);
  lv_btnmatrix_set_btn_ctrl_all(s_btnm, LV_BTNMATRIX_CTRL_CHECKABLE);
  lv_btnmatrix_set_one_checked(s_btnm, true);
  lv_btnmatrix_set_btn_ctrl(s_btnm, g_set.offIdx, LV_BTNMATRIX_CTRL_CHECKED);
  lv_obj_set_style_bg_opa(s_btnm, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(s_btnm, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(s_btnm, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_column(s_btnm, 4, LV_PART_MAIN);
  lv_obj_set_style_bg_color(s_btnm, lv_color_hex(C_CARD), LV_PART_ITEMS);
  lv_obj_set_style_bg_color(s_btnm, lv_color_hex(C_ACCENT_BG), (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_CHECKED));
  lv_obj_set_style_border_width(s_btnm, 1, LV_PART_ITEMS);
  lv_obj_set_style_border_color(s_btnm, lv_color_hex(C_BORDER), LV_PART_ITEMS);
  lv_obj_set_style_border_color(s_btnm, lv_color_hex(0x8A6424), (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_CHECKED));
  lv_obj_set_style_shadow_width(s_btnm, 0, LV_PART_ITEMS);
  lv_obj_set_style_radius(s_btnm, 10, LV_PART_ITEMS);
  lv_obj_set_style_text_font(s_btnm, &lv_font_tr_12, LV_PART_ITEMS);
  lv_obj_set_style_text_color(s_btnm, lv_color_hex(C_TXT2), LV_PART_ITEMS);
  lv_obj_set_style_text_color(s_btnm, lv_color_hex(C_ACCENT), (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_CHECKED));
  lv_obj_add_event_cb(s_btnm, off_cb, LV_EVENT_VALUE_CHANGED, nullptr);
}

// ---- DURUM sekmesi ----
static uint32_t rssi_color(int8_t r) { return r > -65 ? C_GREEN : r > -78 ? C_AMBER : C_RED; }

static void status_update() {
  char b[24];
  uint32_t age;
  const uint8_t down = now_link_down_mask();
  for (int k = 0; k < 2; k++) {          // 0 = masa dugumu, 1 = yatak dugumu
    const int8_t r = now_rssi(k, &age);
    if (r && age < 30000) {
      snprintf(b, sizeof(b), "%d dBm", r);
      lv_label_set_text(s_stVal[k], b);
      lv_obj_set_style_text_color(s_stVal[k], lv_color_hex(rssi_color(r)), 0);
    } else {
      const bool dn = down & (1 << k);
      lv_label_set_text(s_stVal[k], dn ? T_ST_NONE : "--");
      lv_obj_set_style_text_color(s_stVal[k], lv_color_hex(dn ? C_RED : C_GREY), 0);
    }
  }
  snprintf(b, sizeof(b), "%d", now_channel());
  lv_label_set_text(s_stVal[2], b);
}

static void status_tick(lv_timer_t *) {
  static int n = 0;
  status_update();
  if (++n % 4 == 0) now_query();         // 2 sn'de bir taze sinyal orneği
}

static void cal_cb(lv_event_t *) { hal_request_calibration(); }

static void build_tab_status(lv_obj_t *tab) {
  static const char *NAMES[3] = {T_ST_DESK, T_ST_BED, T_ST_CHANNEL};
  lv_obj_t *c = card(tab, 8, 2, 304, 98);
  sep(c, 14, 32, 276);
  sep(c, 14, 65, 276);
  for (int i = 0; i < 3; i++) {
    text(c, NAMES[i], &lv_font_tr_14, C_TXT, 14, 8 + i * 33);
    s_stVal[i] = text(c, "--", &lv_font_tr_14, C_TXT, 150, 8 + i * 33, 138, LV_TEXT_ALIGN_RIGHT);
  }
  lv_obj_t *b = box(tab, 8, 110, 304, 40, C_CARD, 14);
  lv_obj_set_style_border_width(b, 1, 0);
  lv_obj_set_style_border_color(b, lv_color_hex(C_BORDER), 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(C_CARD2), LV_STATE_PRESSED);
  clickable(b, cal_cb, 0);
  lv_obj_t *bl = text(b, T_CAL, &lv_font_tr_14, C_TXT, 0, 0);
  lv_obj_center(bl);
  text(tab, T_VERSION, &lv_font_tr_12, C_TXT3, 8, 154, 304, LV_TEXT_ALIGN_CENTER);
  status_update();
}

// ---- sekmeler ----
static void select_tab(int t) {
  s_tab = t;
  for (int i = 0; i < 3; i++) {
    lv_obj_set_style_bg_color(s_tabBtn[i], lv_color_hex(i == t ? C_SEG : C_CARD), 0);
    lv_obj_set_style_text_color(s_tabLbl[i], lv_color_hex(i == t ? C_TXT : C_TXT3), 0);
    if (i == t) lv_obj_clear_flag(s_tabBox[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_tabBox[i], LV_OBJ_FLAG_HIDDEN);
  }
  const bool st = (t == 2);
  now_rssi_enable(st);                   // sinyal olcumu sadece durum sekmesi acikken
  if (st && !s_stTimer) { s_stTimer = lv_timer_create(status_tick, 500, nullptr); now_query(); }
  if (!st && s_stTimer) { lv_timer_del(s_stTimer); s_stTimer = nullptr; }
}

static void tab_cb(lv_event_t *e) { select_tab((int)(intptr_t)lv_event_get_user_data(e)); }

#ifdef UI_DEBUG
#define MEMLOG(tag) Serial.printf("[mem] %-14s free=%u max=%u min=%u\n", tag, ESP.getFreeHeap(), ESP.getMaxAllocHeap(), ESP.getMinFreeHeap())
#else
#define MEMLOG(tag)
#endif

static void show_settings() {
  static const char *TABS[3] = T_TABS;
  MEMLOG("settings-baslar");
  s_set = lv_obj_create(nullptr);
  lv_obj_remove_style_all(s_set);
  lv_obj_set_size(s_set, SCREEN_W, SCREEN_H);
  lv_obj_set_style_bg_color(s_set, lv_color_hex(C_BG), 0);
  lv_obj_set_style_bg_opa(s_set, LV_OPA_COVER, 0);
  lv_obj_clear_flag(s_set, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t *back = box(s_set, 0, 0, 56, 38, 0, 0, false);
  clickable(back, back_cb, 0);
  lv_obj_t *bl = icon(back, ICO_BACK, &lv_font_ico_16, C_TXT);
  lv_obj_align(bl, LV_ALIGN_CENTER, -2, 0);
  text(s_set, T_SETTINGS, &lv_font_tr_16, C_TXT, 48, 8);

  box(s_set, 8, 40, 304, 30, C_CARD, 11);   // sekme seridi (segmentli kontrol)
  for (int i = 0; i < 3; i++) {
    s_tabBtn[i] = box(s_set, 10 + i * 100, 42, 100, 26, C_CARD, 9);
    add_trans(s_tabBtn[i]);
    clickable(s_tabBtn[i], tab_cb, i);
    s_tabLbl[i] = text(s_tabBtn[i], TABS[i], &lv_font_tr_12, C_TXT3, 0, 0);
    add_trans(s_tabLbl[i]);
    lv_obj_center(s_tabLbl[i]);
    s_tabBox[i] = box(s_set, 0, 74, SCREEN_W, 166, 0, 0, false);
  }
  MEMLOG("sekmeler-oncesi");
  build_tab_layout(s_tabBox[0]);
  MEMLOG("duzen-sekmesi");
  build_tab_screen(s_tabBox[1]);
  MEMLOG("ekran-sekmesi");
  build_tab_status(s_tabBox[2]);
  MEMLOG("durum-sekmesi");
  select_tab(0);
  lv_scr_load_anim(s_set, LV_SCR_LOAD_ANIM_MOVE_LEFT, 220, 0, false);
  MEMLOG("yuklendi");
}

static void leave_settings() {
  if (s_stTimer) { lv_timer_del(s_stTimer); s_stTimer = nullptr; }
  now_rssi_enable(false);
  lv_obj_t *oldMain = s_main;
  s_rows = nullptr;
  build_main();                          // duzen / sira / gizleme degismis olabilir
  lv_scr_load_anim(s_main, LV_SCR_LOAD_ANIM_MOVE_RIGHT, 220, 0, true);   // true: ayar ekrani animasyon bitince silinir
  s_set = nullptr;
  if (oldMain) lv_obj_del_async(oldMain);
}

// ---------------------------------------------------------------- baslatma
void ui_init(void) {
  hal_set_wake_cb(wake_cb);
  s_autoPct = hal_light_percent();
  build_main();
  lv_scr_load(s_main);
  lv_timer_create(now_tick, 200, nullptr);
  lv_timer_create(idle_tick, 200, nullptr);
  apply_backlight();
}

#ifdef UI_DEBUG
// gelistirme: seriden durum enjekte etmek icin
void ui_debug_set(int dev, bool on) {
  if (dev < 0 || dev > 2) return;
  s_on[dev] = on;
  s_conf[dev] = on;
  refresh_tiles();
}
#endif
