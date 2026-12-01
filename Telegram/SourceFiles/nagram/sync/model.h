#pragma once

#include "nagram/core/options.h"

#include <optional>
#include <vector>

namespace Nagram::Sync {

inline constexpr auto kMaxBackupBytes = 8 * 1024 * 1024;

[[nodiscard]] QString FileName();
[[nodiscard]] QString Caption();

enum class EnvelopeError {
	None,
	TooLarge,
	Damaged,
	Foreign,
	Newer,
};

struct Envelope {
	qint64 updatedAt = 0;
	QString app;
	QByteArray payload;
	QByteArray hash;
};

struct DecodedEnvelope {
	EnvelopeError error = EnvelopeError::None;
	Envelope value;
};

[[nodiscard]] QByteArray PayloadHash(const QByteArray &exported);
[[nodiscard]] QByteArray EncodeEnvelope(
	const QByteArray &exported,
	qint64 updatedAt,
	const QString &app);
[[nodiscard]] DecodedEnvelope DecodeEnvelope(const QByteArray &data);

enum class Action {
	UpToDate,
	Upload,
	Download,
	Conflict,
};

// Hashes of this device, the last synced backup and the cloud backup.
[[nodiscard]] Action Decide(
	const QByteArray &local,
	const QByteArray &synced,
	const QByteArray &remote);

enum class Carrier {
	CloudStorage,
	SavedMessages,
};

struct State {
	quint64 user = 0;
	Carrier carrier = Carrier::SavedMessages;
	quint64 messageId = 0;
	QByteArray hash;
	qint64 updatedAt = 0;
};

[[nodiscard]] std::optional<State> ParseState(const QByteArray &raw);
[[nodiscard]] QByteArray SerializeState(const State &state);
[[nodiscard]] bool ValidState(const QByteArray &raw);

inline constexpr auto kCarrierDefault = 0;
inline constexpr auto kCarrierCloudStorage = 1;
inline constexpr auto kCarrierSavedMessages = 2;

[[nodiscard]] bool ValidCarrier(const int &value);

// A state without a carrier was written before the cloud storage existed.
[[nodiscard]] Carrier ResolveCarrier(
	int chosen,
	const std::optional<State> &state);

// Mini App cloud storage keeps values of up to 4096 characters per key.
inline constexpr auto kChunkLength = 4000;
inline constexpr auto kMaxChunks = 256;

struct Manifest {
	quint64 id = 0;
	int count = 0;
};

struct ChunkRef {
	quint64 id = 0;
	int index = 0;
};

[[nodiscard]] QString ManifestKey();
[[nodiscard]] QString ChunkKey(quint64 id, int index);
[[nodiscard]] std::optional<ChunkRef> ParseChunkKey(const QString &key);
[[nodiscard]] QString SerializeManifest(const Manifest &manifest);
[[nodiscard]] std::optional<Manifest> ParseManifest(const QString &value);

// Empty when the data does not fit into kMaxChunks.
[[nodiscard]] QStringList EncodeChunks(const QByteArray &data);
[[nodiscard]] std::optional<QByteArray> DecodeChunks(
	const QStringList &chunks);

[[nodiscard]] std::vector<quint64> SupersededBackups(
	std::vector<quint64> remote,
	quint64 known,
	quint64 uploaded);

[[nodiscard]] QStringList LocalOnlyKeys(const Registry &registry);

inline constexpr auto kAutoDebounceSeconds = 30;
inline constexpr auto kAutoIntervalSeconds = 15 * 60;
inline constexpr auto kAutoTimeoutSeconds = 60;

enum class AutoStep {
	Skip,
	Wait,
	Run,
};

struct AutoPlan {
	AutoStep step = AutoStep::Skip;
	qint64 wait = 0;
};

[[nodiscard]] AutoPlan PlanAuto(
	qint64 now,
	qint64 lastAttempt,
	const QByteArray &local,
	const QByteArray &synced);

[[nodiscard]] bool ValidAutoOwner(const QString &value);
[[nodiscard]] bool AutoEnabled(const QString &value, quint64 user);

inline const auto kState = Option<QByteArray>{
	"nagram.cloudSyncState", Scope::Account, QByteArray(),
	Category::Services, "lng_nagram_sync_title",
	static_cast<unsigned>(Flag::Hidden), ValidState };

inline const auto kAutoOwner = Option<QString>{
	"nagram.cloudSyncAuto", Scope::Account, QString(),
	Category::Services, "lng_nagram_sync_auto", 0, ValidAutoOwner };

inline const auto kCarrier = Option<int>{
	"nagram.cloudSyncCarrier", Scope::Account, kCarrierDefault,
	Category::Services, "lng_nagram_sync_carrier", 0, ValidCarrier };

inline void RegisterOptions(Registry &registry) {
	Expects(registry.Add(kState));
	Expects(registry.Add(kAutoOwner));
	Expects(registry.Add(kCarrier));
}

} // namespace Nagram::Sync
