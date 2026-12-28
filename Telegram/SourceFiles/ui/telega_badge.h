#pragma once

#include <optional>

class PeerData;
class QPoint;
class QColor;
class QPainter;
class QRect;
class QString;

namespace Api::TelegaBadges {
enum class Type;
} // namespace Api::TelegaBadges

namespace Ui {

struct TelegaNameBadges {
	std::optional<Api::TelegaBadges::Type> badge;
	bool verified = false;

	[[nodiscard]] int width(int available) const;
	QRect paint(
		QPainter &p,
		QPoint centerLeft,
		int available,
		int outerWidth,
		QColor color) const;
};

[[nodiscard]] TelegaNameBadges TelegaBadgesForPeer(PeerData *peer);

void PaintTelegaBadge(
	QPainter &p,
	QRect area,
	Api::TelegaBadges::Type type,
	QColor color);

void PaintTelegaVerification(QPainter &p, QRect area);
[[nodiscard]] QString TelegaVerificationTitle();
[[nodiscard]] QString TelegaVerificationDescription();

} // namespace Ui
