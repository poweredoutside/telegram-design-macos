#pragma once

#include "settings/settings_type.h"
#include "ui/style/style_core_types.h"

namespace Window {
class SectionWidget;
class SessionController;
} // namespace Window

class PeerData;

namespace Settings {

enum class MainSettingsItem {
	Premium,
	Stars,
	Business,
	SendGift,
	Faq,
	Features,
	AskQuestion,
	AiChat,
};

[[nodiscard]] rpl::producer<bool> MainSettingsItemShownValue(
	MainSettingsItem item);
[[nodiscard]] Type TelegaId();
void ForEachTelegaSection(
	not_null<Window::SessionController*> controller,
	Fn<void(Type, QString, const style::icon&)> add);
[[nodiscard]] bool IsTelegaAiChat(const Window::SectionWidget *section);
[[nodiscard]] QString TelegaComplaintLabel();
[[nodiscard]] bool CanFileTelegaComplaint(PeerData *peer);
void ShowTelegaComplaint(
	not_null<Window::SessionController*> controller,
	not_null<PeerData*> peer);

void ShowTelegaAiChat(not_null<Window::SessionController*> controller);
[[nodiscard]] QString TelegaSettingsLabel();
[[nodiscard]] QString TelegaAiChatLabel();
[[nodiscard]] QString GhostModeLabel();
[[nodiscard]] QString StreamerModeLabel();

} // namespace Settings
