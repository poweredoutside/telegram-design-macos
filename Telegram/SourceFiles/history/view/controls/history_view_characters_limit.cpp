/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "history/view/controls/history_view_characters_limit.h"

#include "ui/rect.h"
#include "ui/style/style_material.h"

#include "styles/style_chat_helpers.h"

namespace {

constexpr auto kMinus = QChar(0x2212);
constexpr auto kLimit = int(999);
constexpr auto kCountWidth = 46;
constexpr auto kCountHeight = 34;

[[nodiscard]] int CountDigits(int n) {
	return n == 0 ? 1 : static_cast<int>(std::log10(std::abs(n))) + 1;
}

} // namespace

namespace HistoryView::Controls {

CharactersLimitLabel::CharactersLimitLabel(
	not_null<Ui::RpWidget*> parent,
	not_null<Ui::RpWidget*> widgetToAlign,
	style::align align,
	QMargins margins)
: Ui::FlatLabel(parent, st::historyCharsLimitationLabel)
, _widgetToAlign(widgetToAlign)
, _position((align == style::al_top)
	? Fn<void(int, const QRect &)>([=](int height, const QRect &g) {
		const auto w = textMaxWidth();
		move(
			g.x() + (g.width() - w) / 2 + margins.left(),
			rect::bottom(g) + margins.top());
	})
	: Fn<void(int, const QRect &)>([=](int height, const QRect &g) {
		const auto material = style::MaterialDesign().enabled;
		const auto w = material ? width() : textMaxWidth();
		const auto offset = widgetToAlign->parentWidget() == parent.get()
			? QPoint()
			: widgetToAlign->parentWidget()->pos();
		move(
			offset.x() + g.x() + (g.width() - w) / 2 + margins.left(),
			offset.y() + g.y() - height - margins.bottom()
				- (material ? style::ConvertScale(6) : 0));
	})) {
	Expects((align == style::al_top) || align == style::al_bottom);
	setAttribute(Qt::WA_TransparentForMouseEvents);
	rpl::combine(
		Ui::RpWidget::heightValue(),
		widgetToAlign->geometryValue()
	) | rpl::on_next(_position, lifetime());
}

void CharactersLimitLabel::paintEvent(QPaintEvent *e) {
	if (style::MaterialDesign().enabled && _lastValue < 0) {
		auto p = QPainter(this);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(QPen(style::MaterialTone(st::windowBg->c, st::windowFg->c, .15)));
		p.setBrush(style::MaterialTone(st::windowBg->c, st::windowFg->c, .08));
		const auto area = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
		p.drawRoundedRect(area, area.height() / 2., area.height() / 2.);
		p.setFont(st::normalFont->f);
		p.setPen(st::windowSubTextFg->c);
		p.drawText(rect(), Qt::AlignCenter, QString::number(-_lastValue));
		return;
	}
	Ui::FlatLabel::paintEvent(e);
}

void CharactersLimitLabel::setLeft(int value) {
	const auto orderChanged = ((value > 0) != (_lastValue > 0))
		|| (CountDigits(value) != CountDigits(_lastValue));
	_lastValue = value;

	if (value > 0) {
		setTextColorOverride(st::historyCharsLimitationLabel.textFg->c);
		Ui::FlatLabel::setText(kMinus
			+ QString::number(std::min(value, kLimit)));
	} else {
		setTextColorOverride(st::windowSubTextFg->c);
		Ui::FlatLabel::setText(QString::number(-value));
	}

	if (style::MaterialDesign().enabled && value < 0) {
		const auto padding = style::ConvertScale(16);
		resize(
			std::max(style::ConvertScale(kCountWidth),
				st::normalFont->width(QString::number(-value)) + padding),
			style::ConvertScale(kCountHeight));
	}
	if (orderChanged || style::MaterialDesign().enabled) {
		updatePosition();
	}
}

void CharactersLimitLabel::updatePosition() {
	_position(height(), _widgetToAlign->geometry());
}

} // namespace HistoryView::Controls
