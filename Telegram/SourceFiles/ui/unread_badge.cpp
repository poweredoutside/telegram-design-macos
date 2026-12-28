/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "ui/unread_badge.h"

#include "data/stickers/data_custom_emoji.h"
#include "api/api_telega_badges.h"
#include "data/data_emoji_statuses.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "lang/lang_instance.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "ui/text/text_custom_emoji.h"
#include "ui/painter.h"
#include "ui/telega_badge.h"
#include "ui/power_saving.h"
#include "ui/rect.h"
#include "ui/unread_badge_paint.h"

#include "styles/style_dialogs.h"

#include <QtGui/QPainterPath>

namespace Ui {
namespace {

constexpr auto kPlayStatusLimit = 2;
constexpr auto kBotVerifiedScale = 0.88;

class ScaledBotVerifiedEmoji final : public Ui::Text::CustomEmoji {
public:
	ScaledBotVerifiedEmoji(
		std::unique_ptr<Ui::Text::CustomEmoji> wrapped,
		int innerSize,
		int outerSize);

	int width() override;
	QString entityData() override;
	void paint(QPainter &p, const Context &context) override;
	void unload() override;
	bool ready() override;
	bool readyInDefaultState() override;

private:
	const std::unique_ptr<Ui::Text::CustomEmoji> _wrapped;
	const int _innerSize = 0;
	const int _outerSize = 0;
	QImage _frame;
	QColor _frameColor;

};

ScaledBotVerifiedEmoji::ScaledBotVerifiedEmoji(
	std::unique_ptr<Ui::Text::CustomEmoji> wrapped,
	int innerSize,
	int outerSize)
: _wrapped(std::move(wrapped))
, _innerSize(innerSize)
, _outerSize(outerSize) {
}

int ScaledBotVerifiedEmoji::width() {
	return _outerSize;
}

QString ScaledBotVerifiedEmoji::entityData() {
	return _wrapped->entityData();
}

void ScaledBotVerifiedEmoji::paint(QPainter &p, const Context &context) {
	if (_frame.isNull() || _frameColor != context.textColor) {
		if (!_wrapped->ready()) {
			return;
		}
		const auto ratio = style::DevicePixelRatio();
		const auto sourcePx = Data::FrameSizeFromTag(
			Data::CustomEmojiSizeTag::Isolated);
		_frame = QImage(
			QSize(sourcePx, sourcePx),
			QImage::Format_ARGB32_Premultiplied);
		_frame.setDevicePixelRatio(ratio);
		_frame.fill(Qt::transparent);

		auto painter = QPainter(&_frame);
		painter.translate(-context.position);
		const auto was = context.internal.forceFirstFrame;
		context.internal.forceFirstFrame = true;
		_wrapped->paint(painter, context);
		context.internal.forceFirstFrame = was;
		painter.end();

		_frame = _frame.scaled(
			QSize(_innerSize, _innerSize) * ratio,
			Qt::IgnoreAspectRatio,
			Qt::SmoothTransformation);
		_frameColor = context.textColor;
	}
	const auto skip = (_outerSize - _innerSize) / 2;
	p.drawImage(context.position + QPoint(skip, skip), _frame);
}

void ScaledBotVerifiedEmoji::unload() {
	_wrapped->unload();
}

bool ScaledBotVerifiedEmoji::ready() {
	return !_frame.isNull() || _wrapped->ready();
}

bool ScaledBotVerifiedEmoji::readyInDefaultState() {
	return !_frame.isNull() || _wrapped->ready();
}

[[nodiscard]] std::optional<TextBadgeType> ChooseTextBadge(
		const PeerBadge::Descriptor &descriptor) {
	const auto peer = descriptor.peer;
	if (descriptor.scam) {
		if (const auto type = WarningBadgeType(peer, descriptor.spam)) {
			return type;
		}
	}
	if (descriptor.direct && peer->isMonoforum()) {
		return TextBadgeType::Direct;
	}
	return std::nullopt;
}

} // namespace

TelegaNameBadges TelegaBadgesForPeer(PeerData *peer) {
	if (!peer || peer->session().isTestMode()) {
		return {};
	}
	return {
		.badge = peer->isUser()
			? Api::TelegaBadges::CurrentType(peerToUser(peer->id))
			: std::nullopt,
		.verified = Api::TelegaBadges::IsVerified(peer),
	};
}

int TelegaNameBadges::width(int available) const {
	const auto skip = style::ConvertScale(15) + style::ConvertScale(3);
	const auto count = int(bool(badge)) + int(verified);
	const auto room = std::max(0, available - style::ConvertScale(12));
	return std::min(count, room / skip) * skip;
}

QRect TelegaNameBadges::paint(
		QPainter &p,
		QPoint centerLeft,
		int available,
		int outerWidth,
		QColor color) const {
	const auto side = style::ConvertScale(15);
	const auto skip = side + style::ConvertScale(3);
	auto remaining = width(available);
	const auto area = [&] {
		const auto rect = QRect(
			centerLeft.x(),
			centerLeft.y() - side / 2,
			side,
			side);
		centerLeft.rx() += skip;
		remaining -= skip;
		return outerWidth ? style::rtlrect(rect, outerWidth) : rect;
	};
	auto verification = QRect();
	if (verified && remaining) {
		verification = area();
		PaintTelegaVerification(p, verification);
	}
	if (badge && remaining) {
		PaintTelegaBadge(p, area(), *badge, color);
	}
	return verification;
}

void PaintTelegaBadge(
		QPainter &p,
		QRect area,
		Api::TelegaBadges::Type type,
		QColor color) {
	p.save();
	{
		auto quality = PainterHighQualityEnabler(p);
		p.translate(area.topLeft());
		p.scale(area.width() / 24., area.height() / 24.);
		if (type == Api::TelegaBadges::Type::Developer) {
			auto sparkle = QPainterPath(QPointF(19.4, 0.8));
			sparkle.quadTo(20.2, 3.6, 23.7, 3.8);
			sparkle.quadTo(20.7, 4.8, 20.5, 7.9);
			sparkle.quadTo(19.4, 5, 16.5, 4.6);
			sparkle.quadTo(19.3, 3.7, 19.4, 0.8);
			sparkle.closeSubpath();
			auto clearScreen = QPainterPath();
			clearScreen.addRect(QRectF(0, 0, 24, 24));
			auto gap = QPainterPath();
			gap.addEllipse(QRectF(16, 0, 8, 9));
			p.save();
			p.setClipPath(clearScreen.subtracted(gap), Qt::IntersectClip);
			p.translate(11, 12);
			p.rotate(-9);
			p.translate(-11, -12);
			auto fill = color;
			fill.setAlphaF(color.alphaF() * 0.4);
			p.setBrush(fill);
			p.setPen(QPen(color, 2.3, Qt::SolidLine,
				Qt::RoundCap, Qt::RoundJoin));
			p.drawRoundedRect(QRectF(2.4, 4.4, 18.2, 12.4), 2.5, 2.5);
			p.drawLine(QPointF(11.5, 17.2), QPointF(11.5, 20.6));
			p.drawLine(QPointF(7.8, 20.6), QPointF(15.2, 20.6));
			const auto cursor = QPolygonF{
				QPointF(6.1, 8.5), QPointF(8.6, 10.8), QPointF(6.1, 13.1),
			};
			p.drawPolyline(cursor);
			auto prompt = color;
			prompt.setAlphaF(color.alphaF() * 0.38);
			p.setPen(QPen(prompt, 2.3, Qt::SolidLine, Qt::RoundCap));
			p.drawLine(QPointF(11.5, 13), QPointF(15.5, 13));
			p.restore();
			p.fillPath(sparkle, color);
		} else {
			p.setPen(QPen(color, 1.6, Qt::SolidLine,
				Qt::RoundCap, Qt::RoundJoin));
			p.setBrush(Qt::NoBrush);
			auto heart = QPainterPath(QPointF(12, 22));
			heart.cubicTo(9, 19.5, 2, 14.2, 2, 8.8);
			heart.cubicTo(2, 3.2, 8.6, 1.2, 12, 5.8);
			heart.cubicTo(15.4, 1.2, 22, 3.2, 22, 8.8);
			heart.cubicTo(22, 14.2, 15, 19.5, 12, 22);
			p.drawPath(heart);
		}
	}
	p.restore();
}

void PaintTelegaVerification(QPainter &p, QRect area) {
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	p.translate(area.topLeft());
	p.scale(area.width() / 24., area.height() / 24.);
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0x35, 0xB1, 0xF9));
	const auto body = QRectF(3.5, 3.5, 17, 17);
	p.drawRoundedRect(body, 4, 4);
	p.translate(12, 12);
	p.rotate(45);
	p.translate(-12, -12);
	p.drawRoundedRect(body, 4, 4);
	p.translate(12, 12);
	p.rotate(-45);
	p.translate(-12, -12);
	p.setPen(QPen(Qt::white, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	p.drawPolyline(QPolygonF{ QPointF(7, 12), QPointF(10.3, 15.3), QPointF(17, 8.6) });
	p.restore();
}

QString TelegaVerificationTitle() {
	return Lang::GetInstance().id().startsWith(u"ru"_q)
		? u"Подтверждено разработчиками Telega"_q
		: u"Verified by Telega developers"_q;
}

QString TelegaVerificationDescription() {
	return Lang::GetInstance().id().startsWith(u"ru"_q)
		? u"Разработчики Telega подтвердили этот канал, группу или бота."_q
		: u"Telega developers verified this channel, group or bot."_q;
}

std::unique_ptr<Text::CustomEmoji> CreateBotVerifiedEmoji(
		DocumentId iconId,
		Text::CustomEmojiFactory factory,
		Fn<void()> repaint) {
	const auto outer = st::emojiSize;
	const auto inner = int(base::SafeRound(outer * kBotVerifiedScale));
	return MakeWrappedEmoji<ScaledBotVerifiedEmoji>(
		factory(Data::SerializeCustomEmojiId(iconId), { .repaint = repaint }),
		inner,
		outer);
}

struct PeerBadge::EmojiStatus {
	EmojiStatusId id;
	std::unique_ptr<Ui::Text::CustomEmoji> emoji;
	QPoint lastPosition;
	QColor lastColor;
	int skip = 0;
	bool painted = false;
};

struct PeerBadge::BotVerifiedData {
	QImage cache;
	std::unique_ptr<Text::CustomEmoji> icon;
};

void UnreadBadge::setText(const QString &text, bool active) {
	_text = text;
	_active = active;
	const auto st = Dialogs::Ui::UnreadBadgeStyle();
	resize(
		std::max(st.font->width(text) + 2 * st.padding, st.size),
		st.size);
	update();
}

int UnreadBadge::textBaseline() const {
	const auto st = Dialogs::Ui::UnreadBadgeStyle();
	return ((st.size - st.font->height) / 2) + st.font->ascent;
}

void UnreadBadge::paintEvent(QPaintEvent *e) {
	if (_text.isEmpty()) {
		return;
	}

	auto p = QPainter(this);

	UnreadBadgeStyle unreadSt;
	unreadSt.muted = !_active;
	auto unreadRight = width();
	auto unreadTop = 0;
	PaintUnreadBadge(
		p,
		_text,
		unreadRight,
		unreadTop,
		unreadSt);
}

std::optional<TextBadgeType> WarningBadgeType(
		not_null<PeerData*> peer,
		bool spam) {
	if (spam) {
		return TextBadgeType::Spam;
	} else if (peer->isScam()) {
		return TextBadgeType::Scam;
	} else if (peer->isFake()) {
		return TextBadgeType::Fake;
	}
	return std::nullopt;
}

QString TextBadgeText(TextBadgeType type) {
	switch (type) {
	case TextBadgeType::Fake: return tr::lng_fake_badge(tr::now);
	case TextBadgeType::Scam: return tr::lng_scam_badge(tr::now);
	case TextBadgeType::Direct: return tr::lng_direct_badge(tr::now);
	case TextBadgeType::Spam: return tr::lng_spam_badge(tr::now);
	}
	Unexpected("Type in TextBadgeText.");
}

QSize TextBadgeSize(TextBadgeType type) {
	const auto phrase = TextBadgeText(type);
	const auto phraseWidth = st::dialogsScamFont->width(phrase);
	const auto width = st::dialogsScamPadding.left()
		+ phraseWidth
		+ st::dialogsScamPadding.right();
	const auto height = st::dialogsScamPadding.top()
		+ st::dialogsScamFont->height
		+ st::dialogsScamPadding.bottom();
	return { width, height };
}

void DrawTextBadge(
		Painter &p,
		QRect rect,
		int outerWidth,
		const style::color &color,
		const QString &phrase,
		int phraseWidth) {
	auto hq = PainterHighQualityEnabler(p);
	auto pen = color->p;
	pen.setWidth(st::lineWidth);
	p.setPen(pen);
	p.setBrush(Qt::NoBrush);
	p.drawRoundedRect(rect, st::dialogsScamRadius, st::dialogsScamRadius);
	p.setFont(st::dialogsScamFont);
	if (style::DevicePixelRatio() > 1) {
		p.drawText(
			QRect(
				rect.x() + st::dialogsScamPadding.left(),
				rect.y() + st::dialogsScamPadding.top(),
				rect.width() - rect::m::sum::h(st::dialogsScamPadding),
				rect.height() - rect::m::sum::v(st::dialogsScamPadding)),
			Qt::AlignCenter,
			phrase);
	} else {
		p.drawTextLeft(
			rect.x() + st::dialogsScamPadding.left(),
			rect.y() + st::dialogsScamPadding.top(),
			outerWidth,
			phrase,
			phraseWidth);
	}
}

void DrawTextBadge(
		TextBadgeType type,
		Painter &p,
		QRect rect,
		int outerWidth,
		const style::color &color) {
	const auto phrase = TextBadgeText(type);
	DrawTextBadge(
		p,
		rect,
		outerWidth,
		color,
		phrase,
		st::dialogsScamFont->width(phrase));
}

PeerBadge::PeerBadge() = default;

PeerBadge::~PeerBadge() = default;

int PeerBadge::drawGetWidth(Painter &p, Descriptor &&descriptor) {
	Expects(descriptor.customEmojiRepaint != nullptr);

	const auto peer = descriptor.peer;
	if (const auto type = ChooseTextBadge(descriptor)) {
		if (_emojiStatus) {
			_emojiStatus->painted = false;
		}
		return drawTextBadge(p, descriptor, *type);
	}
	const auto verifyCheck = descriptor.verified && peer->isVerified();
	const auto premiumMark = descriptor.premium
		&& peer->session().premiumBadgesShown();
	const auto emojiStatus = premiumMark
		&& peer->emojiStatusId()
		&& (peer->isPremium() || peer->isChannel())
		&& !peer->hideEmojiStatus();
	const auto premiumStar = premiumMark
		&& !emojiStatus
		&& peer->isPremium();

	const auto paintVerify = verifyCheck
		&& (descriptor.prioritizeVerification
			|| descriptor.bothVerifyAndStatus
			|| !emojiStatus);
	const auto paintEmoji = emojiStatus
		&& (!paintVerify || descriptor.bothVerifyAndStatus);
	const auto paintStar = premiumStar && !paintVerify;

	auto result = 0;
	if (paintEmoji) {
		auto &rectForName = descriptor.rectForName;
		const auto verifyWidth = descriptor.verified->width();
		if (paintVerify) {
			rectForName.setWidth(rectForName.width() - verifyWidth);
		}
		result += drawPremiumEmojiStatus(p, descriptor);
		if (!paintVerify) {
			return result;
		}
		rectForName.setWidth(rectForName.width() + verifyWidth);
		descriptor.nameWidth += result;
	} else if (_emojiStatus) {
		_emojiStatus->painted = false;
	}
	if (paintVerify) {
		result += drawVerifyCheck(p, descriptor);
		return result;
	} else if (paintStar) {
		return drawPremiumStar(p, descriptor);
	}
	return 0;
}

int PeerBadge::drawTextBadge(
		Painter &p,
		const Descriptor &descriptor,
		TextBadgeType type) {
	const auto phrase = TextBadgeText(type);
	const auto phraseWidth = st::dialogsScamFont->width(phrase);
	const auto width = st::dialogsScamPadding.left()
		+ phraseWidth
		+ st::dialogsScamPadding.right();
	const auto height = st::dialogsScamPadding.top()
		+ st::dialogsScamFont->height
		+ st::dialogsScamPadding.bottom();
	const auto rectForName = descriptor.rectForName;
	const auto rect = QRect(
		(rectForName.x()
			+ std::min(
				descriptor.nameWidth + st::dialogsScamSkip,
				rectForName.width() - width)),
		rectForName.y() + (rectForName.height() - height) / 2,
		width,
		height);
	DrawTextBadge(
		p,
		rect,
		descriptor.outerWidth,
		*((type == TextBadgeType::Direct)
			? descriptor.direct
			: descriptor.scam),
		phrase,
		phraseWidth);
	return st::dialogsScamSkip + width;
}

int PeerBadge::drawVerifyCheck(Painter &p, const Descriptor &descriptor) {
	const auto iconw = descriptor.verified->width();
	const auto rectForName = descriptor.rectForName;
	const auto nameWidth = descriptor.nameWidth;
	descriptor.verified->paint(
		p,
		rectForName.x() + std::min(nameWidth, rectForName.width() - iconw),
		rectForName.y(),
		descriptor.outerWidth);
	return iconw;
}

int PeerBadge::drawPremiumEmojiStatus(
		Painter &p,
		const Descriptor &descriptor) {
	const auto peer = descriptor.peer;
	const auto id = peer->emojiStatusId();
	const auto rectForName = descriptor.rectForName;
	const auto iconw = descriptor.premium->width();
	const auto iconx = rectForName.x()
		+ std::min(descriptor.nameWidth, rectForName.width() - iconw);
	const auto icony = rectForName.y();
	if (!_emojiStatus) {
		_emojiStatus = std::make_unique<EmojiStatus>();
		const auto size = st::emojiSize;
		const auto emoji = Ui::Text::AdjustCustomEmojiSize(size);
		_emojiStatus->skip = (size - emoji) / 2;
	}
	if (_emojiStatus->id != id) {
		using namespace Ui::Text;
		auto &manager = peer->session().data().customEmojiManager();
		_emojiStatus->id = id;
		_emojiStatus->emoji = MakeWrappedEmoji<LimitedLoopsEmoji>(
			manager.create(
				Data::EmojiStatusCustomId(id),
				descriptor.customEmojiRepaint),
			kPlayStatusLimit);
	}
	if (!_emojiStatus->emoji) {
		return 0;
	}
	_emojiStatus->lastPosition = QPoint(
		iconx - 2 * _emojiStatus->skip,
		icony + _emojiStatus->skip);
	_emojiStatus->lastColor = (*descriptor.premiumFg)->c;
	_emojiStatus->painted = true;
	_emojiStatus->emoji->paint(p, {
		.textColor = _emojiStatus->lastColor,
		.now = descriptor.now,
		.position = _emojiStatus->lastPosition,
		.paused = descriptor.paused || On(PowerSaving::kEmojiStatus),
	});
	return iconw - 4 * _emojiStatus->skip;
}

int PeerBadge::drawPremiumStar(Painter &p, const Descriptor &descriptor) {
	const auto rectForName = descriptor.rectForName;
	const auto iconw = descriptor.premium->width();
	const auto iconx = rectForName.x()
		+ std::min(descriptor.nameWidth, rectForName.width() - iconw);
	const auto icony = rectForName.y();
	_emojiStatus = nullptr;
	descriptor.premium->paint(p, iconx, icony, descriptor.outerWidth);
	return iconw;
}

QRect PeerBadge::emojiStatusRect() const {
	if (!_emojiStatus || !_emojiStatus->emoji || !_emojiStatus->painted) {
		return QRect();
	}
	return QRect(
		_emojiStatus->lastPosition,
		Size(st::emojiSize - 2 * _emojiStatus->skip));
}

void PeerBadge::paintEmojiStatusFrame(
		QPainter &p,
		crl::time now,
		bool paused) {
	if (!_emojiStatus || !_emojiStatus->emoji || !_emojiStatus->painted) {
		return;
	}
	paintEmojiStatusFrame(p, now, paused, _emojiStatus->lastPosition);
}

void PeerBadge::paintEmojiStatusFrame(
		QPainter &p,
		crl::time now,
		bool paused,
		QPoint position) {
	if (!_emojiStatus || !_emojiStatus->emoji || !_emojiStatus->painted) {
		return;
	}
	_emojiStatus->emoji->paint(p, {
		.textColor = _emojiStatus->lastColor,
		.now = now,
		.position = position,
		.paused = paused || On(PowerSaving::kEmojiStatus),
	});
}

void PeerBadge::unload() {
	_emojiStatus = nullptr;
}

bool PeerBadge::ready(const BotVerifyDetails *details) const {
	if (!details || !*details) {
		_botVerifiedData = nullptr;
		return true;
	} else if (!_botVerifiedData) {
		return false;
	}
	if (!details->iconId) {
		_botVerifiedData->icon = nullptr;
	} else if (!_botVerifiedData->icon
		|| (_botVerifiedData->icon->entityData()
			!= Data::SerializeCustomEmojiId(details->iconId))) {
		return false;
	}
	return true;
}

void PeerBadge::set(
		not_null<const BotVerifyDetails*> details,
		Ui::Text::CustomEmojiFactory factory,
		Fn<void()> repaint) {
	if (!_botVerifiedData) {
		_botVerifiedData = std::make_unique<BotVerifiedData>();
	}
	if (details->iconId) {
		_botVerifiedData->icon = CreateBotVerifiedEmoji(
			details->iconId,
			std::move(factory),
			std::move(repaint));
	}
}

int PeerBadge::drawVerified(
		QPainter &p,
		QPoint position,
		const style::VerifiedBadge &st) {
	const auto data = _botVerifiedData.get();
	if (!data) {
		return 0;
	}
	if (const auto icon = data->icon.get()) {
		icon->paint(p, {
			.textColor = st.color->c,
			.now = crl::now(),
			.position = position + st.position,
		});
		return icon->width();
	}
	return 0;
}

} // namespace Ui
