/*
 * Copyright 2026, Kris Beazley
 * All rights reserved. Distributed under the terms of the MIT license.
 */
#ifndef HDESKBAR_WALLPAPER_H
#define HDESKBAR_WALLPAPER_H

#include "style.h"

// Whether there is a wallpaper to ask for (KDE Plasma).
bool WallpaperColorsAvailable();

// Looks at the wallpaper; true when the color it suggests has changed.
bool FollowWallpaper();

// The color of the wallpaper looked at last; false when it has none worth taking (or there is no wallpaper to ask for).
bool WallpaperColor(Color* color);

#endif
