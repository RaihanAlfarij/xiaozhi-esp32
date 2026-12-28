/*
 * font_ikon_dexter: ikon 8x7 px untuk popup volume muka Dexter (OLED 128x64), 1 bpp.
 * U+E000 = speaker, U+E001 = speaker bisu. Digambar piksel per piksel (bukan turunan font lain), MIT.
 *
 * font_musik_dexter (15 Des 2026 malam): layar musik. Angka 5x7 + '-' + ':' untuk posisi/durasi lagu,
 * ikon 9 px tinggi: U+E010 sebelumnya, U+E011 jeda, U+E012 putar, U+E013 berikutnya.
 * Juga digambar piksel per piksel (gambar ASCII -> bit, MSB dulu tanpa padding per baris), MIT.
 */

#include "lvgl.h"

static const uint8_t glyph_bitmap[] = {
    /* U+E000 */ 0x10, 0x34, 0xf2, 0xf2, 0xf2, 0x34, 0x10,
    /* U+E001 */ 0x10, 0x30, 0xf5, 0xf2, 0xf5, 0x30, 0x10,
};

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 128, .box_w = 8, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 7, .adv_w = 128, .box_w = 8, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
};

static const lv_font_fmt_txt_cmap_t cmaps[] = {
    {
        .range_start = 0xE000, .range_length = 2, .glyph_id_start = 1,
        .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY
    }
};

static const lv_font_fmt_txt_dsc_t font_dsc = {
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = 1,
    .bpp = 1,
    .kern_classes = 0,
    .bitmap_format = 0,
};

const lv_font_t font_ikon_dexter = {
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
    .line_height = 7,
    .base_line = 0,
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = 0,
    .underline_thickness = 0,
    .dsc = &font_dsc,
    .fallback = NULL,
    .user_data = NULL,
};

/* ------------------------------------------------------------------------------------------------
 * font_musik_dexter: tinggi baris 9 px. Angka duduk di baris 1-7 (ofs_y 1), ikon mengisi 0-8.
 * ------------------------------------------------------------------------------------------------ */

static const uint8_t musik_bitmap[] = {
    /* U+002D '-' */ 0x00, 0x01, 0xf0, 0x00, 0x00,
    /* U+0030 '0' */ 0x74, 0x63, 0x18, 0xc5, 0xc0,
    /* U+0031 '1' */ 0x23, 0x08, 0x42, 0x11, 0xc0,
    /* U+0032 '2' */ 0x74, 0x42, 0x22, 0x23, 0xe0,
    /* U+0033 '3' */ 0xf8, 0x88, 0x20, 0xc5, 0xc0,
    /* U+0034 '4' */ 0x11, 0x95, 0x2f, 0x88, 0x40,
    /* U+0035 '5' */ 0xfc, 0x3c, 0x10, 0xc5, 0xc0,
    /* U+0036 '6' */ 0x32, 0x21, 0xe8, 0xc5, 0xc0,
    /* U+0037 '7' */ 0xf8, 0x44, 0x44, 0x21, 0x00,
    /* U+0038 '8' */ 0x74, 0x62, 0xe8, 0xc5, 0xc0,
    /* U+0039 '9' */ 0x74, 0x62, 0xf0, 0x89, 0x80,
    /* U+003A ':' */ 0x28,
    /* U+E010 sebelumnya */ 0xc0, 0x70, 0x7c, 0x3f, 0x3f, 0xdf, 0xf3, 0xfc, 0x3f, 0x07, 0xc0, 0x40,
    /* U+E011 jeda */ 0xe3, 0xf1, 0xf8, 0xfc, 0x7e, 0x3f, 0x1f, 0x8f, 0xc7, 0xe3, 0x80,
    /* U+E012 putar */ 0x40, 0x38, 0x1f, 0x0f, 0xc7, 0xfb, 0xf1, 0xf0, 0xe0, 0x40, 0x00,
    /* U+E013 berikutnya */ 0x80, 0xf8, 0x3f, 0x0f, 0xf3, 0xfe, 0xff, 0x3f, 0x0f, 0x83, 0x80, 0xc0,
};

static const lv_font_fmt_txt_glyph_dsc_t musik_glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 96, .box_w = 5, .box_h = 7, .ofs_x = 0, .ofs_y = 1}, /* U+002D */
    {.bitmap_index = 5, .adv_w = 96, .box_w = 5, .box_h = 7, .ofs_x = 0, .ofs_y = 1}, /* U+0030 */
    {.bitmap_index = 10, .adv_w = 96, .box_w = 5, .box_h = 7, .ofs_x = 0, .ofs_y = 1}, /* U+0031 */
    {.bitmap_index = 15, .adv_w = 96, .box_w = 5, .box_h = 7, .ofs_x = 0, .ofs_y = 1}, /* U+0032 */
    {.bitmap_index = 20, .adv_w = 96, .box_w = 5, .box_h = 7, .ofs_x = 0, .ofs_y = 1}, /* U+0033 */
    {.bitmap_index = 25, .adv_w = 96, .box_w = 5, .box_h = 7, .ofs_x = 0, .ofs_y = 1}, /* U+0034 */
    {.bitmap_index = 30, .adv_w = 96, .box_w = 5, .box_h = 7, .ofs_x = 0, .ofs_y = 1}, /* U+0035 */
    {.bitmap_index = 35, .adv_w = 96, .box_w = 5, .box_h = 7, .ofs_x = 0, .ofs_y = 1}, /* U+0036 */
    {.bitmap_index = 40, .adv_w = 96, .box_w = 5, .box_h = 7, .ofs_x = 0, .ofs_y = 1}, /* U+0037 */
    {.bitmap_index = 45, .adv_w = 96, .box_w = 5, .box_h = 7, .ofs_x = 0, .ofs_y = 1}, /* U+0038 */
    {.bitmap_index = 50, .adv_w = 96, .box_w = 5, .box_h = 7, .ofs_x = 0, .ofs_y = 1}, /* U+0039 */
    {.bitmap_index = 55, .adv_w = 32, .box_w = 1, .box_h = 7, .ofs_x = 0, .ofs_y = 1}, /* U+003A */
    {.bitmap_index = 56, .adv_w = 160, .box_w = 10, .box_h = 9, .ofs_x = 0, .ofs_y = 0}, /* U+E010 */
    {.bitmap_index = 68, .adv_w = 144, .box_w = 9, .box_h = 9, .ofs_x = 0, .ofs_y = 0}, /* U+E011 */
    {.bitmap_index = 79, .adv_w = 144, .box_w = 9, .box_h = 9, .ofs_x = 0, .ofs_y = 0}, /* U+E012 */
    {.bitmap_index = 90, .adv_w = 160, .box_w = 10, .box_h = 9, .ofs_x = 0, .ofs_y = 0}, /* U+E013 */
};

static const lv_font_fmt_txt_cmap_t musik_cmaps[] = {
    {
        .range_start = 0x2D, .range_length = 1, .glyph_id_start = 1,
        .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY
    },
    {
        .range_start = 0x30, .range_length = 11, .glyph_id_start = 2,
        .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY
    },
    {
        .range_start = 0xE010, .range_length = 4, .glyph_id_start = 13,
        .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY
    },
};

static const lv_font_fmt_txt_dsc_t musik_font_dsc = {
    .glyph_bitmap = musik_bitmap,
    .glyph_dsc = musik_glyph_dsc,
    .cmaps = musik_cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = 3,
    .bpp = 1,
    .kern_classes = 0,
    .bitmap_format = 0,
};

const lv_font_t font_musik_dexter = {
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
    .line_height = 9,
    .base_line = 0,
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = 0,
    .underline_thickness = 0,
    .dsc = &musik_font_dsc,
    .fallback = NULL,
    .user_data = NULL,
};

/* ------------------------------------------------------------------------------------------------
 * font_daya_dexter (28 Des 2026): '.', 'V' dan ikon petir untuk popup baterai. Angkanya meminjam font_musik_dexter
 * (lewat .fallback), jadi tinggi baris & posisinya disamakan: 9 px, huruf 7 px duduk di baris 1-7.
 * ------------------------------------------------------------------------------------------------ */

static const uint8_t daya_bitmap[] = {
    /* U+002E '.' */ 0x80,
    /* U+0056 'V' */ 0x8c, 0x63, 0x15, 0x28, 0x80,
    /* U+E020 petir (lagi dicas) */ 0x11, 0x99, 0xf3, 0x31, 0x00,
};

static const lv_font_fmt_txt_glyph_dsc_t daya_glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 32, .box_w = 1, .box_h = 1, .ofs_x = 0, .ofs_y = 1}, /* U+002E */
    {.bitmap_index = 1, .adv_w = 96, .box_w = 5, .box_h = 7, .ofs_x = 0, .ofs_y = 1}, /* U+0056 */
    {.bitmap_index = 6, .adv_w = 96, .box_w = 5, .box_h = 7, .ofs_x = 0, .ofs_y = 1}, /* U+E020 */
};

static const lv_font_fmt_txt_cmap_t daya_cmaps[] = {
    {
        .range_start = 0x2E, .range_length = 1, .glyph_id_start = 1,
        .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY
    },
    {
        .range_start = 0x56, .range_length = 1, .glyph_id_start = 2,
        .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY
    },
    {
        .range_start = 0xE020, .range_length = 1, .glyph_id_start = 3,
        .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY
    },
};

static const lv_font_fmt_txt_dsc_t daya_font_dsc = {
    .glyph_bitmap = daya_bitmap,
    .glyph_dsc = daya_glyph_dsc,
    .cmaps = daya_cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = 3,
    .bpp = 1,
    .kern_classes = 0,
    .bitmap_format = 0,
};

const lv_font_t font_daya_dexter = {
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
    .line_height = 9,
    .base_line = 0,
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = 0,
    .underline_thickness = 0,
    .dsc = &daya_font_dsc,
    .fallback = &font_musik_dexter,
    .user_data = NULL,
};
