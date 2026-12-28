/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "ui/effects/snowflakes.h"

#include "base/random.h"
#include "ui/effects/animation_value_f.h"
#include "ui/painter.h"

#include <QtCore/QtMath>

namespace Ui {
namespace {

[[nodiscard]] QImage PrepareSnowflake(QBrush brush) {
	constexpr auto kPenWidth = 1.;
	constexpr auto kTailCount = 6;
	constexpr auto kAngle = (-M_PI / 2.);
	constexpr auto kTailSize = 6.;
	constexpr auto kSubtailPositionRatio = 2 / 3.;
	constexpr auto kSubtailSize = kTailSize / 3;
	constexpr auto kSubtailAngle1 = -M_PI / 6.;
	constexpr auto kSubtailAngle2 = -M_PI - kSubtailAngle1;
	constexpr auto kSpriteSize = (kTailSize + kPenWidth / 2.) * 2;

	const auto x = float64(style::ConvertScaleExact(kSpriteSize / 2.));
	const auto y = float64(style::ConvertScaleExact(kSpriteSize / 2.));
	const auto tailSize = style::ConvertScaleExact(kTailSize);
	const auto subtailSize = style::ConvertScaleExact(kSubtailSize);
	const auto endTail = QPointF(
		std::cos(kAngle) * tailSize,
		std::sin(kAngle) * tailSize);
	const auto startSubtail = endTail * kSubtailPositionRatio;
	const auto endSubtail1 = startSubtail + QPointF(
		subtailSize * std::cos(kSubtailAngle1),
		subtailSize * std::sin(kSubtailAngle1));
	const auto endSubtail2 = startSubtail + QPointF(
		subtailSize * std::cos(kSubtailAngle2),
		subtailSize * std::sin(kSubtailAngle2));

	const auto pen = QPen(
		std::move(brush),
		style::ConvertScaleExact(kPenWidth),
		Qt::SolidLine,
		Qt::RoundCap,
		Qt::RoundJoin);

	const auto s = style::ConvertScaleExact(kSpriteSize)
		* style::DevicePixelRatio();
	auto result = QImage(QSize(s, s), QImage::Format_ARGB32_Premultiplied);
	result.setDevicePixelRatio(style::DevicePixelRatio());
	result.fill(Qt::transparent);
	{
		auto p = QPainter(&result);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(pen);
		p.setBrush(Qt::NoBrush);
		p.translate(x, y);
		const auto step = 360. / kTailCount;
		for (auto i = 0; i < kTailCount; i++) {
			p.rotate(step);
			p.drawLine(QPointF(), endTail);
			p.drawLine(startSubtail, endSubtail1);
			p.drawLine(startSubtail, endSubtail2);
		}
	}
	return result;
}

[[nodiscard]] QImage PrepareShape(Core::Telega::FallingEffect effect) {
	using Effect = Core::Telega::FallingEffect;
	const auto size = style::ConvertScale(18) * style::DevicePixelRatio();
	auto image = QImage(size, size, QImage::Format_ARGB32_Premultiplied);
	image.setDevicePixelRatio(style::DevicePixelRatio());
	image.fill(Qt::transparent);
	auto p = QPainter(&image);
	p.setRenderHint(QPainter::Antialiasing);
	p.scale(size / 18., size / 18.);
	p.setPen(Qt::NoPen);
	auto shape = QPainterPath();
	if (effect == Effect::Hearts) {
		p.setBrush(QColor(246, 93, 128));
		shape.moveTo(9, 16);
		shape.cubicTo(-8, 5, 5, -2, 9, 5);
		shape.cubicTo(13, -2, 26, 5, 9, 16);
	} else if (effect == Effect::Sakura) {
		p.setBrush(QColor(255, 171, 200));
		shape.moveTo(9, 16);
		shape.cubicTo(1, 12, 1, 2, 6, 2);
		shape.lineTo(9, 5);
		shape.lineTo(12, 2);
		shape.cubicTo(17, 2, 17, 12, 9, 16);
	} else {
		p.setBrush(QColor(224, 152, 62));
		shape.moveTo(9, 16);
		shape.cubicTo(0, 12, 2, 5, 14, 1);
		shape.cubicTo(17, 9, 15, 15, 9, 16);
	}
	p.drawPath(shape);
	if (effect == Effect::Leaves) {
		p.setPen(QColor(144, 84, 37));
		p.drawLine(8, 17, 12, 5);
	}
	p.end();
	return image;
}

} // namespace

Snowflakes::Snowflakes(Fn<void(const QRect &r)> updateCallback)
: _lifeLength({ 300 * 2, 100 * 2 })
, _deathTime({ 2000 * 5, 100 * 5 })
, _scale({ 60, 100 })
, _velocity({ 20 * 7, 4 * 7 })
, _angle({ 70, 40 })
, _relativeX({ 0, 100 })
, _relativeY({ -10, 70 })
, _appearProgressTill(200. / _deathTime.from)
, _disappearProgressAfter(_appearProgressTill)
, _dotMargins(3., 3., 3., 3.)
, _renderMargins(1., 1., 1., 1.)
, _animation([=](crl::time now) {
	if (_settings.effect != Core::Telega::FallingEffect::None) {
		if (_lastFrame) {
			_elapsed += std::clamp(now - _lastFrame, crl::time(0), crl::time(100))
				* _settings.speed / 100.;
		}
		_lastFrame = now;
	} else if (now > _nextBirthTime && !_paused.at) {
		createParticle(now);
	}
	if (_rectToUpdate.isValid()) {
		updateCallback(base::take(_rectToUpdate));
	}
}) {
	{
		const auto from = _deathTime.from + _deathTime.length;
		auto r = bytes::vector(from + 1);
		base::RandomFill(r.data(), r.size());

		const auto now = crl::now();
		for (auto i = -from; i < 0; i += randomInterval(_lifeLength, r[-i])) {
			createParticle(now + i);
		}
		updateCallback(_rectToUpdate);
	}
	if (!anim::Disabled()) {
		_animation.start();
	}
}

int Snowflakes::randomInterval(
		const Interval &interval,
		const bytes::type &random) const {
	return interval.from + (uchar(random) % interval.length);
}

crl::time Snowflakes::timeNow() const {
	return _paused.at ? _paused.at : (crl::now() - _paused.diff);
}

void Snowflakes::paint(QPainter &p, const QRectF &rect) {
	const auto opacity = p.opacity();
	auto hq = PainterHighQualityEnabler(p);
	p.setPen(Qt::NoPen);
	p.setBrush(_brush);
	if (_settings.effect != Core::Telega::FallingEffect::None) {
		const auto snow = _settings.effect == Core::Telega::FallingEffect::Snow;
		for (const auto &particle : _particles) {
			const auto distance = rect.height() + 40.;
			const auto travel = particle.relativeX * distance
				+ _elapsed * (.025 + .018 * particle.scale);
			const auto y = rect.top() + std::fmod(travel, distance) - 20.;
			const auto x = rect.left() + rect.width() * particle.relativeY
				+ std::sin(travel / 80. + particle.relativeX * 6.) * 18.;
			p.setOpacity(opacity * _settings.opacity / 100.
				* std::min(particle.scale * .65, 1.));
			if (snow && particle.type == Type::Dot) {
				const auto radius = style::ConvertScaleExact(2.) * particle.scale;
				p.drawEllipse(QPointF(x, y), radius, radius);
			} else {
				p.save();
				p.translate(x, y);
				p.rotate(travel * (snow ? .06 : .4));
				p.scale(particle.scale, particle.scale);
				const auto size = _sprite.deviceIndependentSize();
				p.drawImage(QPointF(-size.width() / 2., -size.height() / 2.), _sprite);
				p.restore();
			}
		}
		p.setOpacity(opacity);
		_rectToUpdate = rect.toAlignedRect();
		return;
	}
	const auto now = timeNow();
	for (const auto &particle : _particles) {
		const auto progress = (now - particle.birthTime)
			/ float64(particle.deathTime - particle.birthTime);
		if (progress > 1.) {
			continue;
		}
		const auto appearProgress = std::clamp(
			progress / _appearProgressTill,
			0.,
			1.);
		const auto dissappearProgress = 1.
			- (std::clamp(progress - _disappearProgressAfter, 0., 1.)
				/ (1. - _disappearProgressAfter));

		p.setOpacity(appearProgress * dissappearProgress * opacity);

		const auto startX = rect.x() + rect.width() * particle.relativeX;
		const auto startY = rect.y() + rect.height() * particle.relativeY;
		const auto endX = startX + particle.velocityX;
		const auto endY = startY + particle.velocityY;

		const auto x = anim::interpolateF(startX, endX, progress);
		const auto y = anim::interpolateF(startY, endY, progress);

		if (particle.type == Type::Dot) {
			const auto renderRect = QRectF(x, y, 0., 0.)
				+ _dotMargins * particle.scale;
			p.drawEllipse(renderRect);
			_rectToUpdate |= renderRect.toRect() + _renderMargins;
		} else if (particle.type == Type::Snowflake) {
			const auto s = _sprite.size() / style::DevicePixelRatio();
			const auto h = s.height() / 2.;
			const auto pos = QPointF(x - h, y - h);
			p.drawImage(pos, _sprite);
			_rectToUpdate |= QRectF(pos, s).toRect() + _renderMargins;
		}
	}
	p.setOpacity(opacity);
}

void Snowflakes::setEffect(Core::Telega::EffectSettings settings) {
	using Effect = Core::Telega::FallingEffect;
	if (settings.effect == Effect::None) {
		_animation.stop();
		_lastFrame = 0;
		_particles.clear();
		_settings = settings;
		return;
	}
	if (settings.effect != _settings.effect) {
		_sprite = settings.effect == Effect::Snow
			? PrepareSnowflake(_brush)
			: PrepareShape(settings.effect);
		_particles.clear();
	}
	_settings = settings;
	const auto count = settings.density;
	if (int(_particles.size()) > count) {
		_particles.resize(count);
	}
	while (int(_particles.size()) < count) {
		auto random = bytes::vector(4);
		base::RandomFill(random.data(), random.size());
		_particles.push_back({
			.scale = .55 + uchar(random[0]) / 255.,
			.relativeX = uchar(random[1]) / 255.,
			.relativeY = uchar(random[2]) / 255.,
			.type = (uchar(random[3]) % 5) ? Type::Dot : Type::Snowflake,
		});
	}
}

void Snowflakes::setPaused(bool paused) {
	paused |= anim::Disabled();
	if (_settings.effect != Core::Telega::FallingEffect::None) {
		if (paused) {
			_animation.stop();
			_lastFrame = 0;
		} else if (!_animation.animating()) {
			_animation.start();
		}
		return;
	}
	if (paused) {
		_paused.diff = 0;
		_paused.at = crl::now();
	} else {
		_paused.diff = _paused.at ? (crl::now() - _paused.at) : 0;
		_paused.at = 0;
	}
}

void Snowflakes::setBrush(QBrush brush) {
	_brush = std::move(brush);
	_sprite = PrepareSnowflake(_brush);
}

void Snowflakes::createParticle(crl::time now) {
	constexpr auto kRandomSize = 9;
	auto random = bytes::vector(kRandomSize);
	base::RandomFill(random.data(), random.size());

	auto i = 0;
	auto next = [&] { return random[i++]; };

	_nextBirthTime = now + randomInterval(_lifeLength, next());

	const auto angle = randomInterval(_angle, next());
	const auto velocity = randomInterval(_velocity, next());
	auto particle = Particle{
		.birthTime = now,
		.deathTime = now + randomInterval(_deathTime, next()),
		.scale = float64(randomInterval(_scale, next())) / 100.,
		.relativeX = float64(randomInterval(_relativeX, next())) / 100.,
		.relativeY = float64(randomInterval(_relativeY, next())) / 100.,
		.velocityX = std::cos(M_PI / 180. * angle) * velocity,
		.velocityY = std::sin(M_PI / 180. * angle) * velocity,
		.type = ((uchar(next()) % 2) == 1 ? Type::Snowflake : Type::Dot),
	};
	for (auto i = 0; i < _particles.size(); i++) {
		if (particle.birthTime > _particles[i].deathTime) {
			_particles[i] = particle;
			return;
		}
	}
	_particles.push_back(particle);
}


} // namespace Ui
