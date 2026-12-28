#pragma once

#include <QtCore/QStringList>

namespace Api::GeminiChat {

enum class Provider {
	Gemini,
	OpenAI,
	Claude,
	Perplexity,
	OpenRouter,
	Groq,
	DeepSeek,
	Ollama,
	LMStudio,
	Custom,
	Google,
};

struct AiChatMessage {
	bool user = false;
	bool error = false;
	QString text;
	TimeId date = 0;
};

struct AiChatTopic {
	QString id;
	QString title;
	QString preview;
	TimeId date = 0;

	bool operator==(const AiChatTopic&) const = default;
};

[[nodiscard]] std::vector<AiChatTopic> AiChatTopics();
[[nodiscard]] QString AiChatSelectedTopic();
[[nodiscard]] bool AiChatSwitchTopic(const QString &id);
[[nodiscard]] bool AiChatCreateTopic();
[[nodiscard]] bool AiChatRenameTopic(const QString &id, const QString &title);

[[nodiscard]] int Preference(std::string_view name, int fallback);
void SetPreference(std::string_view name, int value);
[[nodiscard]] bool VoiceTranscriptionEnabled();
[[nodiscard]] rpl::producer<> VoiceTranscriptionChanges();
void SetKey(QByteArray key, Provider provider);
[[nodiscard]] bool HasKey();
[[nodiscard]] bool HasKey(Provider provider);
[[nodiscard]] QString ModelName();
void SetModelName(const QString &model);
void FetchModels(Provider provider, Fn<void(QStringList, QString)> done);
[[nodiscard]] Provider ChatProvider();
[[nodiscard]] bool UsesGeminiApi(Provider provider);
[[nodiscard]] int ChatContextPreference();
[[nodiscard]] QString ChatConnectionError(Provider provider, bool requireModel = true);
[[nodiscard]] QString CustomEndpoint();
[[nodiscard]] bool SetCustomEndpoint(const QString &address);
[[nodiscard]] QString ProviderName(Provider provider);
[[nodiscard]] bool SetChatProvider(Provider provider);
[[nodiscard]] QString ChatModelName(Provider provider);
[[nodiscard]] bool SetChatModelName(Provider provider, const QString &model);
inline constexpr auto kRecordingBytesLimit = 8 * 1024 * 1024;
enum class Recording { Voice, RoundVideo };
void Transcribe(
	QByteArray bytes,
	Recording recording,
	Fn<void(QString, bool)> done);
[[nodiscard]] const std::vector<AiChatMessage> &AiChatHistory();
[[nodiscard]] QString AiChatPartial();
[[nodiscard]] bool AiChatWaiting();
[[nodiscard]] rpl::producer<> AiChatUpdates();
[[nodiscard]] bool AiChatClear(Provider provider, const QString &topic);
void AiChatCancel();
bool AiChatSend(const QString &text);
bool AiChatRetry();

}
