/* SDL3, SDL_ttf and libpng adapter. Editor state and commands remain in Vitte. */
#define _POSIX_C_SOURCE 200809L
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <png.h>

#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "vitte.h"

extern int32_t vfd_argument_copy(int32_t index, uint8_t *destination, int32_t capacity);

enum {
	SB_EVENT_QUIT = 1,
	SB_EVENT_RESIZE = 2,
	SB_EVENT_TEXT = 3,
	SB_EVENT_SAVE = 4,
	SB_EVENT_QUIT_KEY = 5,
	SB_EVENT_LEFT = 6,
	SB_EVENT_RIGHT = 7,
	SB_EVENT_UP = 8,
	SB_EVENT_DOWN = 9,
	SB_EVENT_BACKSPACE = 10,
	SB_EVENT_DELETE = 11,
	SB_EVENT_ENTER = 12,
	SB_EVENT_TAB = 13,
	SB_EVENT_HOME = 14,
	SB_EVENT_END = 15,
	SB_EVENT_SAVE_AS = 16,
	SB_EVENT_ESCAPE = 17,
};

static SDL_Window *sb_window;
static SDL_Renderer *sb_renderer;
static TTF_Font *sb_font;
static SDL_Texture *sb_logo;
static float sb_display_scale = 1.0f;
static float sb_output_scale_x = 1.0f;
static float sb_output_scale_y = 1.0f;
static char sb_font_path[PATH_MAX];

static bool
sb_open_font(void)
{
	const float point_size = 16.0f * sb_display_scale;
	sb_font = TTF_OpenFont(sb_font_path, point_size);
	return sb_font != NULL;
}

static void
sb_refresh_scale(void)
{
	if (!sb_window || !sb_renderer) return;
	float scale = SDL_GetWindowDisplayScale(sb_window);
	if (scale < 0.5f || scale > 8.0f) scale = 1.0f;
	if (fabsf(scale - sb_display_scale) > 0.01f) {
		sb_display_scale = scale;
		if (sb_font) TTF_CloseFont(sb_font);
		sb_font = NULL;
		(void)sb_open_font();
	}
	int logical_width = 0, logical_height = 0;
	int pixel_width = 0, pixel_height = 0;
	if (SDL_GetWindowSize(sb_window, &logical_width, &logical_height)
			&& SDL_GetCurrentRenderOutputSize(sb_renderer, &pixel_width, &pixel_height)
			&& logical_width > 0 && logical_height > 0) {
		sb_output_scale_x = (float)pixel_width / (float)logical_width;
		sb_output_scale_y = (float)pixel_height / (float)logical_height;
	}
}

static bool
sb_load_logo_file(const char *path)
{
	if (!path || !*path) return false;
	png_image image;
	memset(&image, 0, sizeof(image));
	image.version = PNG_IMAGE_VERSION;
	if (!png_image_begin_read_from_file(&image, path)) return false;
	image.format = PNG_FORMAT_RGBA;
	if (image.width == 0 || image.height == 0 || image.width > 4096
			|| image.height > 4096 || PNG_IMAGE_SIZE(image) > INT_MAX) {
		png_image_free(&image);
		return false;
	}
	png_bytep pixels = malloc(PNG_IMAGE_SIZE(image));
	if (!pixels) {
		png_image_free(&image);
		return false;
	}
	if (!png_image_finish_read(&image, NULL, pixels, 0, NULL)) {
		free(pixels);
		png_image_free(&image);
		return false;
	}
	SDL_Surface *surface = SDL_CreateSurfaceFrom((int)image.width, (int)image.height,
		SDL_PIXELFORMAT_RGBA32, pixels, (int)image.width * 4);
	if (surface) {
		sb_logo = SDL_CreateTextureFromSurface(sb_renderer, surface);
		SDL_DestroySurface(surface);
	}
	free(pixels);
	png_image_free(&image);
	if (!sb_logo) return false;
	(void)SDL_SetTextureScaleMode(sb_logo, SDL_SCALEMODE_LINEAR);
	return true;
}

static void
sb_load_logo(void)
{
	const char *override = getenv("SHOEBILL_LOGO");
	if (override && sb_load_logo_file(override)) return;
	if (sb_load_logo_file("assets/logo.png")) return;

	uint8_t argument[PATH_MAX];
	int32_t length = vfd_argument_copy(0, argument, (int32_t)sizeof(argument) - 1);
	if (length <= 0 || length >= (int32_t)sizeof(argument)) return;
	argument[length] = 0;
	char executable[PATH_MAX];
	if (!realpath((const char *)argument, executable)) return;
	char *slash = strrchr(executable, '/');
	if (!slash) return;
	*slash = 0;
	char candidate[PATH_MAX];
	int count = snprintf(candidate, sizeof(candidate), "%s/../share/assets/logo.png", executable);
	if (count > 0 && (size_t)count < sizeof(candidate) && sb_load_logo_file(candidate)) return;
	count = snprintf(candidate, sizeof(candidate), "%s/../Resources/logo.png", executable);
	if (count > 0 && (size_t)count < sizeof(candidate)) (void)sb_load_logo_file(candidate);
}

int32_t
shoebill_native_init(void)
{
	if (!SDL_Init(SDL_INIT_VIDEO)) return -1;
	if (!TTF_Init()) {
		SDL_Quit();
		return -2;
	}
	sb_window = SDL_CreateWindow("Shoebill Editor", 1180, 780,
		SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
	if (!sb_window) goto fail;
	(void)SDL_SetWindowMinimumSize(sb_window, 720, 480);
	sb_renderer = SDL_CreateRenderer(sb_window, NULL);
	if (!sb_renderer) goto fail;
	(void)SDL_SetRenderVSync(sb_renderer, 1);
	sb_display_scale = SDL_GetWindowDisplayScale(sb_window);
	if (sb_display_scale < 0.5f || sb_display_scale > 8.0f) sb_display_scale = 1.0f;
	const char *font_override = getenv("SHOEBILL_FONT");
	if (font_override && *font_override) {
		snprintf(sb_font_path, sizeof(sb_font_path), "%s", font_override);
		if (!sb_open_font()) goto fail;
	} else {
		static const char *font_candidates[] = {
			"/System/Library/Fonts/Menlo.ttc",
			"/System/Library/Fonts/SFNSMono.ttf",
			"/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
			"/usr/share/fonts/truetype/liberation2/LiberationMono-Regular.ttf",
			"/usr/share/fonts/TTF/DejaVuSansMono.ttf",
		};
		for (size_t i = 0; i < sizeof(font_candidates) / sizeof(font_candidates[0]); ++i) {
			if (access(font_candidates[i], R_OK) == 0) {
				snprintf(sb_font_path, sizeof(sb_font_path), "%s", font_candidates[i]);
				if (sb_open_font()) break;
			}
		}
		if (!sb_font) goto fail;
	}
	(void)SDL_StartTextInput(sb_window);
	sb_refresh_scale();
	sb_load_logo();
	return 0;

fail:
	if (sb_font) { TTF_CloseFont(sb_font); sb_font = NULL; }
	if (sb_renderer) { SDL_DestroyRenderer(sb_renderer); sb_renderer = NULL; }
	if (sb_window) { SDL_DestroyWindow(sb_window); sb_window = NULL; }
	TTF_Quit();
	SDL_Quit();
	return -3;
}

void
shoebill_native_shutdown(void)
{
	if (sb_logo) { SDL_DestroyTexture(sb_logo); sb_logo = NULL; }
	if (sb_font) { TTF_CloseFont(sb_font); sb_font = NULL; }
	if (sb_renderer) { SDL_DestroyRenderer(sb_renderer); sb_renderer = NULL; }
	if (sb_window) { SDL_DestroyWindow(sb_window); sb_window = NULL; }
	TTF_Quit();
	SDL_Quit();
}

int32_t
shoebill_native_window_size(int32_t *width, int32_t *height)
{
	if (!sb_window || !width || !height) return -EINVAL;
	if (!SDL_GetWindowSize(sb_window, width, height)) return -EIO;
	sb_refresh_scale();
	return 0;
}

int32_t
shoebill_native_font_metrics(int32_t *cell_width, int32_t *line_height)
{
	if (!sb_font || !cell_width || !line_height) return -EINVAL;
	int width = 0, height = 0;
	if (!TTF_GetStringSize(sb_font, "M", 1, &width, &height)) return -EIO;
	float scale = sb_display_scale > 0.0f ? sb_display_scale : 1.0f;
	*cell_width = (int32_t)lroundf((float)width / scale);
	*line_height = (int32_t)ceilf((float)TTF_GetFontHeight(sb_font) / scale);
	if (*cell_width < 1) *cell_width = 1;
	if (*line_height < 1) *line_height = 1;
	return 0;
}

int32_t
shoebill_native_renderer_name(uint8_t *destination, int32_t capacity)
{
	if (!sb_renderer || !destination || capacity <= 0) return -EINVAL;
	const char *name = SDL_GetRendererName(sb_renderer);
	if (!name) return -EIO;
	size_t length = strlen(name);
	if (length >= (size_t)capacity) return -ENOSPC;
	memcpy(destination, name, length);
	return (int32_t)length;
}

static int32_t
sb_translate_key(const SDL_KeyboardEvent *key)
{
	if (!key->down) return 0;
	const SDL_Keymod command = key->mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI);
	if (command && key->key == SDLK_S) {
		return (key->mod & SDL_KMOD_SHIFT) ? SB_EVENT_SAVE_AS : SB_EVENT_SAVE;
	}
	if (command && key->key == SDLK_Q) return SB_EVENT_QUIT_KEY;
	if (key->key == SDLK_ESCAPE) return SB_EVENT_ESCAPE;
	if (key->key == SDLK_LEFT) return SB_EVENT_LEFT;
	if (key->key == SDLK_RIGHT) return SB_EVENT_RIGHT;
	if (key->key == SDLK_UP) return SB_EVENT_UP;
	if (key->key == SDLK_DOWN) return SB_EVENT_DOWN;
	if (key->key == SDLK_BACKSPACE) return SB_EVENT_BACKSPACE;
	if (key->key == SDLK_DELETE) return SB_EVENT_DELETE;
	if (key->key == SDLK_RETURN || key->key == SDLK_RETURN2) return SB_EVENT_ENTER;
	if (key->key == SDLK_TAB) return SB_EVENT_TAB;
	if (key->key == SDLK_HOME) return SB_EVENT_HOME;
	if (key->key == SDLK_END) return SB_EVENT_END;
	return 0;
}

int32_t
shoebill_native_wait_event(int32_t *kind, uint8_t *text, int32_t capacity, int32_t *text_length)
{
	if (!kind || !text_length || capacity < 0 || (!text && capacity != 0)) return -EINVAL;
	*kind = 0;
	*text_length = 0;
	SDL_Event event;
	for (;;) {
		if (!SDL_WaitEvent(&event)) return -EIO;
		if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
			*kind = SB_EVENT_QUIT;
			return 0;
		}
		if (event.type == SDL_EVENT_WINDOW_RESIZED
				|| event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED
				|| event.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED) {
			sb_refresh_scale();
			*kind = SB_EVENT_RESIZE;
			return 0;
		}
		if (event.type == SDL_EVENT_KEY_DOWN) {
			*kind = sb_translate_key(&event.key);
			if (*kind != 0) return 0;
			continue;
		}
		if (event.type == SDL_EVENT_TEXT_INPUT) {
			const size_t length = strlen(event.text.text);
			if (length > (size_t)capacity) return -ENOSPC;
			if (length != 0) memcpy(text, event.text.text, length);
			*text_length = (int32_t)length;
			*kind = SB_EVENT_TEXT;
			return 0;
		}
	}
}

int32_t
shoebill_native_begin_frame(void)
{
	if (!sb_renderer) return -EINVAL;
	sb_refresh_scale();
	if (!SDL_SetRenderDrawColor(sb_renderer, 20, 24, 34, 255)) return -EIO;
	if (!SDL_RenderClear(sb_renderer)) return -EIO;
	return 0;
}

int32_t
shoebill_native_fill_rect(int32_t x, int32_t y, int32_t width, int32_t height,
	uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha)
{
	if (!sb_renderer || width <= 0 || height <= 0) return -EINVAL;
	if (!SDL_SetRenderDrawColor(sb_renderer, red, green, blue, alpha)) return -EIO;
	SDL_FRect rectangle = {
		(float)x * sb_output_scale_x, (float)y * sb_output_scale_y,
		(float)width * sb_output_scale_x, (float)height * sb_output_scale_y,
	};
	return SDL_RenderFillRect(sb_renderer, &rectangle) ? 0 : -EIO;
}

int32_t
shoebill_native_draw_bytes(const uint8_t *bytes, int32_t length, int32_t x, int32_t y,
	uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha)
{
	if (!sb_renderer || !sb_font || length < 0 || (!bytes && length != 0)) return -EINVAL;
	if (length == 0) return 0;
	if (length > 16384) return -E2BIG;
	char *safe = malloc((size_t)length + 1);
	if (!safe) return -ENOMEM;
	for (int32_t i = 0; i < length; ++i) {
		uint8_t value = bytes[i];
		safe[i] = (value < 32 || value == 127) ? '.' : (char)value;
	}
	safe[length] = 0;
	SDL_Color color = { red, green, blue, alpha };
	SDL_Surface *surface = TTF_RenderText_Blended(sb_font, safe, (size_t)length, color);
	free(safe);
	if (!surface) return -EILSEQ;
	SDL_Texture *texture = SDL_CreateTextureFromSurface(sb_renderer, surface);
	if (!texture) {
		SDL_DestroySurface(surface);
		return -EIO;
	}
	const float scale_x = sb_output_scale_x;
	const float scale_y = sb_output_scale_y;
	SDL_FRect destination = {
		(float)x * scale_x, (float)y * scale_y,
		(float)surface->w, (float)surface->h,
	};
	bool drawn = SDL_RenderTexture(sb_renderer, texture, NULL, &destination);
	SDL_DestroyTexture(texture);
	SDL_DestroySurface(surface);
	return drawn ? 0 : -EIO;
}

int32_t
shoebill_native_draw_bytes_clipped(const uint8_t *bytes, int32_t length,
	int32_t x, int32_t y, int32_t clip_width,
	uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha)
{
	if (!sb_renderer || !sb_font || clip_width <= 0) return -EINVAL;
	SDL_Rect clip = {
		(int)floorf((float)x * sb_output_scale_x),
		(int)floorf((float)y * sb_output_scale_y),
		(int)ceilf((float)clip_width * sb_output_scale_x),
		TTF_GetFontHeight(sb_font),
	};
	if (!SDL_SetRenderClipRect(sb_renderer, &clip)) return -EIO;
	int32_t result = shoebill_native_draw_bytes(bytes, length, x, y,
		red, green, blue, alpha);
	if (!SDL_SetRenderClipRect(sb_renderer, NULL) && result == 0) return -EIO;
	return result;
}

int32_t
shoebill_native_draw_string(const struct vitte_string *value, int32_t x, int32_t y,
	uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha)
{
	if (!value || (!value->data && value->length != 0) || value->length > INT32_MAX) return -EINVAL;
	return shoebill_native_draw_bytes((const uint8_t *)value->data,
		(int32_t)value->length, x, y,
		red, green, blue, alpha);
}

int32_t
shoebill_native_draw_string_clipped(const struct vitte_string *value,
	int32_t x, int32_t y, int32_t clip_width,
	uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha)
{
	if (!value || (!value->data && value->length != 0) || value->length > INT32_MAX) return -EINVAL;
	return shoebill_native_draw_bytes_clipped((const uint8_t *)value->data,
		(int32_t)value->length, x, y, clip_width,
		red, green, blue, alpha);
}

int32_t
shoebill_native_draw_number(int32_t value, int32_t x, int32_t y,
	uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha)
{
	char text[32];
	int length = snprintf(text, sizeof(text), "%d", value);
	if (length < 0 || (size_t)length >= sizeof(text)) return -EOVERFLOW;
	return shoebill_native_draw_bytes((const uint8_t *)text, length, x, y,
		red, green, blue, alpha);
}

int32_t
shoebill_native_draw_logo(int32_t x, int32_t y, int32_t size)
{
	if (!sb_renderer || !sb_logo || size <= 0) return -ENOENT;
	SDL_FRect destination = {
		(float)x * sb_output_scale_x, (float)y * sb_output_scale_y,
		(float)size * sb_output_scale_x, (float)size * sb_output_scale_y,
	};
	return SDL_RenderTexture(sb_renderer, sb_logo, NULL, &destination) ? 0 : -EIO;
}

int32_t
shoebill_native_present(void)
{
	return sb_renderer && SDL_RenderPresent(sb_renderer) ? 0 : -EIO;
}
