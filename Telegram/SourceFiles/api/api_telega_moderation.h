#pragma once

#include "data/data_peer_id.h"

#include <QtCore/QStringList>

namespace Api::TelegaModeration {

enum class Mark { Scam, Impersonation, Spam, Clear };
enum class Reason { Scam, Impersonation, Spam, Harassment, Other };

struct Report {
	int number = 0;
	qint64 peer = 0;
	bool closed = false;
	QString body;
};

struct Page {
	std::vector<Report> reports;
	bool hasNext = false;
};

[[nodiscard]] bool Available();
[[nodiscard]] qint64 PeerKey(PeerId peer);
[[nodiscard]] QString MarkText(Mark mark);
[[nodiscard]] std::optional<qint64> NormalizeId(qint64 id);
[[nodiscard]] Mark CurrentMark(qint64 peer);
[[nodiscard]] rpl::producer<qint64> Changes();
void TrackVisible(not_null<QObject*> context, std::vector<qint64> peers);
void Watch(not_null<QObject*> context, qint64 peer, Fn<void(Mark)> update);
void Submit(
	not_null<QObject*> context,
	qint64 peer,
	qint64 reporter,
	Reason reason,
	QString comment,
	QStringList photos,
	QStringList videos,
	Fn<void(int status, int number)> done);
void List(not_null<QObject*> context, QByteArray token, int page,
	Fn<void(int, Page)> done);
void Decide(not_null<QObject*> context, QByteArray token, qint64 peer,
	std::optional<Mark> mark, std::optional<Report> report, Fn<void(int)> done);
void Evidence(not_null<QObject*> context, QByteArray token, int issue, int index,
	Fn<void(QString)> done);

} // namespace Api::TelegaModeration
