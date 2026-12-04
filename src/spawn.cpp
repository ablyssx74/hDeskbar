/*
 * Copyright 2026, Kris Beazley
 * All rights reserved. Distributed under the terms of the MIT license.
 */

#include "spawn.h"

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>

#include "util.h"

namespace {

// A program started from here begins in hDeskbar's systemd unit, and stopping that unit closes everything in it. So each is
// moved into a scope of its own under app.slice, as KDE's and GNOME's launchers do. Without systemd the call just fails, and
// there is nothing to be closed along with hDeskbar anyway.
void MoveToOwnScope(pid_t pid, const std::string& name, bool wait)
{
	if (pid <= 0)
		return;
	GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
	if (bus == nullptr)
		return;
	// "app-hdeskbar-<program>-<pid>.scope", the program's name escaped as systemd does it
	std::string unit = "app-hdeskbar-";
	for (unsigned char c : name.substr(0, 60)) {
		if (g_ascii_isalnum(c) || c == '_' || c == '.' || c == ':')
			unit += static_cast<char>(c);
		else {
			char escaped[8];
			snprintf(escaped, sizeof(escaped), "\\x%02x", c);
			unit += escaped;
		}
	}
	unit += "-" + std::to_string(pid) + ".scope";
	GVariantBuilder properties;
	g_variant_builder_init(&properties, G_VARIANT_TYPE("a(sv)"));
	const guint32 id = static_cast<guint32>(pid);
	g_variant_builder_add(&properties, "(sv)", "PIDs", g_variant_new_fixed_array(G_VARIANT_TYPE_UINT32, &id, 1, sizeof(id)));
	g_variant_builder_add(&properties, "(sv)", "Slice", g_variant_new_string("app.slice"));
	g_variant_builder_add(&properties, "(sv)", "Description", g_variant_new_string((name + " (started by hDeskbar)").c_str()));
	g_variant_builder_add(&properties, "(sv)", "CollectMode", g_variant_new_string("inactive-or-failed"));
	GVariant* call = g_variant_new("(ssa(sv)a(sa(sv)))", unit.c_str(), "fail", &properties, nullptr);
	if (wait) {
		GError* error = nullptr;
		GVariant* reply = g_dbus_connection_call_sync(bus, "org.freedesktop.systemd1", "/org/freedesktop/systemd1",
			"org.freedesktop.systemd1.Manager", "StartTransientUnit", call, nullptr, G_DBUS_CALL_FLAGS_NO_AUTO_START, 1000,
			nullptr, &error);
		if (reply != nullptr)
			g_variant_unref(reply);
		else
			DebugLog("no scope for %s: %s\n", name.c_str(), error != nullptr ? error->message : "?");
		g_clear_error(&error);
	} else {
		g_dbus_connection_call(bus, "org.freedesktop.systemd1", "/org/freedesktop/systemd1",
			"org.freedesktop.systemd1.Manager", "StartTransientUnit", call, nullptr, G_DBUS_CALL_FLAGS_NO_AUTO_START, 5000,
			nullptr, nullptr, nullptr);
	}
	g_object_unref(bus);
}

// (told the process it started; an app started over D-Bus is not hDeskbar's child, and needs no moving)
void Launched(GAppLaunchContext*, GAppInfo* started, GVariant* platform, gpointer)
{
	gint32 child = 0;
	if (platform == nullptr || !g_variant_lookup(platform, "pid", "i", &child))
		return;
	std::string name = g_app_info_get_id(started) != nullptr ? g_app_info_get_id(started) : "app";
	if (g_str_has_suffix(name.c_str(), ".desktop"))
		name.resize(name.size() - 8);
	MoveToOwnScope(child, name, false);
}

}	// namespace

GAppLaunchContext* NewLaunchContext()
{
	GAppLaunchContext* context = g_app_launch_context_new();
	g_signal_connect(context, "launched", G_CALLBACK(Launched), nullptr);
	return context;
}

// A double fork and setsid, so that the command never becomes a zombie of hDeskbar's. It waits until it has been moved out of
// hDeskbar's unit, so that nothing it starts stays behind.
void RunDetached(const std::string& command)
{
	if (command.empty())
		return;
	int report[2] = {-1, -1}, go[2] = {-1, -1};
	if (pipe2(report, O_CLOEXEC) != 0)
		return;
	if (pipe2(go, O_CLOEXEC) != 0) {
		close(report[0]);
		close(report[1]);
		return;
	}
	const pid_t pid = fork();
	if (pid == 0) {
		setsid();
		const pid_t grandchild = fork();
		if (grandchild != 0) {
			if (write(report[1], &grandchild, sizeof(grandchild)) != sizeof(grandchild))
				_exit(1);
			_exit(0);
		}
		close(report[1]);
		close(go[1]);
		char ready;
		while (read(go[0], &ready, 1) < 0 && errno == EINTR) {
		}
		const int devnull = open("/dev/null", O_RDWR);
		if (devnull >= 0) {
			dup2(devnull, STDIN_FILENO);
			if (!gDebugEnabled) {
				dup2(devnull, STDOUT_FILENO);
				dup2(devnull, STDERR_FILENO);
			}
			if (devnull > 2)
				close(devnull);
		}
		execl("/bin/sh", "sh", "-c", command.c_str(), static_cast<char*>(nullptr));
		_exit(127);
	}
	close(report[1]);
	if (pid > 0) {
		pid_t started = 0;
		if (read(report[0], &started, sizeof(started)) == sizeof(started))
			MoveToOwnScope(started, command.substr(0, command.find(' ')), true);
		if (write(go[1], "g", 1) != 1)
			WarnLog("cannot run %s\n", command.c_str());
		int status = 0;
		waitpid(pid, &status, 0);
	} else
		WarnLog("cannot run %s\n", command.c_str());
	close(report[0]);
	close(go[0]);
	close(go[1]);
}
