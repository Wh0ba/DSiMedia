// SPDX-License-Identifier: MIT
#ifndef DM_UI_HEADER_H
#define DM_UI_HEADER_H

#include <stdint.h>

enum { DM_UI_TOP = 0, DM_UI_BOTTOM = 1 };
#define DM_UI_W 256
#define DM_UI_H 192
#define DM_UI_RGB(r,g,b) ((uint16_t)(0x8000u | (((uint32_t)(r)&255u)>>3) | ((((uint32_t)(g)&255u)>>3)<<5) | ((((uint32_t)(b)&255u)>>3)<<10)))

/* Quiet slate surfaces, teal actions, and a dark image/progress stage.
 * All colors include the direct-color bitmap visibility bit. */
#define DM_UI_BG          DM_UI_RGB(232,240,242)
#define DM_UI_PANEL       DM_UI_RGB(255,255,255)
#define DM_UI_TEXT        DM_UI_RGB(24,45,51)
#define DM_UI_MUTED       DM_UI_RGB(74,98,104)
#define DM_UI_ACCENT      DM_UI_RGB(16,120,112)
#define DM_UI_ACCENT_TEXT DM_UI_RGB(255,255,255)
#define DM_UI_LINE        DM_UI_RGB(201,215,219)
#define DM_UI_TOP_BG      DM_UI_RGB(16,25,34)
#define DM_UI_TOP_TEXT    DM_UI_RGB(245,251,251)
#define DM_UI_TOP_MUTED   DM_UI_RGB(168,192,197)
#define DM_UI_DANGER      DM_UI_RGB(181,52,61)

void dm_ui_init(void);
void dm_ui_begin(int screen, uint16_t color);
void dm_ui_present(int screen);
uint16_t *dm_ui_pixels(int screen);

/* Pixel coordinates, clipped to the 256x192 visible screen. */
void dm_ui_rect(int screen,int x,int y,int w,int h,uint16_t color);
void dm_ui_round(int screen,int x,int y,int w,int h,int radius,uint16_t color);
/* ASCII bitmap font: glyphs 5x7, cell 6x8, multiplied by scale.
 * Unsupported bytes render as '?'. Only scale 1 through 4 is supported.
 * text_fit is single-line and ellipsizes within width pixels. */
void dm_ui_text(int screen,int x,int y,const char *text,uint16_t color,int scale);
void dm_ui_text_fit(int screen,int x,int y,int width,const char *text,uint16_t color,int scale);
void dm_ui_button(int screen,int x,int y,int w,int h,const char *label,int primary);

#endif
