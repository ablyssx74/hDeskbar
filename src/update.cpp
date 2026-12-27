/*
 * Copyright 2026, Kris Beazley
 * All rights reserved. Distributed under the terms of the MIT license.
 */

#include "update.h"

#include <curl/curl.h>
#include <gio/gio.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#include "alert.h"
#include "settings.h"
#include "spawn.h"
#include "util.h"

namespace {

const char* const kReleasesUrl = "https://api.github.com/repos/ablyssx74/hDeskbar/releases?per_page=100";
const char* const kRepositoryUrl = "https://github.com/ablyssx74/hDeskbar";

size_t WriteCallback(void* contents, size_t size, size_t count, void* user)
{
	static_cast<std::string*>(user)->append(static_cast<char*>(contents), size * count);
	return size * count;
}

// v1.2.3 (or 1.2.3) as one number to compare.
int FlattenVersion(const char* text)
{
	int a = 0, b = 0, c = 0;
	const char* d = text;
	while (*d != '\0' && !g_ascii_isdigit(*d))
		d++;
	sscanf(d, "%d.%d.%d", &a, &b, &c);
	return a * 1000000 + b * 1000 + c;
}

// A desktop notification. done is told whether a notification server took it (there may be none, and then a window says it).
void SendNotification(const std::string& title, const std::string& body, std::function<void(bool)> done)
{
	GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
	if (bus == nullptr) {
		done(false);
		return;
	}
	GVariantBuilder actions, hints;
	g_variant_builder_init(&actions, G_VARIANT_TYPE("as"));
	g_variant_builder_init(&hints, G_VARIANT_TYPE("a{sv}"));
	g_variant_builder_add(&hints, "{sv}", "desktop-entry", g_variant_new_string("hdeskbar"));
	auto* callback = new std::function<void(bool)>(std::move(done));
	g_dbus_connection_call(bus, "org.freedesktop.Notifications", "/org/freedesktop/Notifications",
		"org.freedesktop.Notifications", "Notify",
		g_variant_new("(susssasa{sv}i)", "hDeskbar", 0u, "system-software-update", title.c_str(), body.c_str(), &actions, &hints, -1),
		G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, 5000, nullptr,
		[](GObject* source, GAsyncResult* result, gpointer data) {
			auto* callback = static_cast<std::function<void(bool)>*>(data);
			GError* error = nullptr;
			GVariant* reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
			if (reply != nullptr)
				g_variant_unref(reply);
			else
				DebugLog("notification not shown: %s\n", error != nullptr ? error->message : "unknown error");
			g_clear_error(&error);
			(*callback)(reply != nullptr);
			delete callback;
		}, callback);
	g_object_unref(bus);
}

// The update window (linux/update_window.cpp, a program of its own, in Qt): what changed, the download with its checksum,
// the install. It is under build/ in a source tree, in ../lib/hdeskbar once installed. False when it is not there.
bool StartUpdateWindow(const std::string& remote)
{
	int a = 0, b = 0, c = 0;
	const char* digits = remote.c_str();
	while (*digits != '\0' && !g_ascii_isdigit(*digits))
		digits++;
	if (sscanf(digits, "%d.%d.%d", &a, &b, &c) != 3)
		return false;
	const std::string version = std::to_string(a) + "." + std::to_string(b) + "." + std::to_string(c);
	char* number = g_file_read_link("/proc/self/exe", nullptr);
	if (number == nullptr)
		return false;
	char* here = g_path_get_dirname(number);
	g_free(number);
	const std::string folder = here;
	g_free(here);
	const char* running = APP_VERSION;
	while (*running != '\0' && !g_ascii_isdigit(*running))
		running++;
	for (const std::string& program : {folder + "/build/hdeskbar-update", folder + "/../lib/hdeskbar/hdeskbar-update"}) {
		if (!g_file_test(program.c_str(), G_FILE_TEST_IS_EXECUTABLE))
			continue;
		char* quoted = g_shell_quote(program.c_str());
		// (in a scope of its own, so that restarting hDeskbar from it does not end it)
		RunDetached(std::string(quoted) + " --name hDeskbar --repo ablyssx74/hDeskbar --package hdeskbar-git --tag v" + version
			+ " --version " + version + " --running " + running + " --pid " + std::to_string(getpid()));
		g_free(quoted);
		return true;
	}
	return false;
}

// The newest version that has a package of this program for this machine, as "v1.2.3", from GitHub's list of releases;
// empty when none has one. (The VERSION file also counts releases made only for other systems.)
std::string NewestLinuxRelease(const std::string& releases)
{
	struct utsname machine;
	if (uname(&machine) != 0) return std::string();
	const std::string start = "/hdeskbar-git-", end = std::string("-") + machine.machine + ".pkg.tar.zst";
	std::string newest;
	int best = 0;
	for (size_t at = releases.find(start); at != std::string::npos; at = releases.find(start, at + 1)) {
		const size_t name = at + start.size(), quote = releases.find('"', name);
		if (quote == std::string::npos) break;
		// (the end of a download address: the name, then the closing quote)
		const std::string rest = releases.substr(name, quote - name);
		if (rest.size() < end.size() || rest.compare(rest.size() - end.size(), end.size(), end) != 0
			|| rest.find_first_of("/ \\") != std::string::npos) continue;
		int a = 0, b = 0, c = 0;
		if (sscanf(rest.c_str(), "%d.%d.%d", &a, &b, &c) != 3) continue;
		const int number = a * 1000000 + b * 1000 + c;
		if (number <= best) continue;
		best = number;
		newest = "v" + std::to_string(a) + "." + std::to_string(b) + "." + std::to_string(c);
	}
	return newest;
}

}	// namespace

void StartUpdateChecker()
{
	if (!gSettings.checkForUpdates)
		return;
	std::thread([]() {
		// (the bar draws its first pictures first)
		std::this_thread::sleep_for(std::chrono::seconds(5));
		CURL* curl = curl_easy_init();
		if (curl == nullptr)
			return;
		const char* url = getenv("HDESKBAR_UPDATE_URL");		// (for testing)
		std::string buffer;
		curl_easy_setopt(curl, CURLOPT_URL, url != nullptr ? url : kReleasesUrl);
		curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
		curl_easy_setopt(curl, CURLOPT_WRITEDATA, &buffer);
		curl_easy_setopt(curl, CURLOPT_USERAGENT, "hdeskbar/1.0");
		curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
		curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
		const CURLcode result = curl_easy_perform(curl);
		long status = 0;
		curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
		curl_easy_cleanup(curl);
		// (a file: URL has no HTTP status)
		if (result != CURLE_OK || (status != 200 && status != 0)) {
			DebugLog("update check failed: %s (HTTP %ld)\n", curl_easy_strerror(result), status);
			return;
		}
		const std::string remote = NewestLinuxRelease(buffer);
		DebugLog("update check: local %s, remote %s\n", APP_VERSION, remote.c_str());
		if (remote.empty() || FlattenVersion(remote.c_str()) <= FlattenVersion(APP_VERSION)) {
			DebugLog("update check: up to date\n");
			return;
		}
		g_idle_add([](gpointer data) -> gboolean {
			auto* newer = static_cast<std::string*>(data);
			const std::string remote = *newer;
			delete newer;
			if (StartUpdateWindow(remote))
				return G_SOURCE_REMOVE;
			// without the window: a notification, or an alert where none can be shown
			const std::string message = "A newer version of hDeskbar is available! (" + remote + ")";
			SendNotification("Update Available", message, [message](bool shown) {
				DebugLog("update notification %s\n", shown ? "shown" : "failed, showing an alert");
				if (shown)
					return;
				ShowAlert("Update Available", message + "\n\nYou are running " APP_VERSION ".", { "Later", "Open GitHub" },
					[](int choice) {
						if (choice == 1)
							RunDetached(std::string("xdg-open ") + kRepositoryUrl);
					}, 1);
			});
			return G_SOURCE_REMOVE;
		}, new std::string(remote));
	}).detach();
}
