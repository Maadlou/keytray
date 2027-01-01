// What the Windows files share.
#pragma once
#include "../kt.h"
#include <windows.h>

// Marks the keys Keytray presses itself, so it doesn't record them.
#define KT_MINE ((ULONG_PTR)0x4B545259)

// Text from UTF-8 and back. Free both with free(). Never NULL.
wchar_t *kt_wide(const void *t, size_t n);
char *kt_utf8(const wchar_t *t);
void kt_post_text(const char *kind, const wchar_t *text);
void kt_failed(const wchar_t *format, ...);

// The folder Keytray saves in, without a slash at the end.
const wchar_t *kt_folder(void);
bool kt_started_with(const wchar_t *flag);

// The scan code for a QMK keycode, 0xE000 added for the extended ones, or 0. The other way, a USB usage or 0.
uint16_t kt_scan(uint32_t code);
uint32_t kt_usage(uint16_t scan);
UINT kt_virtual_key(uint32_t code);

// The address a key may open, or NULL. Free with free().
wchar_t *kt_web_address(const wchar_t *text);
