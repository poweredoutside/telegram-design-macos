#pragma once

#include "ui/effects/liquid_glass.h"
#include <rpl/producer.h>

namespace Ui {
class PopupMenu;
} // namespace Ui

namespace Window::Theme {

[[nodiscard]] Ui::LiquidGlassStyle GlassStyle();
void SetGlassStyle(Ui::LiquidGlassStyle style);
[[nodiscard]] rpl::producer<Ui::LiquidGlassStyle> GlassStyleValue();
void SetupGlassPopupMenu(
	not_null<Ui::PopupMenu*> menu,
	QColor tint,
	Ui::LiquidGlassStyle glass = GlassStyle());

[[nodiscard]] bool GlassDialogsEnabled();
void SetGlassDialogsEnabled(bool enabled);
[[nodiscard]] rpl::producer<bool> GlassDialogsEnabledValue();
void InitGlassDialogs();

} // namespace Window::Theme
