/*
 * Copyright 2026, Kris Beazley
 * All rights reserved. Distributed under the terms of the MIT license.
 *
 * Starting programs so that each runs in a systemd scope of its own: stopping or restarting hDeskbar then leaves them running.
 */
#ifndef HDESKBAR_SPAWN_H
#define HDESKBAR_SPAWN_H

#include <gio/gio.h>

#include <string>

// Runs a shell command, detached.
void RunDetached(const std::string& command);

// The launch context to start a desktop entry or open an address with; the caller unrefs it.
GAppLaunchContext* NewLaunchContext();

#endif
