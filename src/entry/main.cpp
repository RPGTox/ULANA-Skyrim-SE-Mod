// SPDX-License-Identifier: MIT
//
// ULANA for Skyrim Special Edition: the SKSE plugin entry. Maps the game's lifecycle onto the Runtime:
//
//   SKSE kDataLoaded                  install (hook, adapter, features); nothing is sent
//   SKSE kPostLoadGame / kNewGame     SessionStart: hello_ULANA, or game_session on a running link
//   SKSE kSaveGame                    Saved: game_saved
//   MainMenu opening                  MainMenu: goodbye_ULANA (main_menu)
//   the game closing                  goodbye_ULANA (game_closing), seen by the Lifecycle feature
//   SKSE kPreLoadGame                 nothing (the load's game_session ends the conversation)
//   every frame (input dispatch)      Runtime::Tick, then the adapter's Tick

#include <fstream>

#include "features/Runtime.h"
#include "game/Actions.h"
#include "game/Dialogues.h"
#include "game/Hold.h"
#include "game/Hooks.h"
#include "game/SkyrimAdapter.h"

namespace
{
	// Never destroyed: the game closing is handled while the game still runs (goodbye_ULANA), not at unload.
	game::SkyrimAdapter* g_game = nullptr;
	features::Runtime* g_runtime = nullptr;
	core::GameClock g_clock;  // stops while the game is paused (lines, faces, subtitles)
	std::ofstream g_protocol;

	void SetUpLogs()
	{
		core::log::SetSink([](core::log::Level a_level, std::string_view a_text) {
			switch (a_level) {
			case core::log::Level::kDebug: logger::debug("{}", a_text); break;
			case core::log::Level::kInfo: logger::info("{}", a_text); break;
			case core::log::Level::kWarn: logger::warn("{}", a_text); break;
			default: logger::error("{}", a_text); break;
			}
		});
		// Every message, both ways, one line each: ULANA_protocol.log beside the plugin's log.
		if (auto dir = logger::log_directory()) {
			g_protocol.open(*dir / "ULANA_protocol.log", std::ios::trunc);
		}
	}

	class MenuSink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
	{
	public:
		static MenuSink* Get()
		{
			static MenuSink sink;
			return &sink;
		}

		RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
		{
			if (a_event && a_event->opening && a_event->menuName == RE::MainMenu::MENU_NAME) {
				SKSE::GetTaskInterface()->AddTask([] {
					if (g_runtime) g_runtime->MainMenu();
				});
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	void Install()
	{
		if (!game::Hooks::Install()) return;
		if (g_runtime) return;
		g_game = new game::SkyrimAdapter(g_clock);
		g_runtime = new features::Runtime(*g_game, g_clock);
		g_game->Install();

		features::Runtime::Config config;
		config.mod_version = ULANA_MOD_VERSION;
		config.protocol_log = [](std::string_view a_line) {
			if (g_protocol.is_open()) {
				g_protocol << a_line << '\n';
				g_protocol.flush();
			}
		};
		config.on_debug_log = [](bool a_on) { spdlog::set_level(a_on ? spdlog::level::debug : spdlog::level::info); };
		std::vector<std::unique_ptr<features::Feature>> gameOnly;
		gameOnly.push_back(std::make_unique<game::Hold>());
		gameOnly.push_back(std::make_unique<game::Dialogues>());
		g_runtime->Install(std::move(config), std::move(gameOnly));
		core::log::Info("capabilities: {}", core::Dump(g_runtime->Capabilities()));

		if (auto ui = RE::UI::GetSingleton()) ui->AddEventSink<RE::MenuOpenCloseEvent>(MenuSink::Get());
		game::Hooks::OnFrame([] {
			g_runtime->Tick();
			g_game->Tick();
		});
	}

	void Dispatch(SKSE::MessagingInterface::Message* a_msg)
	{
		switch (a_msg->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			Install();
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			if (g_runtime) g_runtime->SessionStart();
			break;
		case SKSE::MessagingInterface::kSaveGame:
			if (g_runtime) {
				const char* name = static_cast<const char*>(a_msg->data);
				g_runtime->Saved(name ? std::string(name, strnlen(name, a_msg->dataLen)) : std::string());
			}
			break;
		default:
			break;
		}
	}

	void OnSkseMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		try {
			Dispatch(a_msg);
		} catch (const std::exception& e) {
			logger::error("SKSE message {}: {}", a_msg ? a_msg->type : 0, e.what());
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SetUpLogs();
	logger::info("ULANA for Skyrim SE {} loading", ULANA_MOD_VERSION);
	SKSE::GetMessagingInterface()->RegisterListener(OnSkseMessage);
	game::Actions::InstallSerialization();
	return true;
}
