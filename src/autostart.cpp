/*
 * Copyright 2026, Kris Beazley
 * All rights reserved. Distributed under the terms of the MIT license.
 */

#include "autostart.h"

#include <glib.h>
#include <glib/gstdio.h>

#include <string>

#include "util.h"

namespace {

constexpr const char* kGroup = "Desktop Entry";

std::string UserEntry()
{
	return std::string(g_get_user_config_dir()) + "/autostart/hdeskbar.desktop";
}

// The program to start: the installed one, or else this very one.
std::string Program()
{
	char* found = g_find_program_in_path("hdeskbar");
	if (found == nullptr)
		found = g_file_read_link("/proc/self/exe", nullptr);
	const std::string program = found != nullptr ? found : "hdeskbar";
	g_free(found);
	return program;
}

// whether an entry is there and not switched off
bool Active(const std::string& path)
{
	GKeyFile* file = g_key_file_new();
	bool active = false;
	if (g_key_file_load_from_file(file, path.c_str(), G_KEY_FILE_NONE, nullptr)) {
		active = !g_key_file_get_boolean(file, kGroup, "Hidden", nullptr);
		if (g_key_file_has_key(file, kGroup, "X-GNOME-Autostart-enabled", nullptr))
			active = active && g_key_file_get_boolean(file, kGroup, "X-GNOME-Autostart-enabled", nullptr);
	}
	g_key_file_free(file);
	return active;
}

}	// namespace

bool AutostartEnabled()
{
	// (the user's own entry, when there is one, overrides the system's)
	if (g_file_test(UserEntry().c_str(), G_FILE_TEST_EXISTS))
		return Active(UserEntry());
	return Active("/etc/xdg/autostart/hdeskbar.desktop");
}

bool SetAutostart(bool on)
{
	const std::string path = UserEntry();
	GKeyFile* file = g_key_file_new();
	// an entry that is there keeps what it says (its own command, say); switching off only marks it hidden
	if (!g_key_file_load_from_file(file, path.c_str(), static_cast<GKeyFileFlags>(G_KEY_FILE_KEEP_COMMENTS
			| G_KEY_FILE_KEEP_TRANSLATIONS), nullptr)) {
		char* quoted = g_shell_quote(Program().c_str());
		const std::string program = Program();
		g_key_file_set_string(file, kGroup, "Type", "Application");
		g_key_file_set_string(file, kGroup, "Name", "hDeskbar");
		g_key_file_set_string(file, kGroup, "Exec", program.find(' ') == std::string::npos ? program.c_str() : quoted);
		g_key_file_set_string(file, kGroup, "Icon", "hdeskbar");
		g_key_file_set_boolean(file, kGroup, "Terminal", FALSE);
		g_free(quoted);
	}
	if (on) {
		g_key_file_remove_key(file, kGroup, "Hidden", nullptr);
		if (g_key_file_has_key(file, kGroup, "X-GNOME-Autostart-enabled", nullptr))
			g_key_file_set_boolean(file, kGroup, "X-GNOME-Autostart-enabled", TRUE);
	} else
		g_key_file_set_boolean(file, kGroup, "Hidden", TRUE);
	g_mkdir_with_parents((std::string(g_get_user_config_dir()) + "/autostart").c_str(), 0755);
	GError* error = nullptr;
	const bool saved = g_key_file_save_to_file(file, path.c_str(), &error);
	if (!saved)
		WarnLog("cannot write %s: %s\n", path.c_str(), error != nullptr ? error->message : "?");
	g_clear_error(&error);
	g_key_file_free(file);
	return saved;
}
