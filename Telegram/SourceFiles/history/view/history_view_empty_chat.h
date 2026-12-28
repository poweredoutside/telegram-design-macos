#pragma once

namespace Ui {
class RpWidget;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace HistoryView {

[[nodiscard]] std::unique_ptr<Ui::RpWidget> CreateEmptyChat(
	not_null<Ui::RpWidget*> parent,
	not_null<Window::SessionController*> controller);

} // namespace HistoryView
