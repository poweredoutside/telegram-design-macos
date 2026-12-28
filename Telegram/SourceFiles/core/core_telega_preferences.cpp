#include "core/core_telega_preferences.h"

#include "core/core_telega_material.h"
#include "core/core_telega_menu.h"

#include "base/platform/base_platform_info.h"

#include "core/application.h"
#include "core/core_settings.h"
#include "history/history.h"
#include "history/history_item.h"
#include "ui/userpic_rounding.h"
#include "ui/style/style_material.h"

#include <QtCore/QLocale>
#include <QtCore/QRegularExpression>
#include <QtCore/QTime>

namespace Core::Telega {
namespace {

constexpr auto kGoogleTranslation = "telega.translation.use-google";
constexpr auto kHideStories = "telega.dialogs.hide-stories";
constexpr auto kProtectWindow = "telega.window.capture-protection";
constexpr auto kCommaAfterMention = "telega.compose.comma-after-mention";
constexpr auto kHideCopyToast = "telega.messages.hide-copy-toast";
constexpr auto kHideBubbleTails = "telega.messages.hide-bubble-tails";
constexpr auto kHideFastShare = "telega.messages.hide-fast-share";
constexpr auto kPlainReplyPreviews = "telega.messages.plain-reply-previews";
constexpr auto kPauseVideoInBackground = "telega.media.pause-in-background";
constexpr auto kPreferOriginalVideo = "telega.media.prefer-original-video";
constexpr auto kVideoSeekStep = "telega.media.video-seek-step";
constexpr auto kDefaultPhotoHd = "telega.media.default-photo-hd";
constexpr auto kGifSearchBot = "telega.media.gif-search-bot";
constexpr auto kBottomAction = "telega.messages.channel-bottom-action";
constexpr auto kStickerTime = "telega.messages.sticker-time";
constexpr auto kStickerScale = "telega.messages.sticker-scale";
constexpr auto kNavigation = "telega.appearance.navigation";
constexpr auto kTelegramNavigation = "telega.appearance.telegram-navigation";
constexpr auto kGhostModeSelection = "telega.privacy.ghost-mode-selection";
constexpr auto kDownloadMode = "telega.transfer.download-mode";
constexpr auto kAppIcon = "telega.appearance.app-icon";
constexpr auto kAppIconSquare = "telega.appearance.app-icon-square";
constexpr auto kInterfaceStyle = "telega.appearance.interface-style";
constexpr auto kLegacyThemeStyle = "telega.theme.legacy-style";

auto InterfaceStyleAtStartup = InterfaceStyle::MacOS;

constexpr auto kGhostOptions = std::array{
	DisplayOption::PauseAutomaticChatReads,
	DisplayOption::HideStoryViewReceipts,
	DisplayOption::HideTypingIndicator,
	DisplayOption::SetOfflineAfterSending,
	DisplayOption::HideOnlineAnnouncements,
};

int CurrentGhostModeSelection() {
	auto selection = 0;
	for (auto i = 0; i != int(kGhostOptions.size()); ++i) {
		if (DisplayEnabled(kGhostOptions[i])) {
			selection |= 1 << i;
		}
	}
	return selection;
}

constexpr auto kMaterialKeys = std::array{
	"telega.material.google-sans",
	"telega.material.grouped",
	"telega.material.rounded-selection",
	"telega.material.floating-field",
	"telega.material.rounded-menu",
	"telega.material.expressive",
	"telega.material.switches",
	"telega.material.muted-switches",
	"telega.material.sliders",
};

AppIconAppearance &AppIconAtStartup() {
	static auto appearance = AppIconAppearance();
	return appearance;
}

rpl::variable<ChannelBottomAction> &ChannelAction() {
	static auto value = rpl::variable<ChannelBottomAction>(ChannelBottomAction(
		std::clamp(App().settings().readPref<int>(kBottomAction, 0), 0, 2)));
	return value;
}

StickerTimestamp &StickerTimeSetting() {
	static auto value = StickerTimestamp(std::clamp(
		App().settings().readPref<int>(kStickerTime, 0), 0, 2));
	return value;
}

int &StickerScaleSetting() {
	static auto value = std::clamp(
		App().settings().readPref<int>(kStickerScale, 100), 60, 140);
	return value;
}

template <DisplayOption Option>
auto DisplaySetting(const char *key) {
	static auto value = rpl::variable<bool>(
		App().settings().readPref<bool>(key, false));
	return std::pair(key, &value);
}

std::pair<const char*, rpl::variable<bool>*> DisplaySetting(
		DisplayOption option) {
	switch (option) {
	case DisplayOption::ProfilePhotoDc:
		return DisplaySetting<DisplayOption::ProfilePhotoDc>(
			"telega.profile.show-photo-dc");
	case DisplayOption::RelativeLastSeen:
		return DisplaySetting<DisplayOption::RelativeLastSeen>(
			"telega.profile.relative-last-seen");
	case DisplayOption::WideChannelPosts:
		return DisplaySetting<DisplayOption::WideChannelPosts>(
			"telega.messages.wide-channel-posts");
	case DisplayOption::TimeWithSeconds:
		return DisplaySetting<DisplayOption::TimeWithSeconds>(
			"telega.messages.time-with-seconds");
	case DisplayOption::HideDefaultGreetingSticker:
		return DisplaySetting<DisplayOption::HideDefaultGreetingSticker>(
			"telega.compose.hide-default-greeting-sticker");
	case DisplayOption::EditedIcon:
		return DisplaySetting<DisplayOption::EditedIcon>(
			"telega.messages.edited-icon");
	case DisplayOption::ForwardCount:
		return DisplaySetting<DisplayOption::ForwardCount>(
			"telega.messages.forward-count");
	case DisplayOption::ExactViewCounts:
		return DisplaySetting<DisplayOption::ExactViewCounts>(
			"telega.messages.exact-view-counts");
	case DisplayOption::RoundedContactAvatars:
		return DisplaySetting<DisplayOption::RoundedContactAvatars>(
			"telega.appearance.rounded-contact-avatars");
	case DisplayOption::HideSidebarStatus:
		return DisplaySetting<DisplayOption::HideSidebarStatus>(
			"telega.appearance.hide-sidebar-status");
	case DisplayOption::HideMacNavigationContacts:
		return DisplaySetting<DisplayOption::HideMacNavigationContacts>(
			"telega.appearance.hide-mac-navigation-contacts");
	case DisplayOption::HideMacNavigationCalls:
		return DisplaySetting<DisplayOption::HideMacNavigationCalls>(
			"telega.appearance.hide-mac-navigation-calls");
	case DisplayOption::HideSenderMiniAvatars:
		return DisplaySetting<DisplayOption::HideSenderMiniAvatars>(
			"telega.dialogs.hide-sender-mini-avatars");
	case DisplayOption::AccentSenderNames:
		return DisplaySetting<DisplayOption::AccentSenderNames>(
			"telega.messages.accent-sender-names");
	case DisplayOption::HidePrivateReactions:
		return DisplaySetting<DisplayOption::HidePrivateReactions>(
			"telega.messages.hide-private-reactions");
	case DisplayOption::HideGroupReactions:
		return DisplaySetting<DisplayOption::HideGroupReactions>(
			"telega.messages.hide-group-reactions");
	case DisplayOption::HideChannelReactions:
		return DisplaySetting<DisplayOption::HideChannelReactions>(
			"telega.messages.hide-channel-reactions");
	case DisplayOption::HideSendAs:
		return DisplaySetting<DisplayOption::HideSendAs>(
			"telega.compose.hide-send-as");
	case DisplayOption::QuoteReplies:
		return DisplaySetting<DisplayOption::QuoteReplies>(
			"telega.compose.quote-replies");
	case DisplayOption::CountCharacters:
		return DisplaySetting<DisplayOption::CountCharacters>(
			"telega.compose.count-characters");
	case DisplayOption::SelectServiceMessages:
		return DisplaySetting<DisplayOption::SelectServiceMessages>(
			"telega.messages.select-service-messages");
	case DisplayOption::HideAllChatsFolder:
		return DisplaySetting<DisplayOption::HideAllChatsFolder>(
			"telega.dialogs.hide-all-chats-folder");
	case DisplayOption::HideArchiveFolders:
		return DisplaySetting<DisplayOption::HideArchiveFolders>(
			"telega.dialogs.hide-archive-folders");
	case DisplayOption::PauseVoiceInBackground:
		return DisplaySetting<DisplayOption::PauseVoiceInBackground>(
			"telega.media.pause-voice-in-background");
	case DisplayOption::PauseRoundVideoInBackground:
		return DisplaySetting<DisplayOption::PauseRoundVideoInBackground>(
			"telega.media.pause-round-video-in-background");
	case DisplayOption::ProfileMusicCover:
		return DisplaySetting<DisplayOption::ProfileMusicCover>(
			"telega.profile.music-cover");
	case DisplayOption::UploadBoost:
		return DisplaySetting<DisplayOption::UploadBoost>(
			"telega.transfer.upload-boost");
	case DisplayOption::IgnorePeerThemes:
		return DisplaySetting<DisplayOption::IgnorePeerThemes>(
			"telega.appearance.ignore-peer-themes");
	case DisplayOption::HideTypingIndicator:
		return DisplaySetting<DisplayOption::HideTypingIndicator>(
			"telega.privacy.hide-typing-indicator");
	case DisplayOption::OnlineSenderBadge:
		return DisplaySetting<DisplayOption::OnlineSenderBadge>(
			"telega.messages.online-sender-badge");
	case DisplayOption::HideCopyPhotoAction:
		return DisplaySetting<DisplayOption::HideCopyPhotoAction>(
			"telega.messages.hide-copy-photo-action");
	case DisplayOption::HideSaveMediaAction:
		return DisplaySetting<DisplayOption::HideSaveMediaAction>(
			"telega.messages.hide-save-media-action");
	case DisplayOption::RepeatMessageAction:
		return DisplaySetting<DisplayOption::RepeatMessageAction>(
			"telega.messages.repeat-action");
	case DisplayOption::MessageDetailsAction:
		return DisplaySetting<DisplayOption::MessageDetailsAction>(
			"telega.messages.details-action");
	case DisplayOption::PauseAutomaticChatReads:
		return DisplaySetting<DisplayOption::PauseAutomaticChatReads>(
			"telega.privacy.pause-automatic-chat-reads");
	case DisplayOption::HideStoryViewReceipts:
		return DisplaySetting<DisplayOption::HideStoryViewReceipts>(
			"telega.privacy.hide-story-view-receipts");
	case DisplayOption::HideOnlineAnnouncements:
		return DisplaySetting<DisplayOption::HideOnlineAnnouncements>(
			"telega.privacy.hide-online-announcements");
	case DisplayOption::InlineCalculator:
		return DisplaySetting<DisplayOption::InlineCalculator>(
			"telega.compose.inline-calculator");
	case DisplayOption::QuickMessageActions:
		return DisplaySetting<DisplayOption::QuickMessageActions>(
			"telega.messages.quick-actions");
	case DisplayOption::PreviewPollResults:
		return DisplaySetting<DisplayOption::PreviewPollResults>(
			"telega.messages.preview-poll-results");
	case DisplayOption::SystemEmoji:
		return DisplaySetting<DisplayOption::SystemEmoji>(
			"telega.appearance.system-emoji");
	case DisplayOption::KeepUnreadWhenSending:
		return DisplaySetting<DisplayOption::KeepUnreadWhenSending>(
			"telega.privacy.keep-unread-when-sending");
	case DisplayOption::FilterVisualNoise:
		return DisplaySetting<DisplayOption::FilterVisualNoise>(
			"telega.appearance.filter-visual-noise");
	case DisplayOption::UniformAvatarRadius:
		return DisplaySetting<DisplayOption::UniformAvatarRadius>(
			"telega.appearance.uniform-avatar-radius");
	case DisplayOption::VisibleGroupAuthors:
		return DisplaySetting<DisplayOption::VisibleGroupAuthors>(
			"telega.privacy.visible-group-authors");
	case DisplayOption::SetOfflineAfterSending:
		return DisplaySetting<DisplayOption::SetOfflineAfterSending>(
			"telega.privacy.offline-after-sending");
	case DisplayOption::SendVideoAsRound:
		return DisplaySetting<DisplayOption::SendVideoAsRound>(
			"telega.messages.send-video-as-round");
	case DisplayOption::LocalPremium:
		return DisplaySetting<DisplayOption::LocalPremium>(
			"telega.appearance.local-premium");
	case DisplayOption::HideSponsoredMessages:
		return DisplaySetting<DisplayOption::HideSponsoredMessages>(
			"telega.appearance.hide-sponsored-messages");
	}
	Unexpected("Telega display option.");
}

bool ValidVideoSeekStep(int seconds) {
	return (seconds == 5 || seconds == 10 || seconds == 15 || seconds == 30);
}

rpl::variable<bool> &GoogleTranslationEnabled() {
	static auto result = rpl::variable<bool>(
		App().settings().readPref<bool>(kGoogleTranslation, false));
	return result;
}

rpl::variable<bool> &StoriesHidden() {
	static auto result = rpl::variable<bool>(
		App().settings().readPref<bool>(kHideStories, false));
	return result;
}

rpl::variable<bool> &WindowProtected() {
	static auto result = rpl::variable<bool>(
		App().settings().readPref<bool>(kProtectWindow, false));
	return result;
}

rpl::variable<bool> &MentionCommaEnabled() {
	static auto result = rpl::variable<bool>(
		App().settings().readPref<bool>(kCommaAfterMention, false));
	return result;
}

rpl::variable<bool> &CopyToastHidden() {
	static auto result = rpl::variable<bool>(
		App().settings().readPref<bool>(kHideCopyToast, false));
	return result;
}

rpl::variable<bool> &BubbleTailsHidden() {
	static auto result = rpl::variable<bool>(
		App().settings().readPref<bool>(kHideBubbleTails, false));
	return result;
}

rpl::variable<bool> &FastShareHidden() {
	static auto result = rpl::variable<bool>(
		App().settings().readPref<bool>(kHideFastShare, false));
	return result;
}

rpl::variable<bool> &ReplyPreviewsPlain() {
	static auto result = rpl::variable<bool>(
		App().settings().readPref<bool>(kPlainReplyPreviews, false));
	return result;
}

rpl::variable<bool> &BackgroundVideoPaused() {
	static auto result = rpl::variable<bool>(
		App().settings().readPref<bool>(kPauseVideoInBackground, false));
	return result;
}

rpl::variable<bool> &OriginalVideoPreferred() {
	static auto result = rpl::variable<bool>(
		App().settings().readPref<bool>(kPreferOriginalVideo, false));
	return result;
}

rpl::variable<bool> &PhotoHdDefault() {
	static auto result = rpl::variable<bool>(
		App().settings().readPref<bool>(kDefaultPhotoHd, false));
	return result;
}

void Set(bool enabled, const char *key, rpl::variable<bool> &variable) {
	if (variable.current() != enabled) {
		App().settings().writePref<bool>(key, enabled);
		App().saveSettingsDelayed();
		variable = enabled;
	}
}

} // namespace

bool DisplayEnabled(DisplayOption option) {
	return DisplaySetting(option).second->current();
}

rpl::producer<bool> DisplayValue(DisplayOption option) {
	return DisplaySetting(option).second->value();
}

void SetDisplayEnabled(DisplayOption option, bool enabled) {
	const auto [key, value] = DisplaySetting(option);
	Set(enabled, key, *value);
}

rpl::producer<bool> GhostModeValue() {
	auto values = std::vector<rpl::producer<bool>>();
	values.reserve(kGhostOptions.size());
	for (const auto option : kGhostOptions) {
		values.push_back(DisplayValue(option));
	}
	return rpl::combine(std::move(values)) | rpl::map([](const auto &values) {
		return std::find(values.begin(), values.end(), true) != values.end();
	}) | rpl::distinct_until_changed();
}

void SetGhostModeEnabled(bool enabled) {
	const auto current = CurrentGhostModeSelection();
	if (enabled == (current != 0)) {
		return;
	}
	constexpr auto all = (1 << kGhostOptions.size()) - 1;
	auto &settings = App().settings();
	if (!enabled) {
		settings.writePref<int>(kGhostModeSelection, current);
		App().saveSettingsDelayed();
	}
	const auto selection = enabled
		? settings.readPref<int>(kGhostModeSelection, all)
		: 0;
	for (auto i = 0; i != int(kGhostOptions.size()); ++i) {
		SetDisplayEnabled(kGhostOptions[i], (selection & (1 << i)) != 0);
	}
}

void ResetGhostModeSelection() {
	App().settings().writePref<int>(kGhostModeSelection,
		(1 << kGhostOptions.size()) - 1);
	App().saveSettingsDelayed();
}

QString GifSearchBot() {
	return QString::fromUtf8(App().settings().readPref<QByteArray>(kGifSearchBot));
}

bool SetGifSearchBot(QString username) {
	static const auto pattern = QRegularExpression(u"\\A[A-Za-z][A-Za-z0-9_]{0,31}\\z"_q);
	username = username.trimmed();
	if (username.startsWith(u'@')) {
		username.remove(0, 1);
	}
	if (!username.isEmpty() && !pattern.match(username).hasMatch()) {
		return false;
	}
	App().settings().writePref<QByteArray>(kGifSearchBot, username.toLower().toUtf8());
	App().saveSettingsDelayed();
	return true;
}

ChannelBottomAction BottomAction() {
	return ChannelAction().current();
}

rpl::producer<ChannelBottomAction> BottomActionValue() {
	return ChannelAction().value();
}

void SetBottomAction(ChannelBottomAction action) {
	App().settings().writePref<int>(kBottomAction, int(action));
	App().saveSettingsDelayed();
	ChannelAction() = action;
}

StickerTimestamp StickerTime() {
	return StickerTimeSetting();
}

void SetStickerTime(StickerTimestamp mode) {
	StickerTimeSetting() = mode;
	App().settings().writePref<int>(kStickerTime, int(mode));
	App().saveSettingsDelayed();
}

int StickerScale() {
	return StickerScaleSetting();
}

void SetStickerScale(int percent) {
	StickerScaleSetting() = std::clamp(percent, 60, 140);
	App().settings().writePref<int>(kStickerScale, StickerScaleSetting());
	App().saveSettingsDelayed();
}

const QRegularExpression &TelegaVisualNoise() {
	static const auto pattern = QRegularExpression(
		u"[\\x{0300}-\\x{036F}]{4,}|[\\x{202A}-\\x{202E}]"_q);
	return pattern;
}

QString FilterDisplayName(const QString &name) {
	if (!DisplayEnabled(DisplayOption::FilterVisualNoise)
		|| !TelegaVisualNoise().match(name).hasMatch()) {
		return name;
	}
	auto result = name;
	return result.remove(TelegaVisualNoise());
}

bool SkipSendReadReceipt() {
	return DisplayEnabled(DisplayOption::PauseAutomaticChatReads)
		&& DisplayEnabled(DisplayOption::KeepUnreadWhenSending);
}

QStringList DefaultNavigation() {
	return { u"profile"_q, u"divider"_q, u"group"_q, u"channel"_q,
		u"contacts"_q, u"calls"_q, u"saved"_q, u"wallet"_q };
}

QStringList NavigationItems() {
	return DefaultNavigation() + QStringList{ u"ai"_q, u"feed"_q };
}

QStringList Navigation() {
	const auto bytes = App().settings().readPref<QByteArray>(kNavigation);
	if (bytes.isEmpty()) {
		return DefaultNavigation();
	}
	const auto available = NavigationItems();
	const auto legacy = !bytes.startsWith("v2:");
	auto result = QStringList();
	if (legacy) {
		result = { u"profile"_q, u"divider"_q };
	}
	for (const auto &item : QString::fromUtf8(
			legacy ? bytes : bytes.mid(3)).split(u',')) {
		if (available.contains(item) && !result.contains(item)) {
			result.push_back(item);
		}
	}
	if (legacy && !result.contains(u"wallet"_q)) {
		result.push_back(u"wallet"_q);
	}
	return result;
}

void SetNavigation(const QStringList &items) {
	const auto bytes = QByteArray("v2:") + items.join(u',').toUtf8();
	App().settings().writePref<QByteArray>(kNavigation, bytes);
	App().saveSettingsDelayed();
}

QStringList TelegramNavigationItems() {
	return NavigationItems() + QStringList{
		u"night"_q, u"ghost"_q, u"streamer"_q
	};
}

QStringList TelegramNavigation() {
	const auto bytes = App().settings().readPref<QByteArray>(kTelegramNavigation);
	const auto legacy = bytes.startsWith(':');
	if (!legacy && !bytes.startsWith("v2:")) {
		return Navigation() + QStringList{ u"night"_q, u"ghost"_q, u"streamer"_q };
	}
	const auto available = TelegramNavigationItems();
	auto result = QString::fromUtf8(bytes.mid(legacy ? 1 : 3)).split(
		u',',
		Qt::SkipEmptyParts);
	if (legacy && !result.contains(u"streamer"_q)) {
		result.push_back(u"streamer"_q);
	}
	result.removeIf([&](const QString &item) { return !available.contains(item); });
	result.removeDuplicates();
	return result;
}

void SetTelegramNavigation(const QStringList &items) {
	App().settings().writePref<QByteArray>(kTelegramNavigation,
		QByteArray("v2:") + items.join(u',').toUtf8());
	App().saveSettingsDelayed();
}

void ResetTelegramNavigation() {
	App().settings().writePref<QByteArray>(kTelegramNavigation, QByteArray());
	App().saveSettingsDelayed();
}

int AvatarCornerPercent() {
	return std::clamp(App().settings().readPref<int>(
		"telega.appearance.avatar-corner-percent", 50), 0, 50);
}

void SetAvatarCornerPercent(int percent) {
	App().settings().writePref<int>("telega.appearance.avatar-corner-percent",
		std::clamp(percent, 0, 50));
	App().saveSettingsDelayed();
}

void InitAvatarAppearance() {
	Ui::InitUserpicRounding(AvatarCornerPercent() / 100.,
		DisplayEnabled(DisplayOption::UniformAvatarRadius),
		DisplayEnabled(DisplayOption::RoundedContactAvatars));
}

InterfaceStyle PreferredInterfaceStyle() {
	const auto saved = App().settings().readPref<int>(kInterfaceStyle, 0);
	switch (saved) {
	case int(InterfaceStyle::Windows): return InterfaceStyle::Windows;
	case int(InterfaceStyle::Material3): return InterfaceStyle::Material3;
	case int(InterfaceStyle::Windows11): return InterfaceStyle::Windows11;
	}
	return InterfaceStyle::MacOS;
}

void SetPreferredInterfaceStyle(InterfaceStyle style) {
	App().settings().writePref<int>(kInterfaceStyle, int(style));
	App().saveSettingsDelayed();
}

namespace {

rpl::event_stream<EffectSettings> &EffectChanges() {
	static auto changes = rpl::event_stream<EffectSettings>();
	return changes;
}

} // namespace

EffectSettings ReadEffectSettings() {
	auto &settings = App().settings();
	const auto date = QDate::currentDate();
	const auto holidays = (date.month() == 12 && date.day() >= 24)
		|| (date.month() == 1 && date.day() == 1);
	const auto fallback = holidays && style::MaterialDesign().expressive
		? FallingEffect::Snow
		: FallingEffect::None;
	return {
		.effect = FallingEffect(std::clamp(settings.readPref<int>(
			"telega.material.effect", int(fallback)), 0, 4)),
		.density = std::clamp(settings.readPref<int>(
			"telega.material.effect-density", 100), 25, 200),
		.opacity = std::clamp(settings.readPref<int>(
			"telega.material.effect-opacity", 100), 0, 100),
		.speed = std::clamp(settings.readPref<int>(
			"telega.material.effect-speed", 100), 25, 200),
	};
}

rpl::producer<EffectSettings> EffectSettingsValue() {
	return EffectChanges().events_starting_with_copy(ReadEffectSettings());
}

void SetEffectSettings(EffectSettings settings) {
	auto &prefs = App().settings();
	prefs.writePref<int>("telega.material.effect", int(settings.effect));
	prefs.writePref<int>("telega.material.effect-density", settings.density);
	prefs.writePref<int>("telega.material.effect-opacity", settings.opacity);
	prefs.writePref<int>("telega.material.effect-speed", settings.speed);
	App().saveSettingsDelayed();
	EffectChanges().fire_copy(settings);
}

bool PreferredMaterialOption(MaterialOption option) {
	return App().settings().readPref<bool>(
		kMaterialKeys[int(option)],
		option != MaterialOption::MutedSwitches);
}

void SetPreferredMaterialOption(MaterialOption option, bool enabled) {
	App().settings().writePref<bool>(kMaterialKeys[int(option)], bool(enabled));
	App().saveSettingsDelayed();
}

void InitInterfaceStyle() {
	InterfaceStyleAtStartup = PreferredInterfaceStyle();
	auto &settings = App().settings();
	if (Platform::IsWindows() && settings.readPref<int>(kLegacyThemeStyle, -1) < 0) {
		settings.writePref<int>(kLegacyThemeStyle, int(InterfaceStyleAtStartup));
	}
	using E = MaterialOption;
	const auto read = PreferredMaterialOption;
	style::SetMaterialDesign({
		.enabled = UseMaterial3Style(),
		.grouped = read(E::Grouped),
		.roundedSelection = read(E::RoundedSelection),
		.floatingField = read(E::FloatingField),
		.roundedMenu = read(E::RoundedMenu),
		.expressive = read(E::Expressive),
		.switches = read(E::Switches),
		.mutedSwitches = read(E::MutedSwitches),
		.sliders = read(E::Sliders),
		.windows11 = UseWindows11Style(),
	});
}

InterfaceStyle ActiveInterfaceStyle() {
	return InterfaceStyleAtStartup;
}

std::string StyleThemePreference(std::string_view key) {
	const auto active = int(InterfaceStyleAtStartup);
	auto result = std::string(key);
	if (Platform::IsWindows()
		&& App().settings().readPref<int>(kLegacyThemeStyle, active) != active) {
		result += '.';
		result += std::to_string(active);
	}
	return result;
}

bool UseMacOSStyle() {
	return Platform::IsWindows()
		&& InterfaceStyleAtStartup == InterfaceStyle::MacOS;
}

bool UseTelegramStyle() {
	return InterfaceStyleAtStartup == InterfaceStyle::Windows;
}

bool UseMaterial3Style() {
	return Platform::IsWindows()
		&& InterfaceStyleAtStartup == InterfaceStyle::Material3;
}

bool UseWindows11Style() {
	return Platform::IsWindows()
		&& InterfaceStyleAtStartup == InterfaceStyle::Windows11;
}

AppIconAppearance ApplicationIconAppearance() {
	auto &settings = App().settings();
	return {
		.style = AppIconStyle(std::clamp(
			settings.readPref<int>(kAppIcon, 0), 0, int(AppIconStyle::Blue))),
		.roundedSquare = settings.readPref<bool>(kAppIconSquare, false),
	};
}

AppIconAppearance ActiveApplicationIconAppearance() {
	return AppIconAtStartup();
}

void SetApplicationIconAppearance(AppIconAppearance appearance) {
	auto &settings = App().settings();
	settings.writePref<int>(kAppIcon, int(appearance.style));
	settings.writePref<bool>(kAppIconSquare, appearance.roundedSquare);
	App().saveSettings();
}

void InitApplicationIconAppearance() {
	AppIconAtStartup() = ApplicationIconAppearance();
}

DownloadMode TransferDownloadMode() {
	return DownloadMode(std::clamp(App().settings().readPref<int>(kDownloadMode, 0), 0, 2));
}

void SetTransferDownloadMode(DownloadMode mode) {
	App().settings().writePref<int>(kDownloadMode, int(mode));
	App().saveSettingsDelayed();
}

QString FormatTime(const QTime &time) {
	const auto locale = QLocale();
	if (!DisplayEnabled(DisplayOption::TimeWithSeconds)) {
		return locale.toString(time, QLocale::ShortFormat);
	}
	auto format = locale.timeFormat(QLocale::ShortFormat);
	if (!format.contains(u's')) {
		const auto minute = format.lastIndexOf(u'm');
		if (minute >= 0) {
			format.insert(minute + 1, u":ss"_q);
		}
	}
	return locale.toString(time, format);
}

bool IsWideChannelPost(not_null<const HistoryItem*> item) {
	return item->isPost()
		&& item->history()->peer->isBroadcast()
		&& DisplayEnabled(DisplayOption::WideChannelPosts);
}

bool UseGoogleTranslation() {
	return GoogleTranslationEnabled().current();
}

rpl::producer<bool> UseGoogleTranslationValue() {
	return GoogleTranslationEnabled().value();
}

void SetUseGoogleTranslation(bool enabled) {
	Set(enabled, kGoogleTranslation, GoogleTranslationEnabled());
}

bool HideStories() {
	return StoriesHidden().current();
}

rpl::producer<bool> HideStoriesValue() {
	return StoriesHidden().value();
}

void SetHideStories(bool enabled) {
	Set(enabled, kHideStories, StoriesHidden());
}

bool CommaAfterMention() {
	return MentionCommaEnabled().current();
}

rpl::producer<bool> CommaAfterMentionValue() {
	return MentionCommaEnabled().value();
}

void SetCommaAfterMention(bool enabled) {
	Set(enabled, kCommaAfterMention, MentionCommaEnabled());
}

bool HideCopyToast() {
	return CopyToastHidden().current();
}

rpl::producer<bool> HideCopyToastValue() {
	return CopyToastHidden().value();
}

void SetHideCopyToast(bool enabled) {
	Set(enabled, kHideCopyToast, CopyToastHidden());
}

bool HideBubbleTails() {
	return BubbleTailsHidden().current();
}

rpl::producer<bool> HideBubbleTailsValue() {
	return BubbleTailsHidden().value();
}

void SetHideBubbleTails(bool enabled) {
	Set(enabled, kHideBubbleTails, BubbleTailsHidden());
}

bool HideFastShare() {
	return FastShareHidden().current();
}

rpl::producer<bool> HideFastShareValue() {
	return FastShareHidden().value();
}

void SetHideFastShare(bool enabled) {
	Set(enabled, kHideFastShare, FastShareHidden());
}

bool PlainReplyPreviews() {
	return ReplyPreviewsPlain().current();
}

rpl::producer<bool> PlainReplyPreviewsValue() {
	return ReplyPreviewsPlain().value();
}

void SetPlainReplyPreviews(bool enabled) {
	Set(enabled, kPlainReplyPreviews, ReplyPreviewsPlain());
}

bool PauseVideoInBackground() {
	return BackgroundVideoPaused().current();
}

rpl::producer<bool> PauseVideoInBackgroundValue() {
	return BackgroundVideoPaused().value();
}

void SetPauseVideoInBackground(bool enabled) {
	Set(enabled, kPauseVideoInBackground, BackgroundVideoPaused());
}

bool PreferOriginalVideo() {
	return OriginalVideoPreferred().current();
}

rpl::producer<bool> PreferOriginalVideoValue() {
	return OriginalVideoPreferred().value();
}

void SetPreferOriginalVideo(bool enabled) {
	Set(enabled, kPreferOriginalVideo, OriginalVideoPreferred());
}

bool DefaultPhotoHd() {
	return PhotoHdDefault().current();
}

rpl::producer<bool> DefaultPhotoHdValue() {
	return PhotoHdDefault().value();
}

void SetDefaultPhotoHd(bool enabled) {
	Set(enabled, kDefaultPhotoHd, PhotoHdDefault());
}

int VideoSeekStep() {
	const auto stored = App().settings().readPref<int>(kVideoSeekStep, 5);
	return ValidVideoSeekStep(stored) ? stored : 5;
}

void SetVideoSeekStep(int seconds) {
	if (ValidVideoSeekStep(seconds) && seconds != VideoSeekStep()) {
		App().settings().writePref<int>(kVideoSeekStep, seconds);
		App().saveSettingsDelayed();
	}
}

bool StreamerModeEnabled() {
	return Platform::IsWindows() && WindowProtected().current();
}

rpl::producer<bool> ProtectMainWindowValue() {
	return WindowProtected().value();
}

void SetProtectMainWindow(bool enabled) {
	Set(enabled, kProtectWindow, WindowProtected());
}

} // namespace Core::Telega
