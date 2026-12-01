// SPDX-License-Identifier: GPL-2.0
/* Copyright 2026 Google LLC.  */

#include "drivers/input/mkbp/keymatrix.h"

enum {
	Rows = 8,
	Cols = 18,
};

static uint16_t scancodes[Rows][Cols] = {
//	  0,8,10  1,9,11  2,a     3,b     4,c     5,d     6,e     7,f
//-----------------------------------------------------------------------
// 0	| I       ]       F1      102nd   N       BKSPCE          F7
	{ 0x0017, 0x001b, 0x003b, 0x0056, 0x0031, 0x000e, 0xffff, 0x0041,
//	| F9      F5      R_ALT   F11     F12     Y       D       LEFT
	  0x0043, 0x003f, 0x0064, 0x0057, 0x0058, 0x0015, 0x0020, 0x0069,
//	|
	  0xffff, 0xffff },
// 1	| L_SHFT  ESC                     P       KP5     KP1
	{ 0x002a, 0x0001, 0xffff, 0xffff, 0x0019, 0x004c, 0x004f, 0xffff,
//	| KP9                             O       F4      KP2
	  0x0049, 0xffff, 0xffff, 0xffff, 0x0018, 0x003e, 0x0050, 0xffff,
//	|         RIGHT
	  0xffff, 0x006a },
// 2	|         L_CTRL  KPMINUS F6      KPSLASH 3       8       KP*
	{ 0xffff, 0x001d, 0x004a, 0x0040, 0x0062, 0x0004, 0x0009, 0x0037,
//	| G       2       9       UP              KP3     B
	  0x0022, 0x0003, 0x000a, 0x0067, 0xffff, 0x0051, 0x0030, 0xffff,
//	| [
	  0x001a, 0xffff },
// 3	|         KP8     F2      /       L                       T
	{ 0xffff, 0x0048, 0x003c, 0x0035, 0x0026, 0xffff, 0xffff, 0x0014,
//	| -                       KP0     F8      KP4     1       LMeta
	  0x000c, 0xffff, 0xffff, 0x0052, 0x0042, 0x004b, 0x0002, 0x007d,
//	| 5
	  0x0006, 0xffff },
// 4	| R_CTRL                          \_                      A
	{ 0x0061, 0xffff, 0xffff, 0xffff, 0x002b, 0xffff, 0xffff, 0x001e,
//	|         J               DELETE                          F10
	  0xffff, 0x0024, 0xffff, 0x006f, 0xffff, 0xffff, 0xffff, 0x0044,
//	| Fn
	  0x01d0, 0xffff },
// 5	|         \_              SPACE   7       X       S       U
	{ 0xffff, 0x002b, 0xffff, 0x0039, 0x0008, 0x002d, 0x001f, 0x0016,
//	| E               F       H       KP7     M               TAB
	  0x0012, 0xffff, 0x0021, 0x0023, 0x0047, 0x0032, 0xffff, 0x000f,
//	| DOWN
	  0x006c, 0xffff },
// 6	|                 L_ALT           4       KPENTER
	{ 0xffff, 0xffff, 0x0038, 0xffff, 0x0005, 0x0060, 0xffff, 0xffff,
//	|         ,       ;       GRAVE   Q       '       KPPLUS
	  0xffff, 0x0033, 0x0027, 0x0029, 0x0010, 0x0028, 0x004e, 0xffff,
//	| KPDOT   R_SHFT
	  0x0053, 0x0036 },
// 7	|                                 W       6       R       .
	{ 0xffff, 0xffff, 0xffff, 0xffff, 0x0011, 0x0007, 0x0013, 0x0034,
//	| 0       Z       V       =       KP6     C               F3
	  0x000b, 0x002c, 0x002f, 0x000d, 0x004d, 0x002e, 0xffff, 0x003d,
//	| K       ENTER
	  0x0025, 0x001c },
};

static uint16_t *scancode_rows[] = {
	scancodes[0], scancodes[1], scancodes[2], scancodes[3],
	scancodes[4], scancodes[5], scancodes[6], scancodes[7]
};

MkbpKeymatrix mkbp_keymatrix = { Rows, Cols, scancode_rows };
