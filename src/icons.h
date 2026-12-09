/*
 * Copyright 2026, Kris Beazley
 * All rights reserved. Distributed under the terms of the MIT license.
 */
#ifndef HDESKBAR_ICONS_H
#define HDESKBAR_ICONS_H

#include <cairo/cairo.h>

#include <memory>
#include <string>

using IconRef = std::shared_ptr<cairo_surface_t>;

IconRef MakeIconRef(cairo_surface_t* surface);

// An icon of the user's icon theme (the theme's Inherits chain, then hicolor and the pixmaps), px pixels square; name may be
// a path. extraDir is searched first (a StatusNotifierItem's IconThemePath). Pictures are kept for next time.
IconRef CachedIcon(const std::string& name, int px, const std::string& extraDir = std::string());

// Looks whether the icon theme in use (the desktop's, or the one chosen in hDesktop) has changed; true when it has, and
// the pictures are then looked up anew.
bool FollowIconTheme();

// The picture hDesktop's "Choose Icon..." set for a program (its desktop file id, else its app_id), or "" for none.
std::string ChosenIconFor(const std::string& desktopId, const std::string& appId);

// Looks whether hDesktop's chosen icons have changed; true when they have.
bool FollowChosenIcons();

#endif
