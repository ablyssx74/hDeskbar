#include "screen.h"

#include "xdg-output-unstable-v1-client-protocol.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <vector>

namespace {

struct Screen {
	wl_output* output = nullptr;
	zxdg_output_v1* described = nullptr;
	uint32_t name = 0;
	ScreenArea area;
};

std::vector<std::unique_ptr<Screen>> sScreens;
zxdg_output_manager_v1* sManager = nullptr;
std::vector<wl_output*> sOn;		// the screens the surface is on, the latest last

void LogicalPosition(void* data, zxdg_output_v1*, int32_t x, int32_t y)
{
	static_cast<Screen*>(data)->area.x = x;
	static_cast<Screen*>(data)->area.y = y;
}

void LogicalSize(void* data, zxdg_output_v1*, int32_t width, int32_t height)
{
	static_cast<Screen*>(data)->area.width = width;
	static_cast<Screen*>(data)->area.height = height;
}

const zxdg_output_v1_listener kDescribedListener = { LogicalPosition, LogicalSize, [](void*, zxdg_output_v1*) {},
	[](void*, zxdg_output_v1*, const char*) {}, [](void*, zxdg_output_v1*, const char*) {} };

void Describe(Screen& screen)
{
	if (sManager == nullptr || screen.described != nullptr)
		return;
	screen.described = zxdg_output_manager_v1_get_xdg_output(sManager, screen.output);
	zxdg_output_v1_add_listener(screen.described, &kDescribedListener, &screen);
}

void Entered(void*, wl_surface*, wl_output* output)
{
	sOn.push_back(output);
}

void Left(void*, wl_surface*, wl_output* output)
{
	sOn.erase(std::remove(sOn.begin(), sOn.end(), output), sOn.end());
}

}	// namespace

void ScreenBindGlobal(wl_registry* registry, uint32_t name, const char* interface, uint32_t version)
{
	if (strcmp(interface, wl_output_interface.name) == 0) {
		// (bound a second time, only to tell the screens apart: version 1 sends nothing that needs a listener here)
		auto screen = std::make_unique<Screen>();
		screen->output = static_cast<wl_output*>(wl_registry_bind(registry, name, &wl_output_interface, 1));
		screen->name = name;
		static const wl_output_listener ignore = { [](void*, wl_output*, int32_t, int32_t, int32_t, int32_t, int32_t,
				const char*, const char*, int32_t) {}, [](void*, wl_output*, uint32_t, int32_t, int32_t, int32_t) {},
			nullptr, nullptr, nullptr, nullptr };
		wl_output_add_listener(screen->output, &ignore, nullptr);
		Describe(*screen);
		sScreens.push_back(std::move(screen));
	} else if (strcmp(interface, zxdg_output_manager_v1_interface.name) == 0) {
		sManager = static_cast<zxdg_output_manager_v1*>(
			wl_registry_bind(registry, name, &zxdg_output_manager_v1_interface, std::min(version, 3u)));
		for (auto& screen : sScreens)
			Describe(*screen);
	}
}

void ScreenTrackSurface(wl_surface* surface)
{
	static wl_surface_listener listener = {};
	listener.enter = Entered;
	listener.leave = Left;
	wl_surface_add_listener(surface, &listener, nullptr);
}

ScreenArea ScreenOfSurface()
{
	// (an enter is sent for every binding of an output, the ones made here among them)
	for (auto it = sOn.rbegin(); it != sOn.rend(); ++it) {
		for (const auto& screen : sScreens) {
			if (screen->output == *it)
				return screen->area;
		}
	}
	return sScreens.empty() ? ScreenArea() : sScreens.front()->area;
}
