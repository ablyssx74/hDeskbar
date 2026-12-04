/*
 * Copyright 2026, Kris Beazley
 * All rights reserved. Distributed under the terms of the MIT license.
 *
 * Starting hDeskbar at login, through the desktop's autostart folder (~/.config/autostart).
 */
#ifndef HDESKBAR_AUTOSTART_H
#define HDESKBAR_AUTOSTART_H

bool AutostartEnabled();
bool SetAutostart(bool on);

#endif
