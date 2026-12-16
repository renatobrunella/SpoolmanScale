#include "ui/label_buttons.h"

#include "app/deferred_actions.h"
#include "hardware/sd_logger.h"
#include "lang.h"
#include "ui/theme.h"

void addLabelPrintButtons(lv_obj_t* hdr, lv_obj_t* title) {
  lv_obj_set_width(title, 120);
  lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
  lv_obj_align(title, LV_ALIGN_LEFT_MID, 14, 0);
  for (int i = 0; i < 2; i++) {
    const bool filament = i == 1;
    lv_obj_t* btn = lv_btn_create(hdr);
    lv_obj_set_size(btn, 130, 34);
    // 138..268 and 274..404, the X starts at 410
    lv_obj_set_pos(btn, 138 + i * 136, 9);
    lv_obj_set_style_bg_color(btn, lv_color_hex(UI_COL_ROW), 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(UI_COL_ROW_PRESS_FILL), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(btn, lv_color_hex(UI_COL_ACCENT), 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_radius(btn, UI_RADIUS_BTN, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    if (filament) {
      lv_obj_add_event_cb(btn, [](lv_event_t* e) {
        logSD("BTN: MoreInfo -> print filament label (label service)");
        print_filament_label_pending = true;
      }, LV_EVENT_CLICKED, NULL);
    } else {
      lv_obj_add_event_cb(btn, [](lv_event_t* e) {
        logSD("BTN: MoreInfo -> print spool label (label service)");
        print_spool_label_pending = true;
      }, LV_EVENT_CLICKED, NULL);
    }
    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, T(filament ? STR_PRN_LABEL_FILAMENT : STR_PRN_LABEL_SPOOL));
    lv_obj_set_style_text_color(lbl, lv_color_hex(UI_COL_ACCENT), 0);
    lv_obj_set_style_text_font(lbl, UI_FONT_SMALL, 0);
    lv_obj_center(lbl);
  }
}
