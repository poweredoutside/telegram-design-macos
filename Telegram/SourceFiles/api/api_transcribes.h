/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "mtproto/sender.h"
#include "spellcheck/spellcheck_types.h"

class ApiWrap;

namespace Data {
class DocumentMedia;
} // namespace Data

namespace Main {
class Session;
} // namespace Main

namespace Speech {
class Transcriber;
enum class TranscriptionResult : uchar;
} // namespace Speech

namespace Api {

struct SummaryEntry {
	TextWithEntities result;
	LanguageId languageId;
	bool shown = false;
	bool loading = false;
	bool premiumRequired = false;
	mtpRequestId requestId = 0;
};

class Transcribes final {
public:
	explicit Transcribes(not_null<ApiWrap*> api);
	~Transcribes();

	struct Unit {
		int from = 0;
		int till = 0;
		int startMs = 0;
		int endMs = 0;
	};
	struct Entry {
		QString result;
		std::vector<Unit> units;
		uint64 transcriptionId = 0;
		bool shown = false;
		bool failed = false;
		bool toolong = false;
		bool pending = false;
		bool roundview = false;
		bool round = false;
		bool local = false;
		bool unrecognized = false;
		mtpRequestId requestId = 0;
	};

	struct GeminiVoiceEntry {
		DocumentId document = 0;
		QString result;
		bool shown = false;
		bool loading = false;
	};

	enum class GeminiVoiceError {
		Download,
		Format,
		Key,
		Size,
		Transcription,
	};

	[[nodiscard]] static bool geminiVoiceAvailable(
		not_null<HistoryItem*> item);
	[[nodiscard]] const GeminiVoiceEntry &geminiVoiceEntry(
		not_null<HistoryItem*> item) const;
	[[nodiscard]] bool toggleGeminiVoice(not_null<HistoryItem*> item);
	void transcribeGeminiVoice(
		not_null<HistoryItem*> item,
		Fn<void(GeminiVoiceError)> onError);

	void toggle(not_null<HistoryItem*> item);
	[[nodiscard]] const Entry &entry(not_null<HistoryItem*> item) const;
	[[nodiscard]] bool onDevice(not_null<HistoryItem*> item) const;

	void toggleSummary(not_null<HistoryItem*> item);
	[[nodiscard]] const SummaryEntry &summary(
		not_null<const HistoryItem*> item) const;
	void checkSummaryToTranslate(FullMsgId id);

	void apply(const MTPDupdateTranscribedAudio &update);

	[[nodiscard]] bool freeFor(not_null<HistoryItem*> item) const;
	[[nodiscard]] bool isRated(not_null<HistoryItem*> item) const;
	void rate(not_null<HistoryItem*> item, bool isGood);

	[[nodiscard]] bool trialsSupport();
	[[nodiscard]] TimeId trialsRefreshAt();
	[[nodiscard]] int trialsCount();
	[[nodiscard]] crl::time trialsMaxLengthMs() const;

private:
	void load(not_null<HistoryItem*> item);
	void transcribeLocally(not_null<HistoryItem*> item);
	void localFinished(FullMsgId id, Speech::TranscriptionResult result);
	void setOnDevice(bool onDevice);
	void forget(FullMsgId id);
	void requestResize(FullMsgId id);
	void summarize(not_null<HistoryItem*> item);
	void sendGeminiVoice(
		FullMsgId id,
		const std::shared_ptr<Data::DocumentMedia> &media,
		Fn<void(GeminiVoiceError)> onError);
	void finishGeminiVoice(FullMsgId id, QString result);

	const not_null<Main::Session*> _session;
	MTP::Sender _api;

	int _trialsCount = -1;
	std::optional<bool> _trialsSupport;
	TimeId _trialsRefreshAt = -1;

	base::flat_map<FullMsgId, Entry> _map;
	base::flat_map<FullMsgId, GeminiVoiceEntry> _geminiVoices;
	base::flat_map<FullMsgId, rpl::lifetime> _geminiVoiceDownloads;
	base::flat_map<uint64, FullMsgId> _ids;
	std::unique_ptr<Speech::Transcriber> _local;
	FullMsgId _localId;
	bool _onDevice = false;

	base::flat_map<FullMsgId, SummaryEntry> _summaries;

};

} // namespace Api
