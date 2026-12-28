#include "history/view/history_view_empty_chat.h"

#include "base/timer.h"
#include "boxes/contacts_box.h"
#include "calls/calls_box_controller.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "dialogs/dialogs_common.h"
#include "dialogs/dialogs_main_list.h"
#include "lang/lang_instance.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "telega_version.h"
#include "ui/style/style_material.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/popup_menu.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"
#include "styles/style_menu_icons.h"

namespace HistoryView {
namespace {

int Scale(int value) {
	return style::ConvertScale(value);
}

QString Text(const QString &russian, const QString &english) {
	return Lang::GetInstance().id().startsWith(u"ru"_q) ? russian : english;
}

QFont Font(int size, bool bold = false) {
	auto result = bold ? st::semiboldFont->f : st::normalFont->f;
	result.setPixelSize(Scale(size));
	return result;
}

class Card final : public Ui::AbstractButton {
public:
	Card(
		not_null<Ui::RpWidget*> parent,
		const style::icon *icon,
		QString title,
		QString subtitle = QString());

	void setCount(int count);

	QString accessibilityName() override {
		return _title + u" "_q + _subtitle;
	}

protected:
	void paintEvent(QPaintEvent *e) override;
	void onStateChanged(State was, StateChangeSource source) override {
		update();
	}

private:
	const style::icon *_icon;
	QString _title;
	QString _subtitle;
	bool _counter = false;
};

Card::Card(
		not_null<Ui::RpWidget*> parent,
		const style::icon *icon,
		QString title,
		QString subtitle)
: Ui::AbstractButton(parent)
, _icon(icon)
, _title(std::move(title))
, _subtitle(std::move(subtitle)) {
	setPointerCursor(true);
}

void Card::setCount(int count) {
	_counter = true;
	_title = QString::number(count);
	update();
}

void Card::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(Qt::NoPen);
	const auto bg = st::windowBg->c;
	const auto accent = st::windowActiveTextFg->c;
	const auto hover = !_counter && isOver();
	const auto tint = style::MaterialTone(bg, accent, hover ? .22 : .13);
	p.setBrush(!_icon || hover
		? tint
		: style::MaterialTone(bg, st::windowFg->c, .08));
	const auto radius = _icon ? Scale(20) : height() / 2;
	p.drawRoundedRect(rect(), radius, radius);
	if (!_icon) {
		p.setPen(accent);
		p.setFont(Font(16, true));
		p.drawText(rect(), Qt::AlignCenter, _title);
		return;
	}
	const auto inset = Scale(width() < Scale(220) ? 10 : 20);
	const auto side = std::min(Scale(46), height() - Scale(8));
	const auto icon = QRect(inset, (height() - side) / 2, side, side);
	p.setBrush(tint);
	p.drawRoundedRect(icon, Scale(14), Scale(14));
	_icon->paintInCenter(p, icon, accent);
	const auto left = icon.right() + Scale(16);
	const auto available = width() - left - inset;
	const auto titleHeight = Scale(_counter ? 38 : 23);
	const auto subtitleHeight = Scale(22);
	const auto top = (height() - titleHeight - subtitleHeight) / 2;
	const auto draw = [&](int y, int h, const QString &text) {
		p.drawText(QRect(left, y, available, h),
			Qt::AlignVCenter | Qt::AlignLeft,
			p.fontMetrics().elidedText(text, Qt::ElideRight, available));
	};
	p.setPen(st::windowFg->c);
	p.setFont(Font(_counter ? 30 : 17, !_counter));
	draw(top, titleHeight, _title);
	p.setPen(st::windowSubTextFg->c);
	p.setFont(Font(16));
	draw(top + titleHeight, subtitleHeight, _subtitle);
}

class EmptyChat final : public Ui::RpWidget {
public:
	EmptyChat(
		not_null<Ui::RpWidget*> parent,
		not_null<Window::SessionController*> controller);

protected:
	void paintEvent(QPaintEvent *e) override;

private:
	void layoutCards();
	void showMore();

	const not_null<Window::SessionController*> _controller;
	Card _unread;
	Card _mentions;
	Card _more;
	Card _saved;
	Card _group;
	Card _calls;
	base::unique_qptr<Ui::PopupMenu> _menu;
	base::Timer _timer;
	int _left = 0;
	int _top = 0;
	int _header = 0;
};

EmptyChat::EmptyChat(
		not_null<Ui::RpWidget*> parent,
		not_null<Window::SessionController*> controller)
: Ui::RpWidget(parent)
, _controller(controller)
, _unread(this, &st::menuIconChats, QString(),
	Text(u"Непрочитанные чаты"_q, u"Unread chats"_q))
, _mentions(this, &st::menuIconChatBubble, QString(),
	Text(u"Упоминания"_q, u"Mentions"_q))
, _more(this, nullptr, tr::lng_profile_action_short_more(tr::now))
, _saved(this, &st::menuIconSavedMessages, tr::lng_saved_messages(tr::now),
	Text(u"Сохраняйте ссылки, файлы и заметки в чате с собой."_q,
		u"Save links, files and notes in a chat with yourself."_q))
, _group(this, &st::menuIconGroups, tr::lng_create_group_title(tr::now),
	Text(u"Соберите друзей в одном чате."_q,
		u"Bring friends together in one chat."_q))
, _calls(this, &st::menuIconPhone, tr::lng_menu_calls(tr::now),
	Text(u"Найдите пропущенный звонок и перезвоните."_q,
		u"Find a missed call and call back."_q))
, _timer([=] { update(); }) {
	_unread.setPointerCursor(false);
	_mentions.setPointerCursor(false);
	_unread.setDisabled();
	_mentions.setDisabled();
	_saved.setClickedCallback([=] {
		controller->showPeerHistory(controller->session().user());
	});
	_group.setClickedCallback([=] { controller->showNewGroup(); });
	_calls.setClickedCallback([=] { ::Calls::ShowCallsBox(controller); });
	_more.setClickedCallback([=] { showMore(); });

	const auto list = controller->session().data().chatsList();
	const auto refresh = [=] {
		const auto state = list->unreadState();
		_unread.setCount(state.chats + state.marks);
		_mentions.setCount(state.mentions);
	};
	refresh();
	list->unreadStateChanges() | rpl::on_next(refresh, lifetime());
	parent->sizeValue() | rpl::on_next([=](QSize size) {
		resize(size);
		layoutCards();
	}, lifetime());
	shownValue() | rpl::on_next([=](bool shown) {
		if (shown) {
			update();
			_timer.callEach(1000);
		} else {
			_timer.cancel();
			_menu = nullptr;
		}
	}, lifetime());
}

void EmptyChat::layoutCards() {
	_left = std::max(std::min(Scale(110), width() / 10),
		(width() - Scale(950)) / 2);
	const auto full = width() - 2 * _left;
	const auto half = full / 2;
	const auto gap = Scale(1);
	const auto narrow = full < Scale(490);
	const auto compact = height() < Scale(narrow ? 750 : 650);
	const auto row = compact ? Scale(62) : Scale(80);
	const auto stats = compact ? Scale(68) : Scale(96);
	_top = compact ? Scale(12) : Scale(58);
	auto y = _top + (compact ? Scale(88) : Scale(165));
	_unread.setGeometry(_left, y, narrow ? full : half, stats);
	if (narrow) {
		y += stats + gap;
	}
	_mentions.setGeometry(narrow ? _left : _left + half + gap, y,
		narrow ? full : full - half - gap, stats);
	_header = y + stats + (compact ? Scale(8) : Scale(30));
	const auto moreWidth = std::max(Scale(76),
		QFontMetrics(Font(16, true)).horizontalAdvance(_more.accessibilityName())
			+ Scale(32));
	_more.setGeometry(_left + full - moreWidth, _header, moreWidth, Scale(46));
	y = _header + Scale(56);
	for (const auto card : { &_saved, &_group, &_calls }) {
		card->setGeometry(_left, y, full, row);
		y += row + gap;
	}
}

void EmptyChat::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	const auto now = QDateTime::currentDateTime();
	const auto compact = _top == Scale(12);
	const auto locale = QLocale(Lang::GetInstance().id());
	const auto date = locale.toString(now.date(), u"dddd, d MMMM"_q);
	p.setPen(st::windowFg->c);
	p.setFont(Font(compact ? 44 : 84));
	p.drawText(_left, _top + p.fontMetrics().ascent(),
		now.time().toString(u"H:mm"_q));
	p.setPen(st::windowSubTextFg->c);
	p.setFont(Font(compact ? 16 : 22));
	p.drawText(_left, _top + Scale(compact ? 68 : 128),
		date.left(1).toUpper() + date.mid(1));
	p.setPen(st::windowFg->c);
	p.setFont(Font(16, true));
	p.drawText(QRect(_left, _header, _more.x() - _left, _more.height()),
		Qt::AlignLeft | Qt::AlignVCenter, Text(u"Рекомендуем"_q, u"Recommended"_q));
	if (_calls.geometry().bottom() + Scale(54) < height()) {
		p.setPen(st::windowSubTextFg->c);
		p.setFont(Font(16));
		p.drawText(_left, height() - Scale(48),
			QString::fromLatin1("Telega Desktop " TELEGA_VERSION));
	}
}

void EmptyChat::showMore() {
	const auto controller = _controller;
	_menu = base::make_unique_q<Ui::PopupMenu>(&_more);
	_menu->addAction(tr::lng_menu_contacts(tr::now), [=] {
		controller->show(PrepareContactsBox(controller));
	}, &st::menuIconUserShow);
	_menu->addAction(tr::lng_create_channel_title(tr::now), [=] {
		controller->showNewChannel();
	}, &st::menuIconChannel);
	_menu->addAction(tr::lng_menu_settings(tr::now), [=] {
		controller->window().showSettings();
	}, &st::menuIconSettings);
	_menu->popup(_more.mapToGlobal(QPoint(0, _more.height())));
}

} // namespace

std::unique_ptr<Ui::RpWidget> CreateEmptyChat(
		not_null<Ui::RpWidget*> parent,
		not_null<Window::SessionController*> controller) {
	return std::make_unique<EmptyChat>(parent, controller);
}

} // namespace HistoryView
