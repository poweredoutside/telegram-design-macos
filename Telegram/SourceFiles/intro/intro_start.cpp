/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "intro/intro_start.h"

#include "core/version.h"
#include "intro/intro_phone.h"
#include "intro/intro_qr.h"
#include "lang/lang_keys.h"
#include "lang/lang_instance.h"
#include "main/main_account.h"
#include "main/main_app_config.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "styles/style_intro.h"

namespace Intro {
namespace details {

StartWidget::StartWidget(
	QWidget *parent,
	not_null<Main::Account*> account,
	not_null<Data*> data)
: Step(parent, account, data)
, _qr(this, tr::lng_phone_to_qr(), st::introSecondaryButton) {
	setMouseTracking(true);
	setTitleText(tr::lng_intro_about() | rpl::map([](const QString &) {
		return Lang::Id().startsWith(u"ru"_q)
			? u"Вход в Telega Desktop"_q
			: u"Sign in to Telega Desktop"_q;
	}));
	setDescriptionText(tr::lng_intro_about() | rpl::map([](const QString &) {
		return Lang::Id().startsWith(u"ru"_q)
			? u"Способ входа"_q
			: u"Choose how to sign in"_q;
	}));
	_qr->setClickedCallback([=] {
		account->destroyStaleAuthorizationKeys();
		goNext<QrWidget>();
	});
	show();
}

void StartWidget::resizeEvent(QResizeEvent *e) {
	Step::resizeEvent(e);
	_qr->moveToLeft(contentLeft(),
		nextButtonTop() + st::introNextButton.height + style::ConvertScale(10));
}

void StartWidget::submit() {
	account().destroyStaleAuthorizationKeys();
	goNext<PhoneWidget>();
}

rpl::producer<QString> StartWidget::nextButtonText() const {
	return tr::lng_phone_number();
}

int StartWidget::contentTop() const {
	return std::max((height() - style::ConvertScale(240)) / 2,
		st::introStepTopMin);
}

int StartWidget::nextButtonTop() const {
	return contentTop() + st::introStepFieldTop;
}

rpl::producer<> StartWidget::nextButtonFocusRequests() const {
	return _nextButtonFocusRequests.events();
}

void StartWidget::activate() {
	Step::activate();
	setInnerFocus();
}

void StartWidget::setInnerFocus() {
	_nextButtonFocusRequests.fire({});
}

} // namespace details
} // namespace Intro
