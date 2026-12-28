#pragma once

namespace Core::Telega {

enum class FallingEffect {
	None,
	Snow,
	Sakura,
	Leaves,
	Hearts,
};

struct EffectSettings {
	FallingEffect effect = FallingEffect::None;
	int density = 100;
	int opacity = 100;
	int speed = 100;
};

[[nodiscard]] EffectSettings ReadEffectSettings();
[[nodiscard]] rpl::producer<EffectSettings> EffectSettingsValue();
void SetEffectSettings(EffectSettings settings);

enum class MaterialOption {
	GoogleSans,
	Grouped,
	RoundedSelection,
	FloatingField,
	RoundedMenu,
	Expressive,
	Switches,
	MutedSwitches,
	Sliders,
};

[[nodiscard]] bool PreferredMaterialOption(MaterialOption option);
void SetPreferredMaterialOption(MaterialOption option, bool enabled);

} // namespace Core::Telega
