/*
 * Which screen the bar is on, and where that screen is: a tray icon is told where it was clicked in the screen's coordinates,
 * which a Wayland client has to put together itself.
 */
#ifndef HDESKBAR_SCREEN_H
#define HDESKBAR_SCREEN_H

#include <wayland-client.h>

#include <cstdint>

// A screen's place among the others and its size, both in logical pixels.
struct ScreenArea {
	int x = 0, y = 0, width = 0, height = 0;
};

// Takes the globals it needs as the registry announces them (wl_output and zxdg_output_manager_v1); others are left alone.
void ScreenBindGlobal(wl_registry* registry, uint32_t name, const char* interface, uint32_t version);
// Follows which screen the surface is on.
void ScreenTrackSurface(wl_surface* surface);
// The screen the surface is on (the first one until the compositor has said); all zeros when it is not known.
ScreenArea ScreenOfSurface();

#endif
