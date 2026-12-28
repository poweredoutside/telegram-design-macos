/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "info/stories/info_stories_inner_widget.h"

#include "apiwrap.h"
#include "boxes/share_box.h"
#include "core/core_telega_menu.h"
#include "core/core_telega_preferences.h"
#include "core/ui_integration.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "data/data_stories.h"
#include "data/data_user.h"
#include "dialogs/ui/dialogs_stories_content.h"
#include "dialogs/ui/dialogs_stories_list.h"
#include "info/media/info_media_buttons.h"
#include "info/media/info_media_list_widget.h"
#include "info/peer_gifts/info_peer_gifts_widget.h"
#include "info/profile/info_profile_actions.h"
#include "info/profile/info_profile_icon.h"
#include "info/profile/info_profile_top_bar.h"
#include "info/profile/info_profile_values.h"
#include "info/profile/info_profile_widget.h"
#include "info/profile/tabs/adapters/info_profile_tab_peer_lists.h"
#include "info/profile/tabs/adapters/info_profile_tab_stories.h"
#include "info/profile/tabs/info_profile_tabs_strip.h"
#include "info/saved/info_saved_music_widget.h"
#include "info/stories/info_stories_albums.h"
#include "info/stories/info_stories_widget.h"
#include "info/info_controller.h"
#include "info/info_memento.h"
#include "lang/lang_instance.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "media/stories/media_stories_post.h"
#include "mtproto/sender.h"
#include "settings/settings_common.h"
#include "ui/boxes/confirm_box.h"
#include "ui/controls/sub_tabs.h"
#include "ui/layers/generic_box.h"
#include "ui/style/style_material.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/menu/menu_add_action_callback.h"
#include "ui/widgets/menu/menu_add_action_callback_factory.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/popup_menu.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/ui_utility.h"
#include "ui/vertical_list.h"

#include "styles/style_credits.h"
#include "styles/style_dialogs.h"
#include "styles/style_info.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_profile.h"
#include "styles/style_settings.h"

namespace Info::Stories {
namespace {

class EditAlbumBox final : public Ui::BoxContent {
public:
	EditAlbumBox(
		QWidget*,
		not_null<Controller*> controller,
		not_null<PeerData*> peer,
		Fn<void()> reload,
		int albumId);

private:
	void prepare() override;

	void resizeEvent(QResizeEvent *e) override;

	const not_null<Window::SessionController*> _window;
	const not_null<WrapWidget*> _content;
	rpl::variable<Data::StoryAlbumUpdate> _changes;
	Fn<void()> _reload;
	bool _saving = false;

};

EditAlbumBox::EditAlbumBox(
	QWidget*,
	not_null<Controller*> controller,
	not_null<PeerData*> peer,
	Fn<void()> reload,
	int albumId)
: _window(controller->parentController())
, _content(Ui::CreateChild<WrapWidget>(
	this,
	_window,
	Wrap::StoryAlbumEdit,
	std::make_shared<Info::Memento>(
		std::vector<std::shared_ptr<ContentMemento>>(
			1,
			std::make_shared<Memento>(
				peer,
				Data::kStoriesAlbumIdArchive,
				albumId))).get()))
, _changes(Data::StoryAlbumUpdate{ .peer = peer, .albumId = albumId })
, _reload(std::move(reload)) {
	_content->selectedListValue(
	) | rpl::on_next([=](const SelectedItems &selection) {
		const auto stories = &_window->session().data().stories();
		auto ids = stories->albumKnownInArchive(peer->id, albumId);
		auto now = _changes.current();
		now.added.clear();
		now.added.reserve(selection.list.size());
		now.removed.clear();
		now.removed.reserve(ids.size());
		for (const auto &entry : selection.list) {
			const auto id = StoryIdFromMsgId(entry.globalId.itemId.msg);
			if (!ids.remove(id)) {
				now.added.push_back(id);
			}
		}
		for (const auto id : ids) {
			now.removed.push_back(id);
		}
		_changes = std::move(now);
	}, lifetime());
}

void EditAlbumBox::prepare() {
	setTitle(tr::lng_stories_album_add_title());
	setStyle(st::collectionEditBox);

	_content->desiredHeightValue(
	) | rpl::on_next([=](int height) {
		setDimensions(st::boxWideWidth, height);
	}, _content->lifetime());

	addTopButton(st::boxTitleClose, [=] {
		closeBox();
	});

	const auto weakBox = base::make_weak(this);
	auto text = _changes.value(
	) | rpl::map([=](const Data::StoryAlbumUpdate &update) {
		return (!update.added.empty() && update.removed.empty())
			? tr::lng_stories_album_add_button()
			: tr::lng_settings_save();
	}) | rpl::flatten_latest();
	addButton(std::move(text), [=] {
		if (_saving) {
			return;
		}
		auto add = QVector<MTPint>();
		auto remove = QVector<MTPint>();
		const auto &changes = _changes.current();
		for (const auto &id : changes.added) {
			add.push_back(MTP_int(id));
		}
		for (const auto &id : changes.removed) {
			remove.push_back(MTP_int(id));
		}
		if (add.empty() && remove.empty()) {
			closeBox();
			return;
		}
		_saving = true;
		const auto session = &_window->session();
		const auto reload = _reload;
		using Flag = MTPstories_UpdateAlbum::Flag;
		session->api().request(
			MTPstories_UpdateAlbum(
				MTP_flags(Flag()
					| (add.isEmpty() ? Flag() : Flag::f_add_stories)
					| (remove.isEmpty()
						? Flag()
						: Flag::f_delete_stories)),
				changes.peer->input(),
				MTP_int(changes.albumId),
				MTPstring(),
				MTP_vector<MTPint>(remove),
				MTP_vector<MTPint>(add),
				MTPVector<MTPint>())
		).done([=] {
			if (const auto strong = weakBox.get()) {
				strong->_saving = false;
				strong->closeBox();
			}
			session->data().stories().notifyAlbumUpdate(
				base::duplicate(changes));
			if (const auto onstack = reload) {
				onstack();
			}
		}).fail([=](const MTP::Error &error) {
			if (const auto strong = weakBox.get()) {
				strong->_saving = false;
				strong->uiShow()->showToast(error.type());
			}
		}).send();
	});
}

void EditAlbumBox::resizeEvent(QResizeEvent *e) {
	_content->setGeometry(rect());
}

} // namespace

InnerWidget::InnerWidget(
	QWidget *parent,
	not_null<Controller*> controller,
	rpl::producer<int> albumId,
	int addingToAlbumId,
	bool myProfile)
: RpWidget(parent)
, _controller(controller)
, _peer(controller->key().storiesPeer())
, _addingToAlbumId(addingToAlbumId)
, _myProfile(myProfile)
, _albumId(std::move(albumId))
, _albumChanges(Data::StoryAlbumUpdate{
	.peer = _peer,
	.albumId = _addingToAlbumId,
})
, _api(std::make_unique<MTP::Sender>(&_peer->session().mtp())) {
	preloadArchiveCount();

	_albumId.value(
	) | rpl::on_next([=](int albumId) {
		if (_albumsTabs
			&& (albumId == Data::kStoriesAlbumIdSaved
				|| ranges::contains(
					_albums,
					albumId,
					&Data::StoryAlbum::id))) {
			_albumsTabs->setActiveTab((albumId == Data::kStoriesAlbumIdSaved)
				? u"all"_q
				: QString::number(albumId));
		}
		_controller->replaceKey(Key(Tag(_peer, albumId, _addingToAlbumId)));
		reload();
	}, lifetime());
}

void InnerWidget::preloadArchiveCount() {
	constexpr auto kArchive = Data::kStoriesAlbumIdArchive;
	const auto stories = &_peer->owner().stories();
	if (!_peer->canEditStories()
		|| stories->albumIdsCountKnown(_peer->id, kArchive)) {
		return;
	}
	const auto key = Data::StoryAlbumIdsKey{ _peer->id, kArchive };
	stories->albumIdsLoadMore(_peer->id, kArchive);
	stories->albumIdsChanged() | rpl::filter(
		rpl::mappers::_1 == key
	) | rpl::take_while([=] {
		return !stories->albumIdsCountKnown(_peer->id, kArchive);
	}) | rpl::on_next([=] {
		if (_albumsWrap) { // The archive section has no album tabs.
			refreshAlbumsTabs();
		}
	}, lifetime());
}

void InnerWidget::setupAlbums() {
	if (Core::Telega::UseWindows11Style() && _peer->isSelf()) {
		const auto wrap = _top->add(object_ptr<Ui::SlideWrap<Ui::RpWidget>>(
			_top, object_ptr<Ui::RpWidget>(_top)));
		wrap->toggleOn(_profilePosts.value(), anim::type::instant);
		_albumsWrap = wrap->entity();
	} else {
		_albumsWrap = _top->add(object_ptr<Ui::BoxContentDivider>(_top));
	}

	_peer->owner().stories().albumsListValue(
		_peer->id
	) | rpl::on_next([=](std::vector<Data::StoryAlbum> &&albums) {
		_albums = std::move(albums);
		refreshAlbumsTabs();
	}, lifetime());
}

InnerWidget::~InnerWidget() = default;

rpl::producer<> InnerWidget::backRequest() const {
	return _backClicks.events();
}

void InnerWidget::setupTop() {
	const auto albumId = _albumId.current();
	if (_addingToAlbumId) {
		return;
	} else if (albumId == Data::kStoriesAlbumIdArchive) {
		createAboutArchive();
	} else if (_isStackBottom || _myProfile) {
		if (_peer->isSelf()) {
			createProfileTop();
		} else if (_peer->owner().stories().hasArchive(_peer)
			|| ::Media::Stories::CanPostStory(_peer)) {
			createButtons();
		} else {
			startTop();
			finalizeTop();
		}
	} else {
		startTop();
		finalizeTop();
	}
}

void InnerWidget::startTop() {
	_albumsTabs = nullptr;
	_albumsWrap = nullptr;
	_top.create(this);
	_top->show();
	_topHeight = _top->heightValue();
}

void InnerWidget::createProfileTop() {
	startTop();

	using namespace Profile;
	const auto unigram = Core::Telega::UseWindows11Style();
	const auto material = Core::Telega::UseMaterial3Style()
		&& style::MaterialDesign().grouped;
	const auto skip = st::infoProfileSkip;
	Ui::AddSkip(_top, material ? style::ConvertScale(4) : skip);
	auto blocks = Ui::VerticalBlocks(_top, {
		.skip = skip,
		.duration = st::infoSlideDuration,
		.separatorGap = material ? style::ConvertScale(10)
			: unigram ? style::ConvertScale(14) : 0,
	});
	Profile::AddDetailsBlocks(
		blocks,
		_controller,
		_peer,
		nullptr,
		nullptr,
		{ v::null });

	blocks.addSeparator();
	if (unigram) {
		auto tabs = object_ptr<TabsStrip>(_top, st::infoUnigramProfileTabsStrip);
		const auto raw = tabs.data();
		raw->setCentered(true);
		raw->setTextContext(Core::TextContext({
			.session = &_peer->session(),
			.customEmojiLoopLimit = 1,
		}));
		auto gifts = MakeGiftsTabDescriptor(_peer);
		rpl::combine(
			std::move(gifts.shown),
			std::move(gifts.title),
			tr::lng_media_type_posts(tr::marked),
			tr::lng_stories_archive_button(tr::marked)
		) | rpl::on_next([=](bool showGifts, const TextWithEntities &giftsTitle,
				const TextWithEntities &posts, const TextWithEntities &archiveTitle) {
			auto items = std::vector<StripTab>{ {
				.id = u"posts"_q,
				.text = Lang::GetInstance().id().startsWith(u"ru"_q)
					? TextWithEntities{ u"Публикации"_q }
					: posts,
			} };
			if (showGifts) {
				items.push_back({
					.id = u"gifts"_q,
					.text = giftsTitle,
				});
			}
			items.push_back({
				.id = u"archive"_q,
				.text = archiveTitle,
			});
			raw->setTabs(std::move(items));
			if (_profileMedia && _profileMedia == _profileGifts.get() && !showGifts) {
				selectProfileTab(u"posts"_q);
			}
			raw->setActiveTab(!_profileMedia ? u"posts"_q
				: _profileMedia == _profileGifts.get() ? u"gifts"_q : u"archive"_q);
		}, raw->lifetime());
		raw->activated() | rpl::on_next([=](const QString &id) {
			selectProfileTab(id);
			raw->setActiveTab(id);
		}, raw->lifetime());
		blocks.add({ .widget = std::move(tabs) });
		finalizeTop(false);
		return;
	}
	auto tracker = Ui::MultiSlideTracker();
	auto card = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(nullptr);
	auto rows = static_cast<Ui::VerticalLayout*>(nullptr);
	if (material) {
		card = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
			_top, object_ptr<Ui::VerticalLayout>(_top));
		const auto inner = card->entity();
		const auto inset = style::ConvertScale(10);
		rows = inner->add(
			object_ptr<Ui::VerticalLayout>(inner),
			QMargins(inset, 0, inset, 0),
			style::al_justify);
	}
	const auto addButton = [&](object_ptr<Ui::SlideWrap<>> button) {
		const auto raw = button.data();
		if (rows) {
			tracker.track(rows->add(std::move(button)));
			return raw;
		}
		blocks.add({
			.widget = std::move(button),
			.shown = raw->toggledValue(),
		});
		return raw;
	};
	const auto buttons = {
		addButton(makeGiftsButton()),
		addButton(makeArchiveButton()),
		addButton(makeRecentButton()),
	};
	const auto cardWidget = card.data();
	if (cardWidget) {
		const auto background = (_controller->wrap() == Wrap::Layer)
			? &st::boxBg
			: &st::profileBg;
		::Settings::FinishGroupedSettingsRows(rows, background);
		cardWidget->toggleOn(tracker.atLeastOneShownValue());
		blocks.add({
			.widget = std::move(card),
			.shown = cardWidget->toggledValue(),
		});
	}
	for (const auto button : buttons) {
		button->finishAnimating();
	}
	if (cardWidget) {
		cardWidget->finishAnimating();
	}
	Ui::AddSkip(_top, skip);

	finalizeTop(false);
}

void InnerWidget::selectProfileTab(const QString &id) {
	const auto posts = (id == u"posts"_q);
	auto &media = (id == u"gifts"_q) ? _profileGifts : _profileArchive;
	if (!posts && !media) {
		auto descriptor = (id == u"gifts"_q)
			? Profile::MakeGiftsTabDescriptor(_peer)
			: Profile::MakeStoriesTabDescriptor(_peer, true);
		media = descriptor.factory({ .controller = _controller, .peer = _peer,
			.parent = this });
		media->widget()->heightValue() | rpl::on_next([=] {
			refreshHeight();
		}, media->widget()->lifetime());
	}
	const auto next = posts ? nullptr : media.get();
	if (_profileMedia == next) {
		return;
	}
	if (_profileMedia) {
		_profileMedia->deactivated();
		_profileMedia->widget()->hide();
	} else {
		_list->selectionAction(SelectionAction::Clear);
	}
	_profileMedia = next;
	_profilePosts = posts;
	_list->setVisible(posts);
	if (_empty) {
		_empty->setVisible(posts);
	}
	if (next) {
		next->widget()->show();
		auto bindings = next->topBarBindings();
		_selectedLists.fire(bindings.selectedItems
			? std::move(bindings.selectedItems)
			: rpl::single(SelectedItems()));
	} else {
		_selectedLists.fire(_list->selectedListValue());
	}
	resizeToWidth(width());
	visibleTopBottomUpdated(_visibleRange.top, _visibleRange.bottom);
}

void InnerWidget::createButtons() {
	startTop();
	if (auto post = makePostButton()) {
		_top->add(std::move(post))->finishAnimating();
	}
	_top->add(makeArchiveButton())->finishAnimating();
	_top->add(makeRecentButton())->finishAnimating();
	finalizeTop();
}

object_ptr<Ui::SlideWrap<>> InnerWidget::makePostButton() {
	Expects(_top != nullptr);

	if (!::Media::Stories::CanPostStory(_peer)) {
		return nullptr;
	}
	auto wrap = object_ptr<Ui::SlideWrap<Ui::SettingsButton>>(
		_top,
		object_ptr<Ui::SettingsButton>(
			_top,
			tr::lng_story_post_button(),
			st::infoSharedMediaButton));
	const auto post = wrap.data()->entity();
	post->addClickHandler([=] {
		::Media::Stories::PostStory(
			_controller->parentController(),
			_peer);
	});
	object_ptr<Profile::FloatingIcon>(
		post,
		st::infoIconMediaStories,
		st::infoSharedMediaButtonIconPosition)->show();
	return wrap;
}

object_ptr<Ui::SlideWrap<>> InnerWidget::makeArchiveButton() {
	Expects(_top != nullptr);

	const auto stories = &_peer->owner().stories();

	constexpr auto kArchive = Data::kStoriesAlbumIdArchive;
	if (!stories->albumIdsCountKnown(_peer->id, kArchive)) {
		stories->albumIdsLoadMore(_peer->id, kArchive);
	}

	auto count = rpl::single(
		rpl::empty
	) | rpl::then(
		stories->albumIdsChanged(
		) | rpl::filter(
			rpl::mappers::_1 == Data::StoryAlbumIdsKey{ _peer->id, kArchive }
		) | rpl::to_empty
	) | rpl::map([=] {
		return stories->albumIdsCount(_peer->id, kArchive);
	}) | rpl::start_spawning(_top->lifetime());

	auto wrap = object_ptr<Ui::SlideWrap<Ui::SettingsButton>>(
		_top,
		object_ptr<Ui::SettingsButton>(
			_top,
			tr::lng_stories_archive_button(),
			st::infoSharedMediaButton));
	const auto archiveWrap = wrap.data();
	archiveWrap->setDuration(
		st::infoSlideDuration
	)->toggleOn(rpl::duplicate(count) | rpl::map(rpl::mappers::_1 > 0));

	const auto archive = archiveWrap->entity();
	archive->addClickHandler([=] {
		_controller->showSection(Make(_peer, kArchive));
	});
	auto label = rpl::duplicate(
		count
	) | rpl::filter(
		rpl::mappers::_1 > 0
	) | rpl::map([=](int count) {
		return (count > 0) ? QString::number(count) : QString();
	});
	::Settings::CreateRightLabel(
		archive,
		std::move(label),
		st::infoSharedMediaButton,
		tr::lng_stories_archive_button());
	object_ptr<Profile::FloatingIcon>(
		archive,
		st::infoIconMediaStoriesArchive,
		st::infoSharedMediaButtonIconPosition)->show();
	return wrap;
}

object_ptr<Ui::SlideWrap<>> InnerWidget::makeRecentButton() {
	Expects(_top != nullptr);

	auto wrap = object_ptr<Ui::SlideWrap<Ui::SettingsButton>>(
		_top,
		object_ptr<Ui::SettingsButton>(
			_top,
			tr::lng_stories_recent_button(),
			st::infoSharedMediaButton));
	const auto recentWrap = wrap.data();

	using namespace Dialogs::Stories;
	auto last = LastForPeer(
		_peer
	) | rpl::map([=](Content &&content) {
		for (auto &element : content.elements) {
			element.unreadCount = 0;
		}
		return std::move(content);
	}) | rpl::start_spawning(recentWrap->lifetime());
	const auto recent = recentWrap->entity();
	const auto thumbs = Ui::CreateChild<List>(
		recent,
		st::dialogsStoriesListMine,
		rpl::duplicate(last) | rpl::filter([](const Content &content) {
			return !content.elements.empty();
		}));
	thumbs->show();
	rpl::combine(
		recent->sizeValue(),
		rpl::duplicate(last)
	) | rpl::on_next([=](QSize size, const Content &content) {
		if (content.elements.empty()) {
			return;
		}
		const auto &small = st::dialogsStories;
		const auto height = small.photo + 2 * small.photoTop;
		const auto top = (size.height() - height) / 2;
		const auto right = st::settingsButtonRightSkip
			- small.left
			- small.photoLeft;
		const auto left = size.width() - right;
		thumbs->setLayoutConstraints({ left, top }, style::al_right);
	}, thumbs->lifetime());
	thumbs->setAttribute(Qt::WA_TransparentForMouseEvents);
	recent->addClickHandler([=] {
		_controller->parentController()->openPeerStories(_peer->id);
	});
	object_ptr<Profile::FloatingIcon>(
		recent,
		st::infoIconMediaStoriesRecent,
		st::infoSharedMediaButtonIconPosition)->show();
	recentWrap->toggleOn(rpl::duplicate(
		last
	) | rpl::map([](const Content &content) {
		return !content.elements.empty();
	}));
	return wrap;
}

object_ptr<Ui::SlideWrap<>> InnerWidget::makeGiftsButton() {
	Expects(_top != nullptr);

	const auto user = _peer->asUser();
	Assert(user != nullptr);

	auto count = Profile::PeerGiftsCountValue(
		user
	) | rpl::start_spawning(_top->lifetime());

	auto wrap = object_ptr<Ui::SlideWrap<Ui::SettingsButton>>(
		_top,
		object_ptr<Ui::SettingsButton>(
			_top,
			tr::lng_peer_gifts_title(),
			st::infoSharedMediaButton));
	const auto giftsWrap = wrap.data();
	giftsWrap->setDuration(
		st::infoSlideDuration
	)->toggleOn(rpl::duplicate(count) | rpl::map(rpl::mappers::_1 > 0));

	const auto gifts = giftsWrap->entity();
	gifts->addClickHandler([=] {
		_controller->showSection(PeerGifts::Make(_peer));
	});
	auto label = rpl::duplicate(
		count
	) | rpl::filter(
		rpl::mappers::_1 > 0
	) | rpl::map([=](int count) {
		return (count > 0) ? QString::number(count) : QString();
	});
	::Settings::CreateRightLabel(
		gifts,
		std::move(label),
		st::infoSharedMediaButton,
		tr::lng_stories_archive_button());
	object_ptr<Profile::FloatingIcon>(
		gifts,
		st::infoIconMediaGifts,
		st::infoSharedMediaButtonIconPosition)->show();
	return wrap;
}

bool InnerWidget::hasFlexibleTopBar() const {
	return (_controller->key().storiesAlbumId() != Stories::ArchiveId()
		&& _controller->key().storiesPeer()
		&& _controller->key().storiesPeer()->isSelf());
}

base::weak_qptr<Ui::RpWidget> InnerWidget::createPinnedToTop(
		not_null<Ui::RpWidget*> parent) {
	if (!hasFlexibleTopBar()) {
		return nullptr;
	}

	const auto ownProfile = _myProfile
		&& (Core::Telega::UseTelegramStyle() || Core::Telega::UseMaterial3Style());
	if (ownProfile) {
		_backToggles = !(Core::Telega::UseMaterial3Style()
			&& _isStackBottom && _controller->wrap() == Wrap::Layer);
	}
	const auto content = Ui::CreateChild<Profile::TopBar>(
		parent,
		Profile::TopBar::Descriptor{
			.controller = _controller->parentController(),
			.key = _controller->key(),
			.wrap = _controller->wrapValue(),
			.source = Profile::TopBar::Source::Stories,
			.peer = _peer,
			.backToggles = _backToggles.value(),
			.showFinished = _showFinished.events(),
			.showSavedMusic = [controller = _controller, peer = _peer] {
				controller->showSection(Info::Saved::MakeMusic(peer));
			},
		});
	content->backRequest() | rpl::on_next([=] {
		if (ownProfile && _isStackBottom && _controller->wrap() == Wrap::Layer) {
			_controller->parentController()->hideSpecialLayer();
		} else {
			_backClicks.fire({});
		}
	}, content->lifetime());
	return base::make_weak(not_null<Ui::RpWidget*>{ content });
}

base::weak_qptr<Ui::RpWidget> InnerWidget::createPinnedToBottom(
		not_null<Ui::RpWidget*> parent) {
	return nullptr;
}

void InnerWidget::enableBackButton() {
	_backToggles.force_assign(true);
}

void InnerWidget::showFinished() {
	_showFinished.fire({});

	const auto window = _controller->parentController();
	window->checkHighlightControl(u"my-profile/posts"_q, _albumsWrap);
	if (window->highlightControlId() == u"my-profile/posts/add-album"_q) {
		window->setHighlightControlId(QString());
		if (_albumsWrap) {
			::Settings::HighlightWidget(_albumsWrap);
		}
		_controller->uiShow()->show(Box(
			NewAlbumBox,
			_controller,
			_peer,
			StoryId(),
			[=](Data::StoryAlbum album) { albumAdded(album); }));
	}
}

void InnerWidget::finalizeTop(bool addAlbumsSkip) {
	const auto addPossibleAlbums = !_addingToAlbumId
		&& (_albumId.current() != Data::kStoriesAlbumIdArchive);
	if (addPossibleAlbums) {
		if (addAlbumsSkip) {
			Ui::AddSkip(_top);
		}
		setupAlbums();
	}
	_top->resizeToWidth(width());

	_top->heightValue(
	) | rpl::on_next([=] {
		refreshHeight();
	}, _top->lifetime());
}

void InnerWidget::createAboutArchive() {
	startTop();

	_top->add(object_ptr<Ui::DividerLabel>(
		_top,
		object_ptr<Ui::FlatLabel>(
			_top,
			(_peer->isChannel()
				? tr::lng_stories_channel_archive_about
				: tr::lng_stories_archive_about)(),
			st::infoStoriesAboutArchive),
		st::infoStoriesAboutArchivePadding));

	finalizeTop();
}

void InnerWidget::visibleTopBottomUpdated(
		int visibleTop,
		int visibleBottom) {
	_visibleRange = { visibleTop, visibleBottom };
	if (_profileMedia) {
		const auto top = _profileMedia->widget()->y();
		_profileMedia->setVisibleRegion(visibleTop - top, visibleBottom - top);
	} else {
		setChildVisibleTopBottom(_list, visibleTop, visibleBottom);
	}
}

bool InnerWidget::showInternal(not_null<Memento*> memento) {
	if (memento->section().type() == Section::Type::Stories) {
		restoreState(memento);
		return true;
	}
	return false;
}

void InnerWidget::setupList() {
	Expects(!_list);

	_list = object_ptr<Media::ListWidget>(
		this,
		_controller);
	const auto raw = _list.data();
	if (Core::Telega::UseWindows11Style() && _myProfile) {
		raw->setProfileStoriesGrid();
	}
	const auto albumId = _albumId.current();
	if (albumId && albumId != Data::kStoriesAlbumIdArchive) {
		raw->setReorderDescriptor({
			// .filter = [=](HistoryItem *item) {
			// 	const auto stories = &_peer->owner().stories();
			// 	const auto &albumIds = stories->albumIds(_peer->id, albumId);
			// 	const auto storyId = StoryIdFromMsgId(item->id);
			// 	return !ranges::contains(albumIds.pinnedToTop, storyId);
			// },
			.save = [=](
					int oldPosition,
					int newPosition,
					Fn<void()> done,
					Fn<void()> fail) {
				_peer->owner().stories().albumReorderStories(
					_peer,
					albumId,
					oldPosition,
					newPosition,
					done,
					fail);
			}
		});
	}

	using namespace rpl::mappers;
	raw->scrollToRequests(
	) | rpl::map([=](int to) {
		return Ui::ScrollToRequest {
			raw->y() + to,
			-1
		};
	}) | rpl::start_to_stream(_scrollToRequests, raw->lifetime());
	if (!_profileMedia) {
		_selectedLists.fire(raw->selectedListValue());
	}
	_listTops.fire(raw->topValue());

	raw->setVisible(!_profileMedia);

	Ui::PostponeCall(crl::guard(this, [=] {
		visibleTopBottomUpdated(_visibleRange.top, _visibleRange.bottom);
	}));
}

void InnerWidget::setupEmpty() {
	_list->resizeToWidth(width());

	const auto stories = &_controller->session().data().stories();
	const auto key = Data::StoryAlbumIdsKey{ _peer->id, _albumId.current() };
	rpl::combine(
		rpl::single(
			rpl::empty
		) | rpl::then(
			stories->albumIdsChanged() | rpl::filter(
				rpl::mappers::_1 == key
			) | rpl::to_empty
		),
		_list->heightValue()
	) | rpl::on_next([=](auto, int listHeight) {
		const auto padding = st::infoMediaMargin;
		if (const auto raw = _empty.release()) {
			raw->hide();
			raw->deleteLater();
		}
		_emptyLoading = false;
		if (listHeight <= padding.bottom() + padding.top()) {
			refreshEmpty();
		} else {
			_albumEmpty = false;
		}
		refreshHeight();
	}, _list->lifetime());
}

void InnerWidget::refreshEmpty() {
	const auto albumId = _albumId.current();
	const auto stories = &_controller->session().data().stories();
	const auto knownEmpty = stories->albumIdsCountKnown(_peer->id, albumId);
	const auto albumCanAdd = knownEmpty
		&& albumId
		&& (albumId != Data::kStoriesAlbumIdArchive)
		&& _peer->canEditStories();
	_albumEmpty = albumCanAdd || (albumId == Data::kStoriesAlbumIdSaved);
	if (albumCanAdd) {
		auto empty = object_ptr<Ui::VerticalLayout>(this);
		empty->add(
			object_ptr<Ui::FlatLabel>(
				empty.get(),
				tr::lng_stories_album_empty_title(),
				st::collectionEmptyTitle),
			st::collectionEmptyTitleMargin,
			style::al_top);
		empty->add(
			object_ptr<Ui::FlatLabel>(
				empty.get(),
				tr::lng_stories_album_empty_text(),
				st::collectionEmptyText),
			st::collectionEmptyTextMargin,
			style::al_top);

		const auto button = empty->add(
			object_ptr<Ui::RoundButton>(
				empty.get(),
				rpl::single(QString()),
				st::collectionEmptyButton),
			st::collectionEmptyAddMargin,
			style::al_top);
		button->setText(tr::lng_stories_album_add_button(
		) | rpl::map([](const QString &text) {
			return Ui::Text::IconEmoji(&st::collectionAddIcon).append(text);
		}));
		button->setClickedCallback([=] {
			editAlbumStories(albumId);
		});
		empty->show();
		_empty = std::move(empty);
	} else {
		_empty = object_ptr<Ui::FlatLabel>(
			this,
			(!knownEmpty
				? tr::lng_contacts_loading(tr::marked)
				: _peer->isSelf()
				? tr::lng_stories_empty(tr::rich)
				: tr::lng_stories_empty_channel(tr::rich)),
			st::giftListAbout);
		_empty->show();
	}
	_emptyLoading = !albumCanAdd && !knownEmpty;
	if (_profileMedia) {
		_empty->hide();
	}
	resizeToWidth(width());
}

void InnerWidget::refreshAlbumsTabs() {
	Expects(!_addingToAlbumId);
	Expects(_albumsWrap != nullptr);

	const auto has = _peer->canEditStories()
		&& _peer->owner().stories().albumIdsCount(
			_peer->id,
			Data::kStoriesAlbumIdArchive);
	if (_albums.empty() && !has) {
		if (base::take(_albumsTabs)) {
			resizeToWidth(width());
		}
		return;
	}
	auto tabs = std::vector<Ui::SubTabs::Tab>();
	auto selected = QString();
	if (!_albums.empty()) {
		tabs.push_back({
			.id = u"all"_q,
			.text = tr::lng_stories_album_all(
				tr::now,
				tr::marked),
		});
		for (const auto &album : _albums) {
			auto title = TextWithEntities();
			title.append(album.title);
			tabs.push_back({
				.id = QString::number(album.id),
				.text = std::move(title),
			});
			if (_albumId.current() == album.id) {
				selected = tabs.back().id;
			}
		}
		if (selected.isEmpty()) {
			selected = tabs.front().id;
		}
	}
	if (has) {
		tabs.push_back({
			.id = u"add"_q,
			.text = { u"+ "_q + tr::lng_stories_album_add(tr::now) },
		});
	}
	if (!_albumsTabs) {
		const auto tabsCount = tabs.size();
		_albumsTabs = std::make_unique<Ui::SubTabs>(
			_albumsWrap,
			st::collectionSubTabs,
			Ui::SubTabs::Options{
				.selected = selected,
				.centered = true,
			},
			std::move(tabs));
		_albumsTabs->setPinnedInterval(0, 1);
		if (has) {
			_albumsTabs->setPinnedInterval(tabsCount - 1, tabsCount);
		}
		_albumsTabs->show();

		const auto padding = st::giftBoxPadding;
		_albumsWrap->resize(
			_albumsWrap->width(),
			padding.top() + _albumsTabs->height() + padding.top());
		_albumsWrap->widthValue() | rpl::on_next([=](int width) {
			_albumsTabs->resizeToWidth(width);
		}, _albumsTabs->lifetime());
		_albumsTabs->move(0, padding.top());

		_albumsTabs->activated(
		) | rpl::on_next([=](const QString &id) {
			if (id == u"add"_q) {
				const auto added = [=](Data::StoryAlbum album) {
					albumAdded(album);
				};
				_controller->uiShow()->show(Box(
					NewAlbumBox,
					_controller,
					_peer,
					StoryId(),
					added));
			} else {
				_albumIdChanges.fire((id == u"all"_q) ? 0 : id.toInt());
			}
		}, _albumsTabs->lifetime());

		_albumsTabs->contextMenuRequests(
		) | rpl::on_next([=](const QString &id) {
			if (id == u"add"_q || id == u"all"_q) {
				return;
			}
			showMenuForAlbum(id.toInt());
		}, _albumsTabs->lifetime());

		using ReorderUpdate = Ui::SubTabsReorderUpdate;
		_albumsTabs->reorderUpdates(
		) | rpl::on_next([=](const ReorderUpdate &update) {
			if (update.state == ReorderUpdate::State::Applied) {
				reorderAlbumsLocally(update);
			}
		}, _albumsTabs->lifetime());
	} else {
		const auto tabsCount = tabs.size();
		_albumsTabs->setTabs(std::move(tabs));
		_albumsTabs->clearPinnedIntervals();
		_albumsTabs->setPinnedInterval(0, 1);
		if (has) {
			_albumsTabs->setPinnedInterval(tabsCount - 1, tabsCount);
		}
		if (!selected.isEmpty()) {
			_albumsTabs->setActiveTab(selected);
		}
	}
	resizeToWidth(width());
}

void InnerWidget::showMenuForAlbum(int id) {
	Expects(id > 0);

	if (_menu || _addingToAlbumId) {
		return;
	}
	_menu = base::make_unique_q<Ui::PopupMenu>(this, st::popupMenuWithIcons);
	const auto addAction = Ui::Menu::CreateAddActionCallback(_menu);

	if (_albumsTabs && _albumsTabs->reorderEnabled()) {
		addAction(
			tr::lng_gift_collection_reorder_exit(tr::now),
			[=] {
				flushAlbumReorder();
				_albumsTabs->setReorderEnabled(false);
			},
			&st::menuIconReorder);
		_menu->popup(QCursor::pos());
		return;
	}

	if (_peer->canEditStories()) {
		addAction(tr::lng_stories_album_add_button(tr::now), [=] {
			editAlbumStories(id);
		}, &st::menuIconStoriesSave);
	}
	if (const auto username = _peer->username(); !username.isEmpty()) {
		addAction(tr::lng_stories_album_share(tr::now), [=] {
			shareAlbumLink(username, id);
		}, &st::menuIconShare);
	}
	if (_peer->canEditStories()) {
		addAction(tr::lng_stories_album_edit(tr::now), [=] {
			editAlbumName(id);
		}, &st::menuIconEdit);
		if (_albumsTabs) {
			addAction(
				tr::lng_gift_collection_reorder(tr::now),
				[=] { _albumsTabs->setReorderEnabled(true); },
				&st::menuIconReorder);
		}
		addAction({
			.text = tr::lng_stories_album_delete(tr::now),
			.handler = [=] { confirmDeleteAlbum(id); },
			.icon = &st::menuIconDeleteAttention,
			.isAttention = true,
		});
	}
	if (_menu->empty()) {
		_menu = nullptr;
	} else {
		_menu->popup(QCursor::pos());
	}
}

rpl::producer<int> InnerWidget::albumIdChanges() const {
	return _albumIdChanges.events();
}

rpl::producer<Data::StoryAlbumUpdate> InnerWidget::changes() const {
	return _albumChanges.value();
}

void InnerWidget::reload() {
	auto old = std::exchange(_list, object_ptr<Media::ListWidget>(nullptr));
	setupList();
	setupEmpty();
	old.destroy();

	resizeToWidth(width());
}

void InnerWidget::editAlbumStories(int id) {
	const auto weak = base::make_weak(this);
	auto box = Box<EditAlbumBox>(_controller, _peer, crl::guard(this, [=] {
		if (_albumId.current() == id) {
			reload();
		}
	}), id);

	_controller->uiShow()->show(std::move(box));
}

void InnerWidget::shareAlbumLink(const QString &username, int id) {
	const auto url = _controller->session().createInternalLinkFull(
		username + u"/a/"_q + QString::number(id));
	FastShareLink(_controller->parentController(), url);
}

void InnerWidget::editAlbumName(int id) {
	const auto done = [=](QString name) {
		albumRenamed(id, name);
	};
	const auto i = ranges::find(_albums, id, &Data::StoryAlbum::id);
	if (i == end(_albums)) {
		return;
	}
	_controller->uiShow()->show(Box(
		EditAlbumNameBox,
		_controller->parentController(),
		_peer,
		id,
		i->title,
		done));
}

void InnerWidget::confirmDeleteAlbum(int id) {
	const auto done = [=](Fn<void()> close) {
		albumRemoved(id);

		const auto stories = &_controller->session().data().stories();
		stories->albumDelete(_peer, id);

		close();
	};
	_controller->uiShow()->show(Ui::MakeConfirmBox({
		.text = tr::lng_stories_album_delete_sure(),
		.confirmed = crl::guard(this, done),
		.confirmText = tr::lng_stories_album_delete_button(),
		.confirmStyle = &st::attentionBoxButton,
	}));
}

void InnerWidget::albumAdded(Data::StoryAlbum result) {
	Expects(ranges::contains(_albums, result.id, &Data::StoryAlbum::id));

	_albumIdChanges.fire_copy(result.id);
}

void InnerWidget::albumRenamed(int id, QString name) {
	const auto i = ranges::find(_albums, id, &Data::StoryAlbum::id);
	if (i != end(_albums)) {
		i->title = name;
		refreshAlbumsTabs();
	}
}

void InnerWidget::albumRemoved(int id) {
	auto now = _albumId.current();
	if (now == id) {
		_albumIdChanges.fire_copy(0);
	}
	const auto i = ranges::find(_albums, id, &Data::StoryAlbum::id);
	if (i != end(_albums)) {
		_albums.erase(i);
		refreshAlbumsTabs();
	}
}

void InnerWidget::saveState(not_null<Memento*> memento) {
	_list->saveState(&memento->media());
}

void InnerWidget::restoreState(not_null<Memento*> memento) {
	_list->restoreState(&memento->media());
}

rpl::producer<SelectedItems> InnerWidget::selectedListValue() const {
	auto initial = _profileMedia
		? _profileMedia->topBarBindings().selectedItems
		: _list->selectedListValue();
	return _selectedLists.events_starting_with(
		initial ? std::move(initial) : rpl::single(SelectedItems())
	) | rpl::flatten_latest();
}

void InnerWidget::selectionAction(SelectionAction action) {
	if (_profileMedia) {
		if (const auto callback = _profileMedia->topBarBindings().selectionAction) {
			callback(action);
		}
	} else {
		_list->selectionAction(action);
	}
}

int InnerWidget::resizeGetHeight(int newWidth) {
	if (!newWidth) {
		return 0;
	}
	_inResize = true;
	auto guard = gsl::finally([this] { _inResize = false; });

	if (_top) {
		_top->resizeToWidth(newWidth);
	}
	if (_list) {
		const auto inset = (Core::Telega::UseWindows11Style() && _myProfile)
			? style::ConvertScale(24)
			: 0;
		_list->resizeToWidth(std::max(1, newWidth - 2 * inset));
	}
	if (_profileMedia) {
		_profileMedia->resizeToWidth(newWidth);
	}
	if (const auto empty = _empty.get()) {
		const auto margin = st::giftListAboutMargin;
		empty->resizeToWidth(newWidth - margin.left() - margin.right());
	}

	return recountHeight();
}

void InnerWidget::refreshHeight() {
	if (_inResize) {
		return;
	}
	resize(width(), recountHeight());
}

int InnerWidget::recountHeight() {
	auto top = 0;
	if (_top) {
		_top->moveToLeft(0, top);
		top += _top->heightNoMargins() - st::lineWidth;
	}
	if (_profileMedia) {
		const auto widget = _profileMedia->widget();
		widget->moveToLeft(0, top);
		return top + widget->heightNoMargins();
	}
	auto listHeight = 0;
	if (_list) {
		_list->moveToLeft(std::max(0, (width() - _list->width()) / 2), top);
		listHeight = _list->heightNoMargins();
		top += listHeight;
	}
	if (const auto empty = _empty.get()) {
		const auto margin = st::giftListAboutMargin;
		empty->moveToLeft(margin.left(), top + margin.top());
		top += margin.top() + empty->height() + margin.bottom();
	}
	if (_emptyLoading) {
		top = std::max(top, _lastNonLoadingHeight);
	} else {
		_lastNonLoadingHeight = top;
	}
	return top;
}

void InnerWidget::setScrollHeightValue(rpl::producer<int> value) {
}

rpl::producer<Ui::ScrollToRequest> InnerWidget::scrollToRequests() const {
	return _scrollToRequests.events();
}

void InnerWidget::reorderAlbumsLocally(
		const Ui::SubTabsReorderUpdate &update) {
	if (!_albumsTabs || !_peer->canEditStories()) {
		return;
	}

	const auto albumId = update.id.toInt();
	if (albumId <= 0) {
		return;
	}

	const auto it = ranges::find(
		_albums,
		albumId,
		&Data::StoryAlbum::id);
	if (it == _albums.end()) {
		return;
	}

	const auto album = *it;
	_albums.erase(it);

	const auto newPos = std::max(
		0,
		std::min(update.newPosition - 1, int(_albums.size())));
	_albums.insert(_albums.begin() + newPos, album);

	_pendingAlbumReorder = true;
}

void InnerWidget::flushAlbumReorder() {
	if (!_pendingAlbumReorder || !_peer->canEditStories()) {
		return;
	}

	if (_reorderRequestId) {
		_api->request(_reorderRequestId).cancel();
		_reorderRequestId = 0;
	}

	auto order = QVector<MTPint>();
	for (const auto &album : _albums) {
		order.push_back(MTP_int(album.id));
	}

	_reorderRequestId = _api->request(MTPstories_ReorderAlbums(
		_peer->input(),
		MTP_vector<MTPint>(order)
	)).done([=] {
		_reorderRequestId = 0;
	}).fail([=, show = _controller->uiShow()](const MTP::Error &error) {
		_reorderRequestId = 0;
	}).send();

	_pendingAlbumReorder = false;
}

} // namespace Info::Stories
