// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "vitte.h"

extern void vfd_arguments_initialize(int argc, char **argv);
extern int32_t shoebill_native_init(void);
extern void shoebill_native_shutdown(void);
extern int32_t shoebill_native_renderer_name(uint8_t *destination, int32_t capacity);
extern int32_t shoebill_native_begin_frame(void);
extern int32_t shoebill_native_fill_rect(int32_t x, int32_t y, int32_t width,
	int32_t height, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha);
extern int32_t shoebill_native_draw_string(const struct vitte_string *value,
	int32_t x, int32_t y, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha);
extern int32_t shoebill_native_draw_logo(int32_t x, int32_t y, int32_t logo_size);
extern int32_t shoebill_native_present(void);
extern int32_t shoebill_native_wait_event(int32_t *kind, uint8_t *text,
	int32_t capacity, int32_t *text_length);

int
main(int argc, char **argv)
{
	vfd_arguments_initialize(argc, argv);
	if (shoebill_native_init() != 0) return 1;
	int status = 0;
	uint8_t renderer[64] = { 0 };
	int32_t renderer_length = shoebill_native_renderer_name(renderer, sizeof(renderer));
	if (renderer_length <= 0) status = 2;
	static const char label[] = "Shoebill native smoke";
	struct vitte_string text = { .data = (char *)label, .length = sizeof(label) - 1 };
	if (shoebill_native_begin_frame() != 0
			|| shoebill_native_fill_rect(0, 0, 320, 120, 20, 24, 34, 255) != 0
			|| shoebill_native_draw_string(&text, 70, 40, 230, 238, 244, 255) != 0
			|| shoebill_native_draw_logo(16, 16, 40) != 0
			|| shoebill_native_present() != 0) status = 3;
	SDL_Event quit;
	memset(&quit, 0, sizeof(quit));
	quit.type = SDL_EVENT_QUIT;
	if (!SDL_PushEvent(&quit)) status = 4;
	int32_t kind = 0, text_length = 0;
	uint8_t input[32];
	for (int attempt = 0; attempt < 32 && kind != 1; ++attempt) {
		if (shoebill_native_wait_event(&kind, input, sizeof(input), &text_length) != 0) {
			status = 5;
			break;
		}
	}
	if (kind != 1) status = 5;
	if (status == 0) {
		printf("shoebill-sdl-renderer-%.*s-ok\n", renderer_length, renderer);
	}
	shoebill_native_shutdown();
	return status;
}
