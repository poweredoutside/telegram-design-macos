#include "api/api_telega_moderation.h"

#include "telega_complaints.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEventLoop>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMimeDatabase>
#include <QtCore/QTemporaryFile>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtNetwork/QHttpMultiPart>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkProxyFactory>

#include <map>

namespace Api::TelegaModeration {
namespace {

constexpr auto kLimit = 1024 * 1024;
constexpr auto kPageSize = 30;
constexpr auto kRepository = "poweredoutside/telega-complaints";
constexpr auto kIssues = "/repos/poweredoutside/telega-complaints/issues";
constexpr auto kPrefix = "Telega complaint: ";
constexpr auto kMarks = std::array{ "scam", "impersonation", "spam", "clear" };
constexpr auto kReasons = std::array{ "scam", "impersonation", "spam", "harassment", "other" };

struct Response {
	int status = 0;
	QByteArray bytes;
	QByteArray mime;
};

class SystemProxyFactory final : public QNetworkProxyFactory {
public:
	QList<QNetworkProxy> queryProxy(const QNetworkProxyQuery &query) override {
		return QNetworkProxyFactory::systemProxyForQuery(query);
	}

};

QUrl Service(const QString &path) {
	return QUrl(QString::fromLatin1(TELEGA_COMPLAINTS_URL) + path);
}

Response Request(
		QUrl url,
		const QByteArray &token = {},
		QByteArray body = {},
		QHttpMultiPart *multipart = nullptr,
		int limit = kLimit) {
	if (url.scheme() != u"https"_q || url.host().isEmpty()) {
		return {};
	}
	auto manager = QNetworkAccessManager();
	manager.setProxyFactory(new SystemProxyFactory());
	auto request = QNetworkRequest(url);
	request.setTransferTimeout(multipart ? 25000 : 15000);
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
		QNetworkRequest::ManualRedirectPolicy);
	request.setRawHeader("Accept", "application/json");
	request.setRawHeader("User-Agent", "Telega-Desktop");
	if (!token.isEmpty()) {
		request.setRawHeader("Authorization", "Bearer " + token);
	}
	if (!body.isEmpty()) {
		request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
	}
	const auto reply = multipart
		? manager.post(request, multipart)
		: body.isEmpty() ? manager.get(request) : manager.post(request, body);
	reply->setReadBufferSize(limit + 1);
	auto loop = QEventLoop();
	QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
	QObject::connect(reply, &QNetworkReply::readyRead, &loop, [=] {
		if (reply->bytesAvailable() > limit) {
			reply->abort();
		}
	});
	QTimer::singleShot(35000, &loop, [=] { reply->abort(); });
	loop.exec();
	const auto status = reply->attribute(
		QNetworkRequest::HttpStatusCodeAttribute).toInt();
	if (reply->bytesAvailable() > limit) {
		return {};
	}
	if (reply->error() != QNetworkReply::NoError && status < 400) {
		return { -int(reply->error()), {}, {} };
	}
	return { status, reply->readAll(), reply->rawHeader("Content-Type") };
}

QUrl GitHub(const QString &path) {
	return QUrl(u"https://api.github.com"_q + path);
}

Response GitHubRequest(
		const QByteArray &token,
		const QString &path,
		const QJsonObject &body = {}) {
	return Request(GitHub(path), token, body.isEmpty() ? QByteArray()
		: QJsonDocument(body).toJson(QJsonDocument::Compact));
}

int RequirePrivate(const QByteArray &token) {
	if (token.isEmpty()) {
		return 401;
	}
	const auto reply = GitHubRequest(token, u"/repos/"_q + QString::fromLatin1(kRepository));
	const auto repo = QJsonDocument::fromJson(reply.bytes).object();
	return (reply.status != 200) ? reply.status
		: (repo.value(u"private"_q).toBool()
			&& repo.value(u"full_name"_q).toString().compare(
				QString::fromLatin1(kRepository), Qt::CaseInsensitive) == 0)
		? 200 : 403;
}

qint64 ReportPeer(const QJsonObject &issue) {
	const auto title = issue.value(u"title"_q).toString();
	const auto prefix = QString::fromLatin1(kPrefix);
	if (issue.contains(u"pull_request"_q) || !title.startsWith(prefix)
		|| issue.value(u"user"_q).toObject().value(u"login"_q)
			!= u"poweredoutside-telega-complaints[bot]"_q) {
		return 0;
	}
	const auto key = title.mid(prefix.size());
	const auto id = key.toLongLong();
	return (id > 0 && NormalizeId(id) && key == QString::number(id)) ? id : 0;
}

bool DecisionLabel(const QString &name) {
	return std::any_of(kMarks.begin(), kMarks.end(), [&](const char *mark) {
		return name == u"telega:"_q + QString::fromLatin1(mark);
	});
}

int Mutate(const QByteArray &token, const QString &query,
		const QString &operation, QJsonObject input) {
	const auto reply = GitHubRequest(token, u"/graphql"_q, {
		{ u"query"_q, query },
		{ u"variables"_q, QJsonObject{ { u"input"_q, std::move(input) } } },
	});
	if (reply.status != 200) {
		return reply.status;
	}
	const auto object = QJsonDocument::fromJson(reply.bytes).object();
	const auto errors = object.value(u"errors"_q).toArray();
	if (!errors.isEmpty()) {
		return errors.first().toObject().value(u"type"_q) == u"FORBIDDEN"_q ? 403 : 422;
	}
	const auto issue = object.value(u"data"_q).toObject()
		.value(operation).toObject().value(u"issue"_q).toObject();
	return (issue.value(u"state"_q) == u"CLOSED"_q) ? 200 : 422;
}

int SaveDecision(const QByteArray &token, qint64 peer, Mark mark) {
	const auto issues = QString::fromLatin1(kIssues);
	const auto title = u"Telega moderation: %1"_q.arg(peer);
	const auto search = u"repo:%1 is:issue in:title \"%2\""_q
		.arg(QString::fromLatin1(kRepository), title);
	const auto response = GitHubRequest(token, u"/search/issues?q="_q
		+ QString::fromLatin1(QUrl::toPercentEncoding(search))
		+ u"&sort=created&order=desc&per_page=30"_q);
	if (response.status != 200) {
		return response.status;
	}
	const auto matches = QJsonDocument::fromJson(response.bytes).object();
	if (matches.value(u"incomplete_results"_q).toBool()
		|| !matches.value(u"items"_q).isArray()) {
		return 422;
	}
	auto decision = QJsonObject();
	for (const auto &item : matches.value(u"items"_q).toArray()) {
		const auto issue = item.toObject();
		if (!issue.contains(u"pull_request"_q) && issue.value(u"title"_q) == title) {
			decision = issue;
			break;
		}
	}
	if (decision.isEmpty()) {
		const auto created = GitHubRequest(token, issues, {
			{ u"title"_q, title },
			{ u"body"_q, u"Telega moderation decision. Peer ID: %1"_q.arg(peer) },
		});
		if (created.status != 201) {
			return (created.status == 200) ? 422 : created.status;
		}
		decision = QJsonDocument::fromJson(created.bytes).object();
	}
	const auto number = decision.value(u"number"_q).toInt();
	const auto node = decision.value(u"node_id"_q).toString();
	if (!number || node.isEmpty() || !decision.value(u"labels"_q).isArray()) {
		return 422;
	}
	auto labels = QJsonArray();
	for (const auto &item : decision.value(u"labels"_q).toArray()) {
		const auto label = item.toObject();
		if (!DecisionLabel(label.value(u"name"_q).toString())) {
			labels.append(label.value(u"node_id"_q));
		}
	}
	const auto name = u"telega:"_q + QString::fromLatin1(kMarks[int(mark)]);
	const auto label = GitHubRequest(token,
		u"/repos/"_q + QString::fromLatin1(kRepository) + u"/labels/"_q
		+ QString::fromLatin1(QUrl::toPercentEncoding(name)));
	if (label.status != 200) {
		return label.status;
	}
	const auto labelId = QJsonDocument::fromJson(label.bytes).object()
		.value(u"node_id"_q).toString();
	if (labelId.isEmpty()) {
		return 422;
	}
	labels.append(labelId);
	const auto saved = Mutate(token,
		u"mutation($input:UpdateIssueInput!){updateIssue(input:$input){issue{state}}}"_q,
		u"updateIssue"_q, {
			{ u"id"_q, node },
			{ u"labelIds"_q, labels },
			{ u"state"_q, u"CLOSED"_q },
		});
	if (saved != 200) {
		return saved;
	}
	const auto check = GitHubRequest(token, issues + u"/%1"_q.arg(number));
	if (check.status != 200) {
		return check.status;
	}
	const auto object = QJsonDocument::fromJson(check.bytes).object();
	auto decisionLabels = 0;
	auto found = false;
	for (const auto &item : object.value(u"labels"_q).toArray()) {
		const auto value = item.toObject().value(u"name"_q).toString();
		decisionLabels += int(DecisionLabel(value));
		found |= (value == name);
	}
	return (found && decisionLabels == 1 && object.value(u"state"_q) == u"closed"_q)
		? 200 : 422;
}

template <typename Work, typename Done>
void Run(not_null<QObject*> context, Work work, Done done) {
	const auto weak = QPointer<QObject>(context.get());
	crl::async([=] {
		auto result = work();
		crl::on_main([=, result = std::move(result)]() mutable {
			if (weak) {
				done(std::move(result));
			}
		});
	});
}

std::optional<Mark> ReadMark(qint64 peer) {
	const auto result = Request(
		Service(u"/status/%1"_q.arg(peer)), {}, {}, nullptr, 4096);
	if (result.status != 200) {
		return std::nullopt;
	}
	const auto object = QJsonDocument::fromJson(result.bytes).object();
	if (!object.contains(u"status"_q)) {
		return std::nullopt;
	}
	const auto value = object.value(u"status"_q).toString();
	const auto i = std::find_if(kMarks.begin(), kMarks.end(), [&](const char *mark) {
		return value == QString::fromLatin1(mark);
	});
	return (i == kMarks.end()) ? Mark::Clear : Mark(i - kMarks.begin());
}

class StatusStore final : public QObject {
public:
	StatusStore() : QObject(qApp) {
		_clock.start();
		_timer.setSingleShot(true);
		connect(&_timer, &QTimer::timeout, this, [=] { refresh(); });
	}

	Mark current(qint64 peer) const {
		const auto i = _cache.find(peer);
		return (i == end(_cache)) ? Mark::Clear : i->second.mark;
	}

	rpl::producer<qint64> changes() const {
		return _changes.events();
	}

	void track(not_null<QObject*> context, std::vector<qint64> peers) {
		const auto key = context.get();
		if (peers.empty()) {
			_sources.erase(key);
			return;
		}
		auto [i, added] = _sources.try_emplace(key);
		if (added) {
			connect(key, &QObject::destroyed, this, [=] {
				_sources.erase(key);
			});
		} else if (i->second == peers) {
			return;
		}
		i->second = std::move(peers);
		if (!_timer.isActive() || _timer.remainingTime() > 200) {
			_timer.start(200);
		}
	}

private:
	struct Entry {
		Mark mark = Mark::Clear;
		qint64 next = 0;
		bool pending = false;
	};

	void refresh() {
		const auto now = _clock.elapsed();
		for (auto i = _cache.begin(); i != _cache.end();) {
			if (!i->second.pending && i->second.next + 300000 < now) {
				i = _cache.erase(i);
			} else {
				++i;
			}
		}
		if (_sources.empty()) {
			return;
		}
		_timer.start(1000);
		for (const auto &[context, peers] : _sources) {
			for (const auto peer : peers) {
				if (_pending >= 3) {
					return;
				}
				auto &entry = _cache[peer];
				if (entry.pending || entry.next > now) {
					continue;
				}
				entry.pending = true;
				++_pending;
				Run(this, [peer] { return ReadMark(peer); },
					[=](std::optional<Mark> mark) {
						--_pending;
						auto &current = _cache[peer];
						current.pending = false;
						current.next = _clock.elapsed() + 30000;
						if (mark && current.mark != *mark) {
							current.mark = *mark;
							_changes.fire_copy(peer);
						}
						if (!_sources.empty()) {
							_timer.start(0);
						}
					});
			}
		}
	}

	QTimer _timer;
	QElapsedTimer _clock;
	std::map<QObject*, std::vector<qint64>> _sources;
	std::map<qint64, Entry> _cache;
	rpl::event_stream<qint64> _changes;
	int _pending = 0;
};

StatusStore &Statuses() {
	static const auto result = new StatusStore();
	return *result;
}

} // namespace

bool Available() {
	return !QByteArrayView(TELEGA_COMPLAINTS_URL).isEmpty();
}

qint64 PeerKey(PeerId peer) {
	return peer.is<UserId>() ? qint64(peerToUser(peer).bare)
		: peer.is<ChatId>() ? -qint64(peerToChat(peer).bare)
		: peer.is<ChannelId>() ? -qint64(peerToChannel(peer).bare) : 0;
}

QString MarkText(Mark mark) {
	switch (mark) {
	case Mark::Scam: return u"TELEGA · SCAM"_q;
	case Mark::Impersonation: return u"TELEGA · FAKE"_q;
	case Mark::Spam: return u"TELEGA · SPAM"_q;
	case Mark::Clear: return {};
	}
	return {};
}

std::optional<qint64> NormalizeId(qint64 id) {
	if (!id || id == std::numeric_limits<qint64>::min()
		|| (id > 0 && (id & qint64(0x6000000000000000)))) {
		return std::nullopt;
	}
	if (id <= -1000000000000LL) {
		id += 1000000000000LL;
	}
	return id ? std::optional(id) : std::nullopt;
}

Mark CurrentMark(qint64 peer) {
	return Available() ? Statuses().current(peer) : Mark::Clear;
}

rpl::producer<qint64> Changes() {
	return Statuses().changes();
}

void TrackVisible(not_null<QObject*> context, std::vector<qint64> peers) {
	if (Available()) {
		Statuses().track(context, std::move(peers));
	}
}

void Watch(not_null<QObject*> context, qint64 peer, Fn<void(Mark)> update) {
	if (!Available() || !peer) {
		return;
	}
	const auto guard = new QObject(context.get());
	const auto lifetime = std::make_shared<rpl::lifetime>();
	QObject::connect(guard, &QObject::destroyed, [lifetime] {
		lifetime->destroy();
	});
	Statuses().track(guard, { peer });
	Changes() | rpl::filter([=](qint64 changed) {
		return changed == peer;
	}) | rpl::on_next([=](qint64 changed) {
		update(CurrentMark(changed));
	}, *lifetime);
	update(CurrentMark(peer));
}

void Submit(
		not_null<QObject*> context,
		qint64 peer,
		qint64 reporter,
		Reason reason,
		QString comment,
		QStringList photos,
		QStringList videos,
		Fn<void(int, int)> done) {
	Run(context, [=]() -> std::pair<int, int> {
		if (peer <= 0 || reporter <= 0 || peer == reporter || comment.size() > 500
			|| (photos.isEmpty() && videos.isEmpty())
			|| photos.size() > 8 || videos.size() > 2) {
			return { 422, 0 };
		}
		auto multipart = QHttpMultiPart(QHttpMultiPart::FormDataType);
		auto report = QHttpPart();
		report.setRawHeader("Content-Disposition", "form-data; name=\"report\"");
		report.setBody(QJsonDocument(QJsonObject{
			{ u"userId"_q, QString::number(peer) },
			{ u"reporterId"_q, QString::number(reporter) },
			{ u"reason"_q, QString::fromLatin1(kReasons[int(reason)]) },
			{ u"comment"_q, comment.trimmed() },
		}).toJson(QJsonDocument::Compact));
		multipart.append(report);
		auto size = qint64(2048);
		const auto add = [&](const QStringList &paths, bool photo) {
			for (const auto &path : paths) {
				const auto file = new QFile(path, &multipart);
				if (!file->open(QIODevice::ReadOnly) || file->size() <= 0) {
					return 422;
				}
				size += file->size() + 256;
				if (size > 32 * 1024 * 1024
					|| file->size() > (photo ? 8 : 24) * 1024 * 1024) {
					return 413;
				}
				const auto mime = QMimeDatabase().mimeTypeForFile(path).name();
				if (!mime.startsWith(photo ? u"image/"_q : u"video/"_q)) {
					return 415;
				}
				auto part = QHttpPart();
				part.setRawHeader("Content-Type", mime.toLatin1());
				part.setRawHeader("Content-Disposition", photo
					? "form-data; name=\"photo\"; filename=\"evidence\""
					: "form-data; name=\"video\"; filename=\"evidence\"");
				part.setBodyDevice(file);
				multipart.append(part);
			}
			return 200;
		};
		const auto photoStatus = add(photos, true);
		const auto status = (photoStatus == 200) ? add(videos, false) : photoStatus;
		if (status != 200) {
			return { status, 0 };
		}
		const auto result = Request(Service(u"/reports"_q), {}, {}, &multipart, 4096);
		const auto number = QJsonDocument::fromJson(result.bytes).object().value(u"number"_q).toInt();
		return { result.status, number };
	}, [=](std::pair<int, int> result) { done(result.first, result.second); });
}

void List(not_null<QObject*> context, QByteArray token, int page,
		Fn<void(int, Page)> done) {
	Run(context, [=]() -> std::pair<int, Page> {
		const auto status = RequirePrivate(token);
		if (status != 200) {
			return { status, {} };
		}
		const auto result = GitHubRequest(token, QString::fromLatin1(kIssues)
			+ u"?state=all&sort=created&direction=desc&per_page=%1&page=%2"_q.arg(kPageSize).arg(page));
		const auto document = QJsonDocument::fromJson(result.bytes);
		if (result.status != 200 || !document.isArray()) {
			return { result.status == 200 ? 422 : result.status, {} };
		}
		const auto items = document.array();
		auto page = Page{ .hasNext = (items.size() == kPageSize) };
		for (const auto &entry : items) {
			const auto issue = entry.toObject();
			const auto peer = ReportPeer(issue);
			const auto number = issue.value(u"number"_q).toInt();
			if (peer && number > 0) {
				page.reports.push_back({ number, peer,
					issue.value(u"state"_q) == u"closed"_q,
					issue.value(u"body"_q).toString() });
			}
		}
		return { 200, std::move(page) };
	}, [=](std::pair<int, Page> result) { done(result.first, std::move(result.second)); });
}

void Decide(not_null<QObject*> context, QByteArray token, qint64 peer,
		std::optional<Mark> mark, std::optional<Report> report, Fn<void(int)> done) {
	Run(context, [=] {
		const auto status = RequirePrivate(token);
		if (status != 200) {
			return status;
		}
		auto issueId = QString();
		if (report) {
			const auto response = GitHubRequest(token,
				QString::fromLatin1(kIssues) + u"/%1"_q.arg(report->number));
			if (response.status != 200) {
				return response.status;
			}
			const auto issue = QJsonDocument::fromJson(response.bytes).object();
			if (ReportPeer(issue) != peer || peer != report->peer) {
				return 422;
			}
			if (issue.value(u"state"_q) == u"closed"_q) {
				return 200;
			}
			issueId = issue.value(u"node_id"_q).toString();
			if (issueId.isEmpty()) {
				return 422;
			}
		}
		if (mark) {
			const auto saved = SaveDecision(token, peer, *mark);
			if (saved != 200) {
				return saved;
			}
		}
		return issueId.isEmpty() ? 200 : Mutate(token,
			u"mutation($input:CloseIssueInput!){closeIssue(input:$input){issue{state}}}"_q,
			u"closeIssue"_q, {
				{ u"issueId"_q, issueId },
				{ u"stateReason"_q, mark ? u"COMPLETED"_q : u"NOT_PLANNED"_q },
			});
	}, [=](int status) { done(status); });
}

void Evidence(not_null<QObject*> context, QByteArray token, int issue, int index,
		Fn<void(QString)> done) {
	Run(context, [=]() -> std::shared_ptr<QTemporaryFile> {
		const auto result = Request(Service(u"/evidence/%1/%2"_q.arg(issue).arg(index)),
			token, {}, nullptr, 24 * 1024 * 1024);
		const auto mime = QMimeDatabase().mimeTypeForName(QString::fromLatin1(result.mime));
		const auto suffix = mime.preferredSuffix();
		if (result.status != 200 || result.bytes.isEmpty() || suffix.isEmpty()
			|| (!result.mime.startsWith("image/") && !result.mime.startsWith("video/"))) {
			return nullptr;
		}
		auto file = std::make_shared<QTemporaryFile>(
			QDir::tempPath() + u"/telega-evidence-XXXXXX."_q + suffix);
		if (!file->open() || file->write(result.bytes) != result.bytes.size() || !file->flush()) {
			return nullptr;
		}
		file->close();
		return file;
	}, [=](std::shared_ptr<QTemporaryFile> file) {
		if (file) {
			QTimer::singleShot(600000, qApp, [file] {});
		}
		done(file ? file->fileName() : QString());
	});
}

} // namespace Api::TelegaModeration
