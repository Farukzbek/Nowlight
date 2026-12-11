#pragma once
#include "lvgl.h"

// Turkce harfleri (Ç Ğ İ Ö Ş Ü ç ğ ı ö ş ü) iceren yazi tipleri. tools/gen_fonts.sh ile uretilir.
LV_FONT_DECLARE(lv_font_tr_12)
LV_FONT_DECLARE(lv_font_tr_14)
LV_FONT_DECLARE(lv_font_tr_16)
LV_FONT_DECLARE(lv_font_tr_20)
LV_FONT_DECLARE(lv_font_tr_24)

// Simge yazi tipleri (Font Awesome 5 Free Solid, SIL OFL / CC BY 4.0): lv_font_ico_16 / 24 / 40
LV_FONT_DECLARE(lv_font_ico_16)
LV_FONT_DECLARE(lv_font_ico_24)
LV_FONT_DECLARE(lv_font_ico_40)
#define ICO_BULB "\xEF\x83\xAB"
#define ICO_BED "\xEF\x88\xB6"
#define ICO_BOLT "\xEF\x83\xA7"
#define ICO_SUN "\xEF\x86\x85"
#define ICO_POWER "\xEF\x80\x91"
#define ICO_GEAR "\xEF\x80\x93"
#define ICO_BACK "\xEF\x81\x93"
#define ICO_EYE "\xEF\x81\xAE"
#define ICO_EYE_OFF "\xEF\x81\xB0"
#define ICO_UP "\xEF\x81\xA2"
#define ICO_DOWN "\xEF\x81\xA3"
#define ICO_WARN "\xEF\x81\xB1"
#define ICO_CHECK "\xEF\x80\x8C"
