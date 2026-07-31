#include <stdio.h>
#include "settings.h"
#include "display.h"
#include "font.h"

// Owned by Main.c - flipped to false when the user clicks the Quit button
extern bool is_running;

// Global render mode state (defined as a variable in display.h)
extern int render_method;

//////////////////////////////////////////////////////////////////////////////////
// Resolution presets
//////////////////////////////////////////////////////////////////////////////////

typedef struct {
	int width;
	int height;
} resolution_t;

static const resolution_t resolutions[] = {
	{  800,  600 },
	{ 1280,  720 },
	{ 1600,  900 },
	{ 1920, 1080 },
	{ 2560, 1440 },
};
#define NUM_RESOLUTIONS (sizeof(resolutions) / sizeof(resolutions[0]))

//////////////////////////////////////////////////////////////////////////////////
// Render mode names - index must match the render_method enum in display.h
//////////////////////////////////////////////////////////////////////////////////

static const char* render_mode_names[] = {
	"Wireframe",
	"Wire + Vertices",
	"Fill Triangle",
	"AABB Fill",
	"AABB Textured",
	"Fill + Wire",
	"Textured",
	"Textured + Wire",
};
#define NUM_RENDER_MODES (sizeof(render_mode_names) / sizeof(render_mode_names[0]))

//////////////////////////////////////////////////////////////////////////////////
// UI geometry
//////////////////////////////////////////////////////////////////////////////////

typedef struct {
	int x, y, w, h;
} rect_t;

#define PANEL_W 680
#define PANEL_H 460

#define BTN_W 150
#define BTN_H 26
#define BTN_GAP 8
#define MODE_BTN_W 180

static rect_t panel_rect(void){
	rect_t r;
	r.w = PANEL_W;
	r.h = PANEL_H;
	r.x = (get_window_width() - PANEL_W) / 2;
	r.y = (get_window_height() - PANEL_H) / 2;
	return r;
}

static bool point_in_rect(int px, int py, rect_t r){
	return px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h;
}

static void fill_rect(rect_t r, uint32_t color){
	for (int y = r.y; y < r.y + r.h; y++){
		for (int x = r.x; x < r.x + r.w; x++){
			draw_pixel(x, y, color);
		}
	}
}

static void draw_rect_border(rect_t r, uint32_t color){
	draw_rect(r.x, r.y, r.w, 1, color);                      // top
	draw_rect(r.x, r.y + r.h - 1, r.w, 1, color);            // bottom
	draw_rect(r.x, r.y, 1, r.h, color);                      // left
	draw_rect(r.x + r.w - 1, r.y, 1, r.h, color);            // right
}

// Draw a labeled button; highlights when hovered or selected
static void draw_button(rect_t r, const char* label, bool selected){
	int mouse_x, mouse_y;
	SDL_GetMouseState(&mouse_x, &mouse_y);
	bool hovered = point_in_rect(mouse_x, mouse_y, r);

	uint32_t fill = 0xFF303030;
	if (hovered)     fill = 0xFF3A3A3A;
	if (selected)    fill = 0xFF0066AA;

	fill_rect(r, fill);
	draw_rect_border(r, hovered || selected ? 0xFFFFFFFF : 0xFF808080);

	// Center the label inside the button
	int label_w = text_width(label);
	int tx = r.x + (r.w - label_w) / 2;
	int ty = r.y + (r.h - FONT_CHAR_H) / 2;
	draw_text(tx, ty, label, 0xFFFFFFFF);
}

//////////////////////////////////////////////////////////////////////////////////
// Public API
//////////////////////////////////////////////////////////////////////////////////

static bool settings_open = false;

void settings_toggle(void){
	settings_open = !settings_open;
}

bool settings_is_open(void){
	return settings_open;
}

void settings_handle_event(SDL_Event* event){
	if (!settings_open) return;

	if (event->type == SDL_KEYDOWN){
		// ESC closes the settings overlay (it is toggled open from Main.c)
		if (event->key.keysym.sym == SDLK_ESCAPE){
			settings_toggle();
		}
		return;
	}

	if (event->type == SDL_MOUSEBUTTONDOWN && event->button.button == SDL_BUTTON_LEFT){
		int mx = event->button.x;
		int my = event->button.y;
		rect_t panel = panel_rect();

		// Resolution buttons (left column)
		for (int i = 0; i < (int)NUM_RESOLUTIONS; i++){
			rect_t r = {
				.x = panel.x + 20,
				.y = panel.y + 64 + i * (BTN_H + BTN_GAP),
				.w = BTN_W,
				.h = BTN_H,
			};
			if (point_in_rect(mx, my, r)){
				set_window_resolution(resolutions[i].width, resolutions[i].height);
				return;
			}
		}

		// Render mode buttons (right side, 2 columns x 4 rows)
		for (int i = 0; i < (int)NUM_RENDER_MODES; i++){
			int col = i / 4;
			int row = i % 4;
			rect_t r = {
				.x = panel.x + 300 + col * (MODE_BTN_W + 20),
				.y = panel.y + 64 + row * (BTN_H + BTN_GAP),
				.w = MODE_BTN_W,
				.h = BTN_H,
			};
			if (point_in_rect(mx, my, r)){
				set_render_method(i);
				return;
			}
		}

		// Quit button (bottom-right of the panel)
		rect_t quit_rect = {
			.x = panel.x + PANEL_W - 120,
			.y = panel.y + PANEL_H - 44,
			.w = 100,
			.h = BTN_H,
		};
		if (point_in_rect(mx, my, quit_rect)){
			is_running = false;
			return;
		}
	}
}

void settings_draw(void){
	// Dim the rendered frame behind the panel (0xFF000000 = opaque black in ARGB)
	draw_overlay(0xFF000000, 0.6f);

	rect_t panel = panel_rect();
	fill_rect(panel, 0xFF1E1E2E);
	draw_rect_border(panel, 0xFF6A6A8A);

	// Title
	int title_w = text_width("SETTINGS");
	draw_text(panel.x + (PANEL_W - title_w) / 2, panel.y + 14, "SETTINGS", 0xFFFFFF00);

	// Section labels
	draw_text(panel.x + 20, panel.y + 42, "RESOLUTION", 0xFFAAAAFF);
	draw_text(panel.x + 300, panel.y + 42, "RENDER MODE", 0xFFAAAAFF);

	// Resolution buttons - highlight the currently active one
	int current_w = get_window_width();
	int current_h = get_window_height();
	for (int i = 0; i < (int)NUM_RESOLUTIONS; i++){
		char label[32];
		snprintf(label, sizeof(label), "%dx%d", resolutions[i].width, resolutions[i].height);
		rect_t r = {
			.x = panel.x + 20,
			.y = panel.y + 64 + i * (BTN_H + BTN_GAP),
			.w = BTN_W,
			.h = BTN_H,
		};
		bool selected = (resolutions[i].width == current_w && resolutions[i].height == current_h);
		draw_button(r, label, selected);
	}

	// Render mode buttons - highlight the active mode
	for (int i = 0; i < (int)NUM_RENDER_MODES; i++){
		int col = i / 4;
		int row = i % 4;
		rect_t r = {
			.x = panel.x + 300 + col * (MODE_BTN_W + 20),
			.y = panel.y + 64 + row * (BTN_H + BTN_GAP),
			.w = MODE_BTN_W,
			.h = BTN_H,
		};
		// render_method is an enum variable; mode i matches its ordinal value
		draw_button(r, render_mode_names[i], render_method == i);
	}

	// Help text
	int help_y = panel.y + 250;
	draw_text(panel.x + 20, help_y, "KEYS", 0xFFAAAAFF);
	draw_text(panel.x + 20, help_y + 16, "1-6, 9, 0 : render modes", 0xFFCCCCCC);
	draw_text(panel.x + 20, help_y + 32, "7 / 8     : culling on / off", 0xFFCCCCCC);
	draw_text(panel.x + 20, help_y + 48, "WASD      : camera pitch / pan", 0xFFCCCCCC);
	draw_text(panel.x + 20, help_y + 64, "Q / E      : camera up / down", 0xFFCCCCCC);
	draw_text(panel.x + 20, help_y + 80, "ARROWS    : camera yaw / move", 0xFFCCCCCC);
	draw_text(panel.x + 20, help_y + 96, "ESC       : settings overlay", 0xFFCCCCCC);

	// Drag-resize hint
	draw_text(panel.x + 20, help_y + 120, "TIP: drag the window border to", 0xFF888888);
	draw_text(panel.x + 20, help_y + 136, "resize - projection adapts.", 0xFF888888);

	// Quit button
	rect_t quit_rect = {
		.x = panel.x + PANEL_W - 120,
		.y = panel.y + PANEL_H - 44,
		.w = 100,
		.h = BTN_H,
	};
	draw_button(quit_rect, "QUIT", false);
}
