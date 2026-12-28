#include "api/api_gemini_chat.h"

#include "base/unixtime.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "core/core_telega_preferences.h"
#include "lang/lang_instance.h"
#include "settings.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QUuid>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkProxyFactory>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <QtCore/QElapsedTimer>

namespace Api::GeminiChat {
namespace {

constexpr auto kModels = std::array{
	"gemini-flash-latest",
	"gemini-flash-lite-latest",
	"gemini-pro-latest",
};
constexpr auto kModelPref = "telega.gemini.model-name";
constexpr auto kProviderPref = "telega.ai.provider";
constexpr auto kEndpointPref = "telega.ai.custom-endpoint";
constexpr auto kProviderSlugs = std::array{
	"gemini", "openai", "claude", "perplexity", "openrouter", "groq",
	"deepseek", "ollama", "lm-studio", "custom", "google",
};
constexpr auto kProviderNames = std::array{
	"Google Gemini", "OpenAI", "Claude", "Perplexity", "OpenRouter", "Groq",
	"DeepSeek", "Ollama", "LM Studio", "Custom", "Gemini (Google)",
};
constexpr auto kDefaultModels = std::array{
	"", "gpt-5.4-mini", "claude-sonnet-4-6", "auto", "openrouter/auto",
	"llama-3.3-70b-versatile", "deepseek-flash", "", "", "", "gemini-flash-latest",
};

[[nodiscard]] bool ChatCompletions(Provider provider) {
	return provider >= Provider::OpenRouter && provider <= Provider::Custom;
}

[[nodiscard]] QString ChatApiBase(Provider provider) {
	switch (provider) {
	case Provider::OpenRouter: return u"https://openrouter.ai/api/v1"_q;
	case Provider::Groq: return u"https://api.groq.com/openai/v1"_q;
	case Provider::DeepSeek: return u"https://api.deepseek.com"_q;
	case Provider::Ollama: return u"http://127.0.0.1:11434/v1"_q;
	case Provider::LMStudio: return u"http://127.0.0.1:1234/v1"_q;
	case Provider::Custom: return CustomEndpoint();
	default: return {};
	}
}

[[nodiscard]] QByteArray CustomEndpointId() {
	return QCryptographicHash::hash(
		CustomEndpoint().toUtf8(), QCryptographicHash::Sha256).toHex();
}

[[nodiscard]] bool IsLoopback(const QUrl &url) {
	const auto host = url.host();
	return host.compare(u"localhost"_q, Qt::CaseInsensitive) == 0
		|| QHostAddress(host).isLoopback();
}

bool ValidModelName(const QString &name) {
	static const auto pattern = QRegularExpression(u"\\Agemini-[A-Za-z0-9._-]{1,80}\\z"_q);
	return pattern.match(name).hasMatch();
}

[[nodiscard]] QString ErrorFrom(const QJsonObject &object) {
	const auto status = object.value(u"error"_q).toObject()
		.value(u"code"_q).toInt();
	if (status) {
		return u"Gemini HTTP %1"_q.arg(status);
	}
	const auto blocked = object.value(u"promptFeedback"_q).toObject()
		.value(u"blockReason"_q).toString();
	if (!blocked.isEmpty()) {
		return u"Blocked: "_q + blocked;
	}
	const auto candidates = object.value(u"candidates"_q).toArray();
	if (!candidates.isEmpty()) {
		const auto reason = candidates[0].toObject()
			.value(u"finishReason"_q).toString();
		if (!reason.isEmpty() && reason != u"STOP"_q) {
			return u"Finish reason: "_q + reason;
		}
	}
	return QString();
}

struct State {
	std::vector<AiChatMessage> history;
	QPointer<QNetworkReply> reply;
	QString partial;
	QByteArray key;
	bool waiting = false;
	bool loaded = false;
	bool topicsLoaded = false;
	AiChatTopic general;
	std::vector<AiChatTopic> topics;
	QString activeTopic;
};

State &Chat(Provider provider = Provider::Gemini) {
	static auto chats = std::array<State, kProviderSlugs.size()>();
	return chats[int(provider)];
}
[[nodiscard]] QString PresetModelName() {
	const auto index = std::clamp(
		Preference("model", 0),
		0,
		int(kModels.size()) - 1);
	return QString::fromLatin1(kModels[index]);
}

[[nodiscard]] QString RolePrompt() {
	switch (Preference("role", 0)) {
	case 1: return u"You are a translator. Translate the user's text into Russian if it is in another language, otherwise into English. Reply with the translation only."_q;
	case 2: return u"You are an editor. Fix spelling, grammar and style of the user's text and reply with the corrected text only."_q;
	case 3: return u"You summarize the user's text in a few short sentences."_q;
	}
	return u"You are a helpful assistant."_q;
}

[[nodiscard]] int HistoryLimit() {
	switch (ChatContextPreference()) {
	case 4: return 100;
	case 0: return 1;
	case 1: return 10;
	case 2: return 30;
	}
	return 60;
}

[[nodiscard]] QString NormalizeCustomEndpoint(const QString &address) {
	const auto url = QUrl(address.trimmed(), QUrl::StrictMode);
	if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty()
		|| url.hasQuery() || url.hasFragment()
		|| (url.scheme() != u"https"_q
			&& (url.scheme() != u"http"_q || !IsLoopback(url)))) {
		return {};
	}
	return url.adjusted(QUrl::NormalizePathSegments | QUrl::StripTrailingSlash)
		.toString(QUrl::FullyEncoded);
}

class SystemProxyFactory final : public QNetworkProxyFactory {
public:
	QList<QNetworkProxy> queryProxy(const QNetworkProxyQuery &query) override {
		return QNetworkProxyFactory::systemProxyForQuery(query);
	}

};

[[nodiscard]] QNetworkAccessManager *Network(
		bool chat = true,
		bool loopback = false) {
	static const auto telegram = new QNetworkAccessManager(qApp);
	const auto connection = Preference("connection", 0);
	if (!loopback && (!chat || connection == 1)) {
		return telegram;
	} else if (loopback || connection == 2) {
		static const auto direct = [] {
			const auto result = new QNetworkAccessManager(qApp);
			result->setProxy(QNetworkProxy::NoProxy);
			return result;
		}();
		return direct;
	}
	static const auto system = [] {
		const auto result = new QNetworkAccessManager(qApp);
		result->setProxyFactory(new SystemProxyFactory());
		return result;
	}();
	return system;
}

[[nodiscard]] QString Localized(const QString &russian, const QString &english) {
	return Lang::GetInstance().id().startsWith(u"ru"_q) ? russian : english;
}

[[nodiscard]] QString NetworkError(
		Provider provider,
		not_null<QNetworkReply*> reply) {
	const auto status = reply->attribute(
		QNetworkRequest::HttpStatusCodeAttribute).toInt();
	auto detail = QString();
	if (status >= 300) {
		switch (status) {
		case 400: detail = Localized(u"Проверьте модель и параметры запроса."_q, u"Check the model and request settings."_q); break;
		case 401: detail = Localized(u"Проверьте API-ключ."_q, u"Check your API key."_q); break;
		case 403: detail = Localized(u"Доступ запрещён. Проверьте ключ, разрешения и регион сервиса."_q, u"Access denied. Check the key, permissions and service region."_q); break;
		case 404: detail = Localized(u"Модель или адрес сервиса недоступны."_q, u"Model or service endpoint unavailable."_q); break;
		case 429: detail = Localized(u"Превышен лимит запросов или квота."_q, u"Request limit or quota exceeded."_q); break;
		default: detail = Localized(u"Сервис временно недоступен. Повторите запрос."_q, u"Service unavailable. Try again."_q); break;
		}
		return u"%1 · HTTP %2\n%3"_q.arg(ProviderName(provider)).arg(status).arg(detail);
	}
	switch (reply->error()) {
	case QNetworkReply::HostNotFoundError:
		detail = Localized(u"Не удалось найти сервер."_q, u"Could not resolve the server."_q);
		break;
	case QNetworkReply::TimeoutError:
	case QNetworkReply::ProxyTimeoutError:
		detail = Localized(u"Время ожидания соединения истекло."_q, u"Connection timed out."_q);
		break;
	case QNetworkReply::SslHandshakeFailedError:
		detail = Localized(u"Ошибка защищённого соединения TLS."_q, u"TLS connection failed."_q);
		break;
	case QNetworkReply::ProxyAuthenticationRequiredError:
		detail = Localized(u"Прокси требует авторизации."_q, u"Proxy authentication is required."_q);
		break;
	default:
		detail = Localized(u"Не удалось подключиться к сервису."_q, u"Could not connect to the service."_q);
		break;
	}
	return ProviderName(provider) + u": "_q + detail
		+ u"\n"_q + Localized(
			u"Проверьте подключение в настройках ИИ-чата."_q,
			u"Check the connection setting in AI chat settings."_q)
		+ u" (%1)"_q.arg(int(reply->error()));
}

void Authorize(QNetworkRequest &request, Provider provider) {
	const auto &key = Chat(provider).key;
	if (UsesGeminiApi(provider)) {
		request.setRawHeader("x-goog-api-key", key);
	} else if (provider == Provider::Claude) {
		request.setRawHeader("x-api-key", key);
		request.setRawHeader("anthropic-version", "2023-06-01");
	} else if (!key.isEmpty()) {
		request.setRawHeader("Authorization", "Bearer " + key);
	}
	request.setAttribute(
		QNetworkRequest::RedirectPolicyAttribute,
		QNetworkRequest::ManualRedirectPolicy);
}

[[nodiscard]] QString TextBlocks(QJsonArray blocks, const QString &type) {
	auto text = QString();
	for (const auto &entry : blocks) {
		const auto block = entry.toObject();
		if (!block.value(u"thought"_q).toBool()
			&& (type.isEmpty() || block.value(u"type"_q).toString() == type)) {
			text += block.value(u"text"_q).toString().left(16000 - text.size());
		}
	}
	return text;
}

[[nodiscard]] QString ResponseText(
		Provider provider,
		const QJsonObject &object,
		bool streaming) {
	const auto type = object.value(u"type"_q).toString();
	if (UsesGeminiApi(provider)) {
		const auto candidates = object.value(u"candidates"_q).toArray();
		return candidates.isEmpty() ? QString() : TextBlocks(
			candidates.first().toObject().value(u"content"_q).toObject()
				.value(u"parts"_q).toArray(),
			QString());
	} else if (provider == Provider::Claude) {
		if (!streaming) {
			return TextBlocks(object.value(u"content"_q).toArray(), u"text"_q);
		} else if (type == u"content_block_start"_q) {
			return TextBlocks({ object.value(u"content_block"_q) }, u"text"_q);
		}
		const auto delta = object.value(u"delta"_q).toObject();
		return (type == u"content_block_delta"_q
			&& delta.value(u"type"_q).toString() == u"text_delta"_q)
			? delta.value(u"text"_q).toString()
			: QString();
	} else if (ChatCompletions(provider)) {
		const auto choices = object.value(u"choices"_q).toArray();
		if (choices.isEmpty()) {
			return {};
		}
		return choices.first().toObject()
			.value(streaming ? u"delta"_q : u"message"_q).toObject()
			.value(u"content"_q).toString();
	} else if (streaming) {
		return (type == u"response.output_text.delta"_q)
			? object.value(u"delta"_q).toString()
			: QString();
	}
	auto result = QString();
	for (const auto &entry : object.value(u"output"_q).toArray()) {
		const auto item = entry.toObject();
		if (item.value(u"type"_q).toString() == u"message"_q) {
			result += TextBlocks(item.value(u"content"_q).toArray(), u"output_text"_q)
				.left(16000 - result.size());
		}
	}
	return result;
}

struct GenerationRequest {
	QNetworkRequest request;
	QByteArray body;
};

[[nodiscard]] GenerationRequest BuildRequest(Provider provider, bool streaming) {
	const auto model = ChatModelName(provider);
	const auto &history = Chat(provider).history;
	auto messages = std::vector<const AiChatMessage*>();
	messages.reserve(history.size());
	for (const auto &message : history) {
		if (!message.error) {
			messages.push_back(&message);
		}
	}
	auto first = std::max(int(messages.size()) - HistoryLimit(), 0);
	while (first < int(messages.size()) && !messages[first]->user) {
		++first;
	}
	auto contents = QJsonArray();
	for (auto index = first; index < int(messages.size()); ++index) {
		const auto message = messages[index];
		if (UsesGeminiApi(provider)) {
			contents.push_back(QJsonObject{
				{ u"role"_q, message->user ? u"user"_q : u"model"_q },
				{ u"parts"_q, QJsonArray{ QJsonObject{
					{ u"text"_q, message->text },
				} } },
			});
		} else {
			contents.push_back(QJsonObject{
				{ u"role"_q, message->user ? u"user"_q : u"assistant"_q },
				{ u"content"_q, message->text },
			});
		}
	}
	auto url = QString();
	auto body = QJsonObject();
	switch (provider) {
	case Provider::Gemini:
	case Provider::Google:
		url = u"https://generativelanguage.googleapis.com/v1beta/models/"_q
			+ model
			+ (streaming
				? u":streamGenerateContent?alt=sse"_q
				: u":generateContent"_q);
		body = QJsonObject{
			{ u"contents"_q, contents },
			{ u"systemInstruction"_q, QJsonObject{
				{ u"parts"_q, QJsonArray{ QJsonObject{
					{ u"text"_q, RolePrompt() },
				} } },
			} },
			{ u"generationConfig"_q, QJsonObject{
				{ u"temperature"_q, std::clamp(Preference("temperature", 10), 0, 20) / 10. },
				{ u"maxOutputTokens"_q, 4096 },
			} },
		};
		break;
	case Provider::Claude:
		url = u"https://api.anthropic.com/v1/messages"_q;
		body = QJsonObject{
			{ u"model"_q, model },
			{ u"messages"_q, contents },
			{ u"system"_q, RolePrompt() },
			{ u"max_tokens"_q, 4096 },
			{ u"stream"_q, streaming },
		};
		break;
	case Provider::OpenAI:
	case Provider::Perplexity:
		url = (provider == Provider::OpenAI)
			? u"https://api.openai.com/v1/responses"_q
			: u"https://api.perplexity.ai/v1/agent"_q;
		body = QJsonObject{
			{ u"input"_q, contents },
			{ u"instructions"_q, RolePrompt() },
			{ u"max_output_tokens"_q, 4096 },
			{ u"stream"_q, streaming },
			{ u"store"_q, false },
		};
		if (provider == Provider::Perplexity && model == u"auto"_q) {
			body.insert(u"effort"_q, u"fast"_q);
		} else {
			body.insert(u"model"_q, model);
		}
		break;
	case Provider::OpenRouter:
	case Provider::Groq:
	case Provider::DeepSeek:
	case Provider::Ollama:
	case Provider::LMStudio:
	case Provider::Custom: {
		url = ChatApiBase(provider) + u"/chat/completions"_q;
		contents.prepend(QJsonObject{
			{ u"role"_q, u"system"_q },
			{ u"content"_q, RolePrompt() },
		});
		body = QJsonObject{
			{ u"model"_q, model },
			{ u"messages"_q, contents },
			{ u"stream"_q, streaming },
			{ u"temperature"_q, std::clamp(Preference("temperature", 10), 0, 20) / 10. },
		};
		break;
	}
	}
	auto request = QNetworkRequest(QUrl(url));
	request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
	request.setTransferTimeout(90000);
	request.setRawHeader("Accept", streaming ? "text/event-stream" : "application/json");
	Authorize(request, provider);
	return {
		std::move(request),
		QJsonDocument(body).toJson(QJsonDocument::Compact),
	};
}

[[nodiscard]] QString ResponseError(Provider provider, const QJsonObject &object) {
	if (UsesGeminiApi(provider)) {
		return ErrorFrom(object);
	}
	const auto type = object.value(u"type"_q).toString();
	if (object.value(u"error"_q).isObject()
		|| type == u"response.failed"_q
		|| type == u"error"_q) {
		return ProviderName(provider) + u": request failed."_q;
	}
	return {};
}

void Request(
		Provider provider,
		Fn<void(QString answer, bool ok)> done,
		Fn<void(QString partial)> progress) {
	const auto streaming = Preference("streaming", 1) != 0;
	const auto generation = BuildRequest(provider, streaming);
	const auto reply = Network(true, IsLoopback(generation.request.url()))->post(
		generation.request,
		generation.body);
	Chat(provider).reply = reply;
	reply->setReadBufferSize(64 * 1024);
	constexpr auto kMaxResponseBytes = 2 * 1024 * 1024;
	struct Response {
		QByteArray buffer;
		QString text;
		QString error;
		QElapsedTimer lastProgress;
		qsizetype received = 0;
	};
	const auto state = std::make_shared<Response>();
	const auto read = [=] {
		const auto chunk = reply->read(kMaxResponseBytes - state->received + 1);
		state->received += chunk.size();
		if (state->received > kMaxResponseBytes) {
			return false;
		}
		state->buffer += chunk;
		return true;
	};
	const auto parse = [=] {
		while (true) {
			const auto end = state->buffer.indexOf('\n');
			if (end < 0) {
				break;
			}
			const auto line = state->buffer.left(end).trimmed();
			state->buffer.remove(0, end + 1);
			if (!line.startsWith("data:")) {
				continue;
			}
			const auto object = QJsonDocument::fromJson(line.mid(5).trimmed()).object();
			const auto error = ResponseError(provider, object);
			if (!error.isEmpty()) {
				state->error = error;
			}
			const auto text = ResponseText(provider, object, true);
			if (text.isEmpty() || state->text.size() >= 16000) {
				continue;
			}
			state->text += text.left(16000 - state->text.size());
			if (!state->lastProgress.isValid() || state->lastProgress.elapsed() >= 40) {
				state->lastProgress.start();
				progress(state->text);
			}
		}
	};
	QObject::connect(reply, &QNetworkReply::readyRead, reply, [=] {
		if (!read()) {
			reply->abort();
		} else if (streaming) {
			parse();
		}
	});
	QObject::connect(reply, &QNetworkReply::finished, reply, [=] {
		reply->deleteLater();
		if (state->received > kMaxResponseBytes || !read()) {
			done(ProviderName(provider) + u": response too large."_q, false);
			return;
		} else if (reply->error() == QNetworkReply::OperationCanceledError) {
			done({}, false);
			return;
		}
		const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		if (reply->error() != QNetworkReply::NoError || (status && status >= 300)) {
			done(NetworkError(provider, reply), false);
			return;
		}
		const auto object = QJsonDocument::fromJson(state->buffer).object();
		if (streaming) {
			state->buffer.append('\n');
			parse();
			if (state->text.isEmpty()) {
				state->text = ResponseText(provider, object, false);
			}
		} else {
			state->text = ResponseText(provider, object, false);
		}
		const auto answer = state->text.trimmed();
		if (!answer.isEmpty()) {
			done(answer, true);
		} else {
			const auto error = state->error.isEmpty()
				? ResponseError(provider, object)
				: state->error;
			done(error.isEmpty()
				? (ProviderName(provider) + u": no reply received."_q)
				: error, false);
		}
	});
}


[[nodiscard]] rpl::event_stream<> &Updates() {
	static auto result = rpl::event_stream<>();
	return result;
}

[[nodiscard]] QString HistoryBase(Provider provider) {
	const auto base = cWorkingDir() + u"tdata/telega-ai-chat"_q;
	if (provider == Provider::Custom) {
		return base + u"-custom-"_q + QString::fromLatin1(CustomEndpointId());
	}
	return base + ((provider == Provider::Gemini)
		? QString()
		: (u"-"_q + QString::fromLatin1(kProviderSlugs[int(provider)])));
}

[[nodiscard]] QString HistoryPath(Provider provider) {
	const auto id = Chat(provider).activeTopic;
	const auto suffix = id.isEmpty() ? QString() : (u"-topic-"_q + id);
	return HistoryBase(provider) + suffix + u".json"_q;
}

constexpr auto kTopicLimit = 64;

[[nodiscard]] AiChatTopic *FindTopic(State &chat, const QString &id) {
	if (id.isEmpty()) {
		return &chat.general;
	}
	const auto found = ranges::find(chat.topics, id, &AiChatTopic::id);
	return (found == chat.topics.end()) ? nullptr : &*found;
}

[[nodiscard]] AiChatTopic ReadTopic(const QJsonObject &object) {
	return {
		.id = object.value(u"id"_q).toString(),
		.title = object.value(u"title"_q).toString().left(80),
		.preview = object.value(u"preview"_q).toString().left(160),
		.date = TimeId(object.value(u"date"_q).toInteger()),
	};
}

[[nodiscard]] QJsonObject WriteTopic(const AiChatTopic &topic) {
	return {
		{ u"id"_q, topic.id },
		{ u"title"_q, topic.title },
		{ u"preview"_q, topic.preview },
		{ u"date"_q, qint64(topic.date) },
	};
}

void LoadTopics(Provider provider) {
	auto &chat = Chat(provider);
	if (!Core::Telega::UseMaterial3Style() || std::exchange(chat.topicsLoaded, true)) {
		return;
	}
	auto file = QFile(HistoryBase(provider) + u"-topics.json"_q);
	if (!file.open(QIODevice::ReadOnly) || file.size() > 256 * 1024) {
		return;
	}
	const auto root = QJsonDocument::fromJson(file.readAll()).object();
	chat.general = ReadTopic(root.value(u"general"_q).toObject());
	chat.general.id.clear();
	chat.general.title.clear();
	const auto records = root.value(u"topics"_q).toArray();
	for (const auto &record : records) {
		auto topic = ReadTopic(record.toObject());
		const auto id = QUuid::fromString(topic.id);
		if (!id.isNull() && id.toString(QUuid::Id128) == topic.id
			&& !FindTopic(chat, topic.id)) {
			chat.topics.push_back(std::move(topic));
			if (chat.topics.size() == kTopicLimit) {
				break;
			}
		}
	}
	const auto active = root.value(u"active"_q).toString();
	chat.activeTopic = FindTopic(chat, active) ? active : QString();
}

[[nodiscard]] bool SaveTopics(Provider provider) {
	const auto &chat = Chat(provider);
	auto records = QJsonArray();
	for (const auto &topic : chat.topics) {
		records.push_back(WriteTopic(topic));
	}
	const auto data = QJsonDocument(QJsonObject{
		{ u"active"_q, chat.activeTopic },
		{ u"general"_q, WriteTopic(chat.general) },
		{ u"topics"_q, records },
	}).toJson(QJsonDocument::Compact);
	auto file = QSaveFile(HistoryBase(provider) + u"-topics.json"_q);
	return file.open(QIODevice::WriteOnly)
		&& file.write(data) == data.size()
		&& file.commit();
}

void UpdateTopicPreview(Provider provider) {
	if (!Core::Telega::UseMaterial3Style()) {
		return;
	}
	auto &chat = Chat(provider);
	const auto topic = FindTopic(chat, chat.activeTopic);
	if (!topic) {
		return;
	}
	topic->preview.clear();
	for (auto i = chat.history.rbegin(); i != chat.history.rend(); ++i) {
		if (!i->error) {
			topic->preview = i->text.left(160).simplified();
			topic->date = i->date;
			break;
		}
	}
	if (!SaveTopics(provider)) {
		LOG(("AI chat: failed to update the topic list."));
	}
}

void SaveHistory(Provider provider) {
	auto list = QJsonArray();
	for (const auto &message : Chat(provider).history) {
		list.push_back(QJsonObject{
			{ u"user"_q, message.user },
			{ u"error"_q, message.error },
			{ u"text"_q, message.text },
			{ u"date"_q, qint64(message.date) },
		});
	}
	auto file = QSaveFile(HistoryPath(provider));
	const auto data = QJsonDocument(list).toJson(QJsonDocument::Compact);
	if (!file.open(QIODevice::WriteOnly)
		|| file.write(data) != data.size() || !file.commit()) {
		LOG(("AI chat: failed to save local history for %1").arg(ProviderName(provider)));
	} else {
		UpdateTopicPreview(provider);
	}
}

void LoadHistory(Provider provider) {
	LoadTopics(provider);
	auto &chat = Chat(provider);
	if (std::exchange(chat.loaded, true)) {
		return;
	}
	auto file = QFile(HistoryPath(provider));
	if (!file.open(QIODevice::ReadOnly) || file.size() > 8 * 1024 * 1024) {
		return;
	}
	const auto entries = QJsonDocument::fromJson(file.readAll()).array();
	for (auto index = std::max(entries.size() - 100, qsizetype(0)); index != entries.size(); ++index) {
		const auto entry = entries.at(index);
		const auto object = entry.toObject();
		const auto text = object.value(u"text"_q).toString().left(16000);
		if (text.isEmpty()) {
			continue;
		}
		chat.history.push_back({
			.user = object.value(u"user"_q).toBool(),
			.error = object.value(u"error"_q).toBool(),
			.text = text,
			.date = TimeId(object.value(u"date"_q).toInteger()),
		});
	}
}

} // namespace

int Preference(std::string_view name, int fallback) {
	return Core::App().settings().readPref<int>(
		"telega.gemini." + std::string(name), fallback);
}

namespace {

rpl::event_stream<> &VoiceTranscriptionChangesStream() {
	static auto stream = rpl::event_stream<>();
	return stream;
}

} // namespace

bool VoiceTranscriptionEnabled() {
	return Preference("transcribeVoice", 0) != 0;
}

rpl::producer<> VoiceTranscriptionChanges() {
	return VoiceTranscriptionChangesStream().events();
}

void SetPreference(std::string_view name, int value) {
	const auto voiceChanged = (name == "transcribeVoice")
		&& (VoiceTranscriptionEnabled() != (value != 0));
	Core::App().settings().writePref<int>(
		"telega.gemini." + std::string(name), value);
	Core::App().saveSettingsDelayed();
	if (voiceChanged) {
		VoiceTranscriptionChangesStream().fire({});
	}
	if (name == "role") {
		Updates().fire({});
	}
}

void SetKey(QByteArray key, Provider provider) {
	Chat(provider).key = key.trimmed();
	Updates().fire({});
}

bool HasKey(Provider provider) {
	return !Chat(provider).key.isEmpty();
}

bool HasKey() {
	return HasKey(Provider::Gemini);
}

QString ModelName() {
	const auto saved = QString::fromUtf8(
		Core::App().settings().readPref<QByteArray>(kModelPref));
	return ValidModelName(saved) ? saved : PresetModelName();
}

void SetModelName(const QString &model) {
	if (model.isEmpty() || ValidModelName(model)) {
		Core::App().settings().writePref<QByteArray>(kModelPref, model.toUtf8());
		Core::App().saveSettingsDelayed();
	}
}

bool UsesGeminiApi(Provider provider) {
	return provider == Provider::Gemini || provider == Provider::Google;
}

int ChatContextPreference() {
	return Preference("context", Core::Telega::UseMaterial3Style() ? 4 : 1);
}

QString ChatConnectionError(Provider provider, bool requireModel) {
	if (provider == Provider::Custom && CustomEndpoint().isEmpty()) {
		return Localized(u"Укажите адрес API."_q, u"Set the API address."_q);
	}
	const auto keyOptional = (provider == Provider::Ollama)
		|| (provider == Provider::LMStudio)
		|| (provider == Provider::Custom);
	if (!keyOptional && !HasKey(provider)) {
		return Localized(u"Введите API-ключ."_q, u"Enter the API key."_q);
	}
	if (requireModel && ChatModelName(provider).isEmpty()) {
		return Localized(u"Выберите модель ИИ-чата."_q, u"Choose an AI chat model."_q);
	}
	return {};
}

QString CustomEndpoint() {
	return NormalizeCustomEndpoint(QString::fromUtf8(
		Core::App().settings().readPref<QByteArray>(kEndpointPref)));
}

bool SetCustomEndpoint(const QString &address) {
	const auto normalized = NormalizeCustomEndpoint(address);
	if (normalized.isEmpty()) {
		return false;
	}
	if (normalized == CustomEndpoint()) {
		return true;
	}
	auto &chat = Chat(Provider::Custom);
	if (chat.waiting) {
		return false;
	}
	chat = State();
	Core::App().settings().writePref<QByteArray>(kEndpointPref, normalized.toUtf8());
	Core::App().saveSettingsDelayed();
	Updates().fire({});
	return true;
}

Provider ChatProvider() {
	const auto index = Core::App().settings().readPref<int>(kProviderPref);
	return Provider(std::clamp(index, 0, int(kProviderSlugs.size()) - 1));
}

QString ProviderName(Provider provider) {
	return QString::fromLatin1(kProviderNames[int(provider)]);
}

bool SetChatProvider(Provider provider) {
	const auto current = ChatProvider();
	if (Chat(current).waiting) {
		return false;
	}
	if (provider != current) {
		Core::App().settings().writePref<int>(kProviderPref, int(provider));
		Core::App().saveSettingsDelayed();
		Updates().fire({});
	}
	return true;
}

[[nodiscard]] static std::string ChatModelPref(Provider provider) {
	const auto key = "telega.ai.model." + std::string(kProviderSlugs[int(provider)]);
	return (provider == Provider::Custom)
		? key + "." + CustomEndpointId().toStdString()
		: key;
}

[[nodiscard]] static bool ValidChatModel(Provider provider, const QString &name) {
	if (UsesGeminiApi(provider)) {
		return ValidModelName(name);
	}
	static const auto simple = QRegularExpression(u"\\A[A-Za-z0-9_.:-]{1,120}\\z"_q);
	static const auto qualified = QRegularExpression(
		u"\\A[A-Za-z0-9_.:-]{1,60}/[A-Za-z0-9_.:-]{1,100}\\z"_q);
	if (provider == Provider::Perplexity) {
		return name == u"auto"_q || qualified.match(name).hasMatch();
	} else if (ChatCompletions(provider)) {
		static const auto compatible = QRegularExpression(
			u"\\A[A-Za-z0-9][A-Za-z0-9_.:/-]{0,199}\\z"_q);
		return compatible.match(name).hasMatch();
	}
	return simple.match(name).hasMatch();
}

QString ChatModelName(Provider provider) {
	if (provider == Provider::Gemini) {
		return ModelName();
	}
	const auto saved = QString::fromUtf8(
		Core::App().settings().readPref<QByteArray>(ChatModelPref(provider)));
	return ValidChatModel(provider, saved)
		? saved
		: QString::fromLatin1(kDefaultModels[int(provider)]);
}

bool SetChatModelName(Provider provider, const QString &model) {
	if (!model.isEmpty() && !ValidChatModel(provider, model)) {
		return false;
	}
	if (provider == Provider::Gemini) {
		SetModelName(model);
	} else {
		Core::App().settings().writePref<QByteArray>(
			ChatModelPref(provider), model.toUtf8());
		Core::App().saveSettingsDelayed();
	}
	Updates().fire({});
	return true;
}

void FetchModels(Provider provider, Fn<void(QStringList, QString)> done) {
	const auto error = ChatConnectionError(provider, false);
	if (!error.isEmpty()) {
		done({}, error);
		return;
	}
	const auto urls = std::array{
		u"https://generativelanguage.googleapis.com/v1beta/models?pageSize=100"_q,
		u"https://api.openai.com/v1/models"_q,
		u"https://api.anthropic.com/v1/models?limit=100"_q,
		u"https://api.perplexity.ai/v1/models"_q,
	};
	const auto url = ChatCompletions(provider)
		? ChatApiBase(provider) + u"/models"_q
		: urls[UsesGeminiApi(provider) ? 0 : int(provider)];
	auto request = QNetworkRequest(QUrl(url));
	request.setTransferTimeout(15000);
	Authorize(request, provider);
	const auto reply = Network(true, IsLoopback(request.url()))->get(request);
	constexpr auto kMaxBytes = 1024 * 1024;
	reply->setReadBufferSize(kMaxBytes);
	QObject::connect(reply, &QNetworkReply::readyRead, reply, [=] {
		if (reply->bytesAvailable() >= kMaxBytes) {
			reply->abort();
		}
	});
	QObject::connect(reply, &QNetworkReply::finished, reply, [=, done = std::move(done)] {
		auto names = QStringList();
		if (reply->error() == QNetworkReply::NoError && reply->bytesAvailable() < kMaxBytes) {
			const auto gemini = UsesGeminiApi(provider);
			const auto models = QJsonDocument::fromJson(reply->readAll()).object()
				.value(gemini ? u"models"_q : u"data"_q).toArray();
			for (const auto &model : models) {
				const auto object = model.toObject();
				auto id = object.value(gemini ? u"name"_q : u"id"_q).toString();
				if (gemini) {
					const auto methods = object.value(u"supportedGenerationMethods"_q).toArray();
					if (!id.startsWith(u"models/"_q)
						|| !methods.contains(QJsonValue(u"generateContent"_q))) {
						continue;
					}
					id = id.mid(7);
				}
				if (ValidChatModel(provider, id) && !names.contains(id)) {
					names.push_back(id);
				}
			}
		}
		const auto error = (reply->error() != QNetworkReply::NoError)
			? NetworkError(provider, reply)
			: QString();
		if (error.isEmpty() && provider == Provider::Perplexity
			&& !names.contains(u"auto"_q)) {
			names.push_front(u"auto"_q);
		}
		reply->deleteLater();
		done(std::move(names), error);
	});
}

void Transcribe(
		QByteArray bytes,
		Recording recording,
		Fn<void(QString, bool)> done) {
	auto &chat = Chat();
	if (chat.key.isEmpty() || bytes.isEmpty() || bytes.size() > kRecordingBytesLimit) {
		done({}, false);
		return;
	}
	auto request = QNetworkRequest(QUrl(
		u"https://generativelanguage.googleapis.com/v1beta/models/"_q
		+ ModelName() + u":generateContent"_q));
	request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
	request.setRawHeader("x-goog-api-key", chat.key);
	request.setTransferTimeout(60000);
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
		QNetworkRequest::ManualRedirectPolicy);
	const auto body = QJsonDocument(QJsonObject{
		{ u"contents"_q, QJsonArray{ QJsonObject{
			{ u"parts"_q, QJsonArray{
				QJsonObject{ { u"text"_q, u"Transcribe the spoken audio in its original language. Return only the transcript, without commentary."_q } },
				QJsonObject{ { u"inlineData"_q, QJsonObject{
					{ u"mimeType"_q, (recording == Recording::RoundVideo)
						? u"video/mp4"_q : u"audio/ogg"_q },
					{ u"data"_q, QString::fromLatin1(bytes.toBase64()) },
				} } },
			} },
		} } },
		{ u"generationConfig"_q, QJsonObject{ { u"maxOutputTokens"_q, 4096 } } },
	}).toJson(QJsonDocument::Compact);
	const auto reply = Network(false)->post(request, body);
	constexpr auto kMaxReply = 512 * 1024;
	reply->setReadBufferSize(kMaxReply);
	QObject::connect(reply, &QNetworkReply::readyRead, reply, [=] {
		if (reply->bytesAvailable() >= kMaxReply) {
			reply->abort();
		}
	});
	QObject::connect(reply, &QNetworkReply::finished, reply, [=, done = std::move(done)] {
		auto transcript = QString();
		if (reply->error() == QNetworkReply::NoError
			&& reply->bytesAvailable() < kMaxReply) {
			const auto result = QJsonDocument::fromJson(reply->readAll()).object();
			const auto candidates = result.value(u"candidates"_q).toArray();
			if (!candidates.isEmpty()) {
				const auto parts = candidates.first().toObject()
					.value(u"content"_q).toObject().value(u"parts"_q).toArray();
				for (const auto &part : parts) {
					const auto object = part.toObject();
					if (!object.value(u"thought"_q).toBool()) {
						transcript += object.value(u"text"_q).toString();
					}
				}
			}
		}
		reply->deleteLater();
		transcript = transcript.trimmed();
		const auto success = !transcript.isEmpty();
		done(std::move(transcript), success);
	});
}

std::vector<AiChatTopic> AiChatTopics() {
	const auto provider = ChatProvider();
	LoadHistory(provider);
	auto &chat = Chat(provider);
	if (chat.activeTopic.isEmpty() && chat.general.preview.isEmpty()) {
		for (auto i = chat.history.rbegin(); i != chat.history.rend(); ++i) {
			if (!i->error) {
				chat.general.preview = i->text.left(160).simplified();
				chat.general.date = i->date;
				break;
			}
		}
	}
	auto result = std::vector{ chat.general };
	result.insert(result.end(), chat.topics.begin(), chat.topics.end());
	return result;
}

QString AiChatSelectedTopic() {
	const auto provider = ChatProvider();
	LoadTopics(provider);
	return Chat(provider).activeTopic;
}

bool AiChatSwitchTopic(const QString &id) {
	const auto provider = ChatProvider();
	LoadTopics(provider);
	auto &chat = Chat(provider);
	if (!Core::Telega::UseMaterial3Style() || chat.waiting || !FindTopic(chat, id)) {
		return false;
	}
	if (id == chat.activeTopic) {
		return true;
	}
	const auto previous = std::exchange(chat.activeTopic, id);
	if (!SaveTopics(provider)) {
		chat.activeTopic = previous;
		return false;
	}
	chat.loaded = false;
	chat.history.clear();
	LoadHistory(provider);
	Updates().fire({});
	return true;
}

bool AiChatCreateTopic() {
	const auto provider = ChatProvider();
	LoadTopics(provider);
	auto &chat = Chat(provider);
	if (!Core::Telega::UseMaterial3Style() || chat.waiting
		|| chat.topics.size() >= kTopicLimit) {
		return false;
	}
	const auto id = QUuid::createUuid().toString(QUuid::Id128);
	chat.topics.push_back({ .id = id, .date = base::unixtime::now() });
	if (!AiChatSwitchTopic(id)) {
		chat.topics.pop_back();
		return false;
	}
	return true;
}

bool AiChatRenameTopic(const QString &id, const QString &title) {
	const auto provider = ChatProvider();
	LoadTopics(provider);
	auto &chat = Chat(provider);
	const auto topic = FindTopic(chat, id);
	const auto name = title.simplified();
	if (!topic || id.isEmpty() || name.isEmpty() || name.size() > 80) {
		return false;
	}
	const auto previous = std::exchange(topic->title, name);
	if (!SaveTopics(provider)) {
		topic->title = previous;
		return false;
	}
	Updates().fire({});
	return true;
}

const std::vector<AiChatMessage> &AiChatHistory() {
	const auto provider = ChatProvider();
	LoadHistory(provider);
	return Chat(provider).history;
}

QString AiChatPartial() {
	return Chat(ChatProvider()).partial;
}

bool AiChatWaiting() {
	return Chat(ChatProvider()).waiting;
}

rpl::producer<> AiChatUpdates() {
	return Updates().events();
}

bool AiChatClear(Provider provider, const QString &topic) {
	LoadHistory(provider);
	auto &chat = Chat(provider);
	if (chat.waiting || chat.activeTopic != topic) {
		return false;
	}
	auto file = QFile(HistoryPath(provider));
	if (file.exists() && !file.remove()) {
		return false;
	}
	chat.history.clear();
	UpdateTopicPreview(provider);
	Updates().fire({});
	return true;
}

void AiChatCancel() {
	auto &chat = Chat(ChatProvider());
	if (chat.waiting && chat.reply) {
		chat.reply->abort();
	}
}

namespace {

void StartChatRequest(Provider provider) {
	auto &chat = Chat(provider);
	chat.waiting = true;
	chat.partial = QString();
	SaveHistory(provider);
	Updates().fire({});
	Request(provider, [=](QString answer, bool ok) {
		auto &chat = Chat(provider);
		chat.reply = nullptr;
		chat.waiting = false;
		chat.partial = QString();
		chat.history.push_back({
			.error = !ok,
			.text = answer.isEmpty()
				? Localized(u"Запрос остановлен."_q, u"Request stopped."_q)
				: answer.left(16000),
			.date = base::unixtime::now(),
		});
		SaveHistory(provider);
		Updates().fire({});
	}, [=](QString partial) {
		Chat(provider).partial = partial;
		Updates().fire({});
	});
}

} // namespace

bool AiChatSend(
		const QString &text) {
	const auto provider = ChatProvider();
	LoadHistory(provider);
	auto &chat = Chat(provider);
	const auto input = text.trimmed();
	if (input.isEmpty() || chat.waiting) {
		return false;
	} else if (!ChatConnectionError(provider).isEmpty() || input.size() > 16000) {
		return false;
	}
	if (chat.history.size() >= 100) {
		chat.history.erase(chat.history.begin(), chat.history.begin() + 2);
	}
	chat.history.push_back({
		.user = true,
		.text = input,
		.date = base::unixtime::now(),
	});
	StartChatRequest(provider);
	return true;
}

bool AiChatRetry() {
	const auto provider = ChatProvider();
	LoadHistory(provider);
	auto &chat = Chat(provider);
	if (chat.waiting || !ChatConnectionError(provider).isEmpty()
		|| chat.history.size() < 2
		|| !chat.history.back().error
		|| !chat.history[chat.history.size() - 2].user) {
		return false;
	}
	chat.history.pop_back();
	StartChatRequest(provider);
	return true;
}

}
