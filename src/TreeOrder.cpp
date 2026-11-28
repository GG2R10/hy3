#include <optional>
#include <string>

#include <format>
#include <hyprland/src/helpers/MiscFunctions.hpp>
#include <hyprland/src/ipc/s1/S1.hpp>
#include <hyprland/src/ipc/s2/S2.hpp>
#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>

#include "Hy3Layout.hpp"
#include "TreeOrder.hpp"
#include "globals.hpp"

static bool g_active = false;
static std::optional<uint64_t> g_pendingCheck;
static std::string g_lastOrder = "[]";
static SP<IPC::Socket1::SCommand> g_orderCommand;

static void appendWindows(Hy3Node& node, std::string& out) {
	if (node.is_group()) {
		for (auto& child: node.as_group().children) appendWindows(*child, out);
		return;
	}

	// Not as_window(): it throws if the target is gone.
	auto target = static_cast<Hy3TargetNode&>(node).target.lock();
	auto window = target ? target->window() : nullptr;
	if (!window) return;

	if (!out.empty()) out += ',';
	out += std::format("\"0x{:x}\"", (uintptr_t) window.get());
}

// [{"workspace":"1","windows":["0x...", ...]}, ...], depth first, tabs in order.
static std::string treeOrder() {
	std::string out;

	for (auto* hy3: g_hy3Instances) {
		if (!hy3->root) continue;
		auto workspace = hy3->workspace();
		if (!workspace) continue;

		std::string windows;
		appendWindows(*hy3->root, windows);
		if (windows.empty()) continue;

		if (!out.empty()) out += ',';
		out += std::format(
		    R"({{"workspace":"{}","windows":[{}]}})",
		    escapeJSONStrings(workspace->addressableName()),
		    windows
		);
	}

	return "[" + out + "]";
}

// No data: socket2 truncates long events, so listeners ask for the order.
static void announce() {
	if (auto& socket = IPC::Socket2::sock()) socket->postEvent({.event = "hy3order", .data = ""});
}

static void checkTreeOrder() {
	g_pendingCheck.reset();

	auto order = treeOrder();
	if (order == g_lastOrder) return;

	g_lastOrder = std::move(order);
	announce();
}

void treeOrderChanged() {
	if (!g_active || g_pendingCheck) return;
	g_pendingCheck = g_pEventLoopManager->doLater(checkTreeOrder);
}

void initTreeOrder() {
	// The library can stay mapped across a reload, and with it these.
	g_lastOrder = "[]";

	g_orderCommand = HyprlandAPI::registerHyprCtlCommand(
	    PHANDLE,
	    {
	        .name = "hy3order",
	        .match = IPC::Socket1::COMMAND_MATCH_EXACT,
	        .handler = [](const IPC::Socket1::SRequest&) {
		        return IPC::Socket1::SResponse(treeOrder());
	        },
	    }
	);
	g_active = true;
}

void exitTreeOrder() {
	// Layouts are still torn down after this: nothing may be scheduled then, as
	// it would run after the plugin is unloaded.
	g_active = false;
	if (g_pendingCheck) g_pEventLoopManager->removeDoLater(*g_pendingCheck);
	g_pendingCheck.reset();

	if (g_orderCommand) HyprlandAPI::unregisterHyprCtlCommand(PHANDLE, g_orderCommand);
	g_orderCommand.reset();

	// So listeners ask again, and find the command gone.
	announce();
}
