/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "settings/settings_power_saving.h"

#include "base/battery_saving.h"
#include "boxes/peers/edit_peer_permissions_box.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "core/core_telega_preferences.h"
#include "lang/lang_keys.h"
#include "settings/settings_common.h"
#include "settings/settings_scroll.h"
#include "ui/layers/generic_box.h"
#include "ui/widgets/buttons.h"
#include "ui/power_saving.h"
#include "ui/style/style_core_scale.h"
#include "ui/style/style_material.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/vertical_list.h"

#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

namespace Settings {
namespace {

constexpr auto kForceDisableTooltipDuration = 3 * crl::time(1000);

} // namespace

void PowerSavingBox(
		not_null<Ui::GenericBox*> box,
		PowerSaving::Flags highlightFlags) {
	box->setStyle(st::layerBox);
	box->setTitle(tr::lng_settings_power_title());
	box->setInitScrollCallback([=] { EnableSmoothScrolling(box.get()); });
	const auto material = Core::Telega::UseMaterial3Style()
		&& style::MaterialDesign().grouped;
	box->setWidth(material ? style::ConvertScale(364) : st::boxWideWidth);

	const auto container = box->verticalLayout();
	const auto ignore = Core::App().settings().ignoreBatterySaving();
	const auto batterySaving = Core::App().batterySaving().enabled();

	// Force top shadow visibility.
	box->setPinnedToTopContent(
		object_ptr<Ui::FixedHeightWidget>(box, st::lineWidth));

	const auto subtitle = material
		? AddGroupedSettingsHeader(container, tr::lng_settings_power_subtitle()).get()
		: Ui::AddSubsectionTitle(container, tr::lng_settings_power_subtitle(),
			st::powerSavingSubtitlePadding).get();

	struct State {
		rpl::variable<QString> forceDisabledMessage;
	};
	const auto state = container->lifetime().make_state<State>();
	state->forceDisabledMessage = (batterySaving.value_or(false) && !ignore)
		? tr::lng_settings_power_turn_off(tr::now)
		: QString();

	auto [checkboxes, getResult, changes, highlightWidget] = CreateEditPowerSaving(
		box,
		PowerSaving::kAll & ~PowerSaving::Current(),
		state->forceDisabledMessage.value(),
		highlightFlags);

	const auto controlsRaw = checkboxes.data();
	const auto highlightWidgetRaw = highlightWidget.data();
	const auto inset = material ? style::ConvertScale(10) : 0;
	box->addRow(std::move(checkboxes), style::margins(inset, 0, inset, 0));
	if (material) {
		FinishGroupedSettingsRows(
			static_cast<Ui::VerticalLayout*>(controlsRaw), &st::boxBg);
	}

	auto automatic = (Ui::SettingsButton*)nullptr;
	if (batterySaving.has_value()) {
		auto rows = container.get();
		if (material) {
			rows = container->add(object_ptr<Ui::VerticalLayout>(container),
				style::margins(inset, style::ConvertScale(18), inset, 0),
				style::al_justify);
		} else {
			Ui::AddSkip(container);
			Ui::AddDivider(container);
			Ui::AddSkip(container);
		}
		automatic = rows->add(object_ptr<Ui::SettingsButton>(
			rows,
			tr::lng_settings_power_auto(),
			material ? st::macSettingsPageButtonNoIcon : st::powerSavingButtonNoIcon
		))->toggleOn(rpl::single(!ignore));
		if (material) {
			FinishGroupedSettingsRows(rows, &st::boxBg);
			AddGroupedSettingsFooter(container, tr::lng_settings_power_auto_about());
		} else {
			Ui::AddSkip(container);
			Ui::AddDividerText(container, tr::lng_settings_power_auto_about());
		}

		state->forceDisabledMessage = rpl::combine(
			automatic->toggledValue(),
			Core::App().batterySaving().value()
		) | rpl::map([=](bool dontIgnore, bool saving) {
			return (saving && dontIgnore)
				? tr::lng_settings_power_turn_off()
				: rpl::single(QString());
		}) | rpl::flatten_latest();

		const auto show = box->uiShow();
		const auto disabler = Ui::CreateChild<Ui::AbstractButton>(
			container.get());
		disabler->setClickedCallback([=] {
			show->showToast(
				tr::lng_settings_power_turn_off(tr::now),
				kForceDisableTooltipDuration);
		});
		disabler->paintRequest() | rpl::on_next([=](QRect clip) {
			auto color = st::boxBg->c;
			color.setAlpha(96);
			QPainter(disabler).fillRect(clip, color);
		}, disabler->lifetime());
		rpl::combine(
			subtitle->geometryValue(),
			controlsRaw->geometryValue()
		) | rpl::on_next([=](QRect subtitle, QRect controls) {
			disabler->setGeometry(subtitle.united(controls));
		}, disabler->lifetime());
		disabler->showOn(state->forceDisabledMessage.value(
		) | rpl::map([=](const QString &value) {
			return !value.isEmpty();
		}));
	}

	box->addButton(tr::lng_settings_save(), [=, collect = getResult] {
		const auto ignore = automatic
			? !automatic->toggled()
			: Core::App().settings().ignoreBatterySaving();
		const auto batterySaving = Core::App().batterySaving().enabled();
		if (ignore || !batterySaving.value_or(false)) {
			Set(PowerSaving::kAll & ~collect());
		}
		Core::App().settings().setIgnoreBatterySavingValue(ignore);
		Core::App().saveSettingsDelayed();
		box->closeBox();
	});
	box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });

	if (highlightWidgetRaw) {
		box->showFinishes(
		) | rpl::take(1) | rpl::on_next([=] {
			HighlightWidget(highlightWidgetRaw);
		}, box->lifetime());
	}
}

EditFlagsDescriptor<PowerSaving::Flags> PowerSavingLabels() {
	using namespace PowerSaving;
	using Label = EditFlagsLabel<Flags>;

	auto stickers = std::vector<Label>{
		{
			kStickersPanel,
			tr::lng_settings_power_stickers_panel(tr::now),
			&st::menuIconStickers,
		},
		{ kStickersChat, tr::lng_settings_power_stickers_chat(tr::now) },
	};
	auto emoji = std::vector<Label>{
		{
			kEmojiPanel,
			tr::lng_settings_power_emoji_panel(tr::now),
			&st::menuIconEmoji,
		},
		{ kEmojiReactions, tr::lng_settings_power_emoji_reactions(tr::now) },
		{ kEmojiChat, tr::lng_settings_power_emoji_chat(tr::now) },
		{ kEmojiStatus, tr::lng_settings_power_emoji_status(tr::now) },
	};
	auto chat = std::vector<Label>{
		{
			kChatBackground,
			tr::lng_settings_power_chat_background(tr::now),
			&st::menuIconChatBubble,
		},
		{ kChatSpoiler, tr::lng_settings_power_chat_spoiler(tr::now) },
		{ kChatEffects, tr::lng_settings_power_chat_effects(tr::now) },
	};
	auto calls = std::vector<Label>{
		{
			kCalls,
			tr::lng_settings_power_calls(tr::now),
			&st::menuIconPhone,
		},
	};
	auto animations = std::vector<Label>{
		{
			kAnimations,
			tr::lng_settings_power_ui(tr::now),
			&st::menuIconStartStream,
		},
	};
	static const auto materialButton = [] {
		auto result = st::powerSavingButton;
		result.textBg = st::transparent;
		result.padding = style::margins(style::ConvertScale(47),
			style::ConvertScale(9), style::ConvertScale(12), style::ConvertScale(9));
		result.iconLeft = style::ConvertScale(12);
		result.toggleSkip = style::ConvertScale(12);
		return result;
	}();
	return { .labels = {
		{ tr::lng_settings_power_stickers(), std::move(stickers) },
		{ tr::lng_settings_power_emoji(), std::move(emoji) },
		{ tr::lng_settings_power_chat(), std::move(chat) },
		{ std::nullopt, std::move(calls) },
		{ std::nullopt, std::move(animations) },
	},
		.st = (Core::Telega::UseMaterial3Style() && style::MaterialDesign().grouped)
			? &materialButton
			: &st::powerSavingButton,
		.roundNestedCheckboxes = true,
	};
}

} // namespace Settings
