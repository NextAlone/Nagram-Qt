#include "nagram/sync/model.h"

#include "nagram/core/owned_json.h"

#include <QtCore/QCryptographicHash>

#include <algorithm>

namespace Nagram::Sync {
namespace {

constexpr auto kVersion = 1;
constexpr auto kAppLimit = 32;
constexpr auto kHashLength = 64;

[[nodiscard]] QString Kind() {
	return QStringLiteral("nagram-sync");
}

[[nodiscard]] std::optional<QJsonObject> ParseObject(const QByteArray &data) {
	auto error = QJsonParseError();
	const auto document = QJsonDocument::fromJson(data, &error);
	return (error.error == QJsonParseError::NoError && document.isObject())
		? std::make_optional(document.object())
		: std::nullopt;
}

[[nodiscard]] std::optional<qint64> Integer(const QJsonValue &value) {
	if (!value.isDouble()) {
		return std::nullopt;
	}
	const auto number = value.toDouble();
	const auto integer = qint64(number);
	return (number >= 0. && number < 1e15 && double(integer) == number)
		? std::make_optional(integer)
		: std::nullopt;
}

[[nodiscard]] bool ValidHash(const QByteArray &hash) {
	if (hash.size() != kHashLength) {
		return false;
	}
	for (const auto ch : hash) {
		if (!(ch >= '0' && ch <= '9') && !(ch >= 'a' && ch <= 'f')) {
			return false;
		}
	}
	return true;
}

[[nodiscard]] QByteArray HashObject(const QJsonObject &payload) {
	return QCryptographicHash::hash(
		QJsonDocument(payload).toJson(QJsonDocument::Compact),
		QCryptographicHash::Sha256).toHex();
}

[[nodiscard]] QString CarrierKey() {
	return QStringLiteral("carrier");
}

[[nodiscard]] QString CloudStorageName() {
	return QStringLiteral("cloudStorage");
}

[[nodiscard]] QString ChunkPrefix() {
	return QStringLiteral("nagram_sync_");
}

[[nodiscard]] std::optional<quint64> Decimal(QStringView text) {
	auto ok = false;
	const auto value = text.toULongLong(&ok);
	return (ok && QString::number(value) == text)
		? std::make_optional(quint64(value))
		: std::nullopt;
}

[[nodiscard]] QStringList StateKeys() {
	return {
		QStringLiteral("version"),
		QStringLiteral("user"),
		QStringLiteral("messageId"),
		QStringLiteral("hash"),
		QStringLiteral("updatedAt"),
	};
}

} // namespace

QString FileName() {
	return QStringLiteral("nagram-sync-v1.json");
}

QString Caption() {
	return QStringLiteral("#nagram_sync");
}

QByteArray PayloadHash(const QByteArray &exported) {
	const auto payload = ParseObject(exported);
	return payload ? HashObject(*payload) : QByteArray();
}

QByteArray EncodeEnvelope(
		const QByteArray &exported,
		qint64 updatedAt,
		const QString &app) {
	const auto payload = ParseObject(exported);
	if (!payload) {
		return QByteArray();
	}
	return QJsonDocument(QJsonObject{
		{ QStringLiteral("version"), kVersion },
		{ QStringLiteral("kind"), Kind() },
		{ QStringLiteral("updatedAt"), double(updatedAt) },
		{ QStringLiteral("app"), app.left(kAppLimit) },
		{ QStringLiteral("payload"), *payload },
	}).toJson(QJsonDocument::Indented);
}

DecodedEnvelope DecodeEnvelope(const QByteArray &data) {
	if (data.size() > kMaxBackupBytes) {
		return { EnvelopeError::TooLarge };
	}
	const auto root = ParseObject(data);
	if (!root) {
		return { EnvelopeError::Damaged };
	}
	const auto kind = root->value(QStringLiteral("kind"));
	if (!kind.isString() || kind.toString() != Kind()) {
		return { EnvelopeError::Foreign };
	}
	const auto version = Integer(root->value(QStringLiteral("version")));
	if (!version || !*version) {
		return { EnvelopeError::Damaged };
	} else if (*version > kVersion) {
		return { EnvelopeError::Newer };
	}
	auto keys = QStringList{
		QStringLiteral("version"),
		QStringLiteral("kind"),
		QStringLiteral("updatedAt"),
		QStringLiteral("app"),
		QStringLiteral("payload"),
	};
	keys.sort();
	const auto updatedAt = Integer(root->value(QStringLiteral("updatedAt")));
	const auto app = root->value(QStringLiteral("app"));
	const auto payload = root->value(QStringLiteral("payload"));
	if (root->keys() != keys
		|| !updatedAt
		|| !app.isString()
		|| app.toString().size() > kAppLimit
		|| !payload.isObject()) {
		return { EnvelopeError::Damaged };
	}
	const auto object = payload.toObject();
	const auto format = Integer(object.value(QStringLiteral("version")));
	if (!format || !*format) {
		return { EnvelopeError::Damaged };
	} else if (*format > kVersion) {
		return { EnvelopeError::Newer };
	} else if (object.size() != 2
		|| !object.value(QStringLiteral("options")).isObject()) {
		return { EnvelopeError::Damaged };
	}
	return { EnvelopeError::None, {
		.updatedAt = *updatedAt,
		.app = app.toString(),
		.payload = QJsonDocument(object).toJson(QJsonDocument::Compact),
		.hash = HashObject(object),
	} };
}

Action Decide(
		const QByteArray &local,
		const QByteArray &synced,
		const QByteArray &remote) {
	if (remote.isEmpty()) {
		return Action::Upload;
	} else if (remote == local) {
		return Action::UpToDate;
	} else if (synced == remote) {
		return Action::Upload;
	} else if (synced == local) {
		return Action::Download;
	}
	return Action::Conflict;
}

std::optional<State> ParseState(const QByteArray &raw) {
	auto carrier = Carrier::SavedMessages;
	auto object = ParseOwnedJson(raw, StateKeys());
	if (!object) {
		object = ParseOwnedJson(raw, StateKeys() << CarrierKey());
		if (!object || object->value(CarrierKey()) != CloudStorageName()) {
			return std::nullopt;
		}
		carrier = Carrier::CloudStorage;
	}
	const auto user = DecimalId(object->value(QStringLiteral("user")));
	const auto message = DecimalId(
		object->value(QStringLiteral("messageId")),
		true);
	const auto hash = object->value(QStringLiteral("hash"));
	const auto updatedAt = Integer(
		object->value(QStringLiteral("updatedAt")));
	if (!user || !message || !updatedAt
		|| !hash.isString()
		|| !ValidHash(hash.toString().toLatin1())
		|| hash.toString().size() != kHashLength) {
		return std::nullopt;
	}
	return State{
		.user = *user,
		.carrier = carrier,
		.messageId = *message,
		.hash = hash.toString().toLatin1(),
		.updatedAt = *updatedAt,
	};
}

QByteArray SerializeState(const State &state) {
	auto object = NewOwnedJson(state.user);
	object.insert(
		QStringLiteral("messageId"),
		QString::number(state.messageId));
	object.insert(QStringLiteral("hash"), QString::fromLatin1(state.hash));
	object.insert(QStringLiteral("updatedAt"), double(state.updatedAt));
	if (state.carrier == Carrier::CloudStorage) {
		object.insert(CarrierKey(), CloudStorageName());
	}
	return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

bool ValidState(const QByteArray &raw) {
	return raw.isEmpty() || ParseState(raw).has_value();
}

bool ValidCarrier(const int &value) {
	return (value == kCarrierDefault)
		|| (value == kCarrierCloudStorage)
		|| (value == kCarrierSavedMessages);
}

Carrier ResolveCarrier(int chosen, const std::optional<State> &state) {
	if (chosen == kCarrierCloudStorage) {
		return Carrier::CloudStorage;
	} else if (chosen == kCarrierSavedMessages) {
		return Carrier::SavedMessages;
	}
	return (state && state->carrier == Carrier::SavedMessages)
		? Carrier::SavedMessages
		: Carrier::CloudStorage;
}

QString ManifestKey() {
	return QStringLiteral("nagram_sync");
}

QString ChunkKey(quint64 id, int index) {
	return ChunkPrefix()
		+ QString::number(id)
		+ QChar(u'_')
		+ QString::number(index);
}

std::optional<ChunkRef> ParseChunkKey(const QString &key) {
	const auto prefix = ChunkPrefix();
	if (!key.startsWith(prefix)) {
		return std::nullopt;
	}
	const auto rest = QStringView(key).mid(prefix.size());
	const auto split = rest.indexOf(QChar(u'_'));
	const auto id = Decimal(rest.left(std::max(split, qsizetype(0))));
	const auto index = Decimal(rest.mid(split + 1));
	return (split > 0 && id && *id && index && *index < kMaxChunks)
		? std::make_optional(ChunkRef{ *id, int(*index) })
		: std::nullopt;
}

QString SerializeManifest(const Manifest &manifest) {
	return QString::number(kVersion)
		+ QChar(u':')
		+ QString::number(manifest.id)
		+ QChar(u':')
		+ QString::number(manifest.count);
}

std::optional<Manifest> ParseManifest(const QString &value) {
	const auto parts = QStringView(value).split(QChar(u':'));
	if (parts.size() != 3 || Decimal(parts[0]) != quint64(kVersion)) {
		return std::nullopt;
	}
	const auto id = Decimal(parts[1]);
	const auto count = Decimal(parts[2]);
	return (id && *id && count && *count && *count <= kMaxChunks)
		? std::make_optional(Manifest{ *id, int(*count) })
		: std::nullopt;
}

QStringList EncodeChunks(const QByteArray &data) {
	const auto encoded = QString::fromLatin1(qCompress(data, 9).toBase64(
		QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
	auto result = QStringList();
	if (data.isEmpty()
		|| data.size() > kMaxBackupBytes
		|| encoded.size() > qsizetype(kChunkLength) * kMaxChunks) {
		return result;
	}
	for (auto from = qsizetype(0); from < encoded.size();) {
		result.push_back(encoded.mid(from, kChunkLength));
		from += kChunkLength;
	}
	return result;
}

std::optional<QByteArray> DecodeChunks(const QStringList &chunks) {
	auto joined = QByteArray();
	for (const auto &chunk : chunks) {
		if (chunk.isEmpty() || chunk.size() > kChunkLength) {
			return std::nullopt;
		}
		joined.append(chunk.toLatin1());
	}
	const auto decoded = QByteArray::fromBase64Encoding(
		joined,
		QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
	if (!decoded || decoded.decoded.size() <= 4) {
		return std::nullopt;
	}
	// qCompress starts with the big-endian size of the original data.
	const auto &packed = decoded.decoded;
	auto size = quint32(0);
	for (auto i = 0; i != 4; ++i) {
		size = (size << 8) | uchar(packed[i]);
	}
	if (!size || size > quint32(kMaxBackupBytes)) {
		return std::nullopt;
	}
	const auto result = qUncompress(packed);
	return (result.size() == qsizetype(size))
		? std::make_optional(result)
		: std::nullopt;
}

std::vector<quint64> SupersededBackups(
		std::vector<quint64> remote,
		quint64 known,
		quint64 uploaded) {
	if (known) {
		remote.push_back(known);
	}
	std::erase(remote, uploaded);
	// Deleting one message twice in a request destroys its item twice.
	std::sort(begin(remote), end(remote));
	remote.erase(std::unique(begin(remote), end(remote)), end(remote));
	return remote;
}

AutoPlan PlanAuto(
		qint64 now,
		qint64 lastAttempt,
		const QByteArray &local,
		const QByteArray &synced) {
	if (local.isEmpty() || local == synced) {
		return { AutoStep::Skip };
	}
	const auto passed = now - lastAttempt;
	if (lastAttempt > 0 && passed >= 0 && passed < kAutoIntervalSeconds) {
		return { AutoStep::Wait, kAutoIntervalSeconds - passed };
	}
	return { AutoStep::Run };
}

bool ValidAutoOwner(const QString &value) {
	return value.isEmpty() || DecimalId(QJsonValue(value)).has_value();
}

bool AutoEnabled(const QString &value, quint64 user) {
	return user && (DecimalId(QJsonValue(value)) == user);
}

QStringList LocalOnlyKeys(const Registry &registry) {
	auto result = QStringList();
	for (const auto &info : registry.All()) {
		if (info.flags & static_cast<unsigned>(Flag::LocalOnly)) {
			result.push_back(
				QString::fromUtf8(info.key.data(), info.key.size()));
		}
	}
	result.sort();
	return result;
}

} // namespace Nagram::Sync
