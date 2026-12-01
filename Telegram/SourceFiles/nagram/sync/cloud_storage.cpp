#include "nagram/sync/backend.h"

#include "nagram/core/cloud_storage.h"
#include "nagram/sync/model.h"

#include "base/random.h"

#include <set>

namespace Nagram::Sync {
namespace {

class CloudBackend final : public Backend {
public:
	explicit CloudBackend(not_null<Main::Session*> session);

	void fetch(quint64 knownId, Fn<void(Fetched)> done) override;
	void upload(const QByteArray &data, Fn<void(Uploaded)> done) override;
	void remove(const std::vector<quint64> &ids) override;
	void cancel() override;

private:
	void listed(const QStringList &keys);
	void loadManifest();
	void loadChunks(Manifest manifest);
	void save(quint64 id, QStringList chunks, int index);
	void fetched(Fetched result);
	void uploaded(Uploaded result);

	CloudStorage _storage;
	CloudStorage _cleanup;
	quint64 _manifestId = 0;
	std::vector<quint64> _all;
	Fn<void(Fetched)> _fetched;
	Fn<void(Uploaded)> _uploaded;

};

CloudBackend::CloudBackend(not_null<Main::Session*> session)
: _storage(session)
, _cleanup(session) {
}

void CloudBackend::cancel() {
	_fetched = nullptr;
	_uploaded = nullptr;
	_storage.cancel();
}

void CloudBackend::fetched(Fetched result) {
	const auto done = base::take(_fetched);
	cancel();
	if (done) {
		result.all = _all;
		done(std::move(result));
	}
}

void CloudBackend::uploaded(Uploaded result) {
	const auto done = base::take(_uploaded);
	cancel();
	if (done) {
		done(result);
	}
}

void CloudBackend::fetch(quint64, Fn<void(Fetched)> done) {
	cancel();
	_fetched = std::move(done);
	_manifestId = 0;
	_all.clear();
	_storage.keys([=](const QStringList &keys) {
		listed(keys);
	}, [=] {
		fetched({ .error = BackendError::Search });
	});
}

void CloudBackend::listed(const QStringList &keys) {
	auto ids = std::set<quint64>();
	for (const auto &key : keys) {
		if (const auto chunk = ParseChunkKey(key)) {
			ids.emplace(chunk->id);
		}
	}
	_all.assign(begin(ids), end(ids));
	if (keys.contains(ManifestKey())) {
		loadManifest();
	} else {
		fetched({});
	}
}

void CloudBackend::loadManifest() {
	const auto key = ManifestKey();
	_storage.values({ key }, [=](const QHash<QString, QString> &values) {
		if (const auto manifest = ParseManifest(values.value(key))) {
			loadChunks(*manifest);
		} else {
			// Unreadable, so the envelope check reports it as damaged.
			fetched({ .found = true });
		}
	}, [=] {
		fetched({ .error = BackendError::Download });
	});
}

void CloudBackend::loadChunks(Manifest manifest) {
	_manifestId = manifest.id;
	if (!ranges::contains(_all, manifest.id)) {
		_all.push_back(manifest.id);
	}
	auto keys = QStringList();
	for (auto i = 0; i != manifest.count; ++i) {
		keys.push_back(ChunkKey(manifest.id, i));
	}
	_storage.values(keys, [=](const QHash<QString, QString> &values) {
		auto chunks = QStringList();
		for (const auto &key : keys) {
			chunks.push_back(values.value(key));
		}
		fetched({
			.found = true,
			.id = manifest.id,
			.data = DecodeChunks(chunks).value_or(QByteArray()),
		});
	}, [=] {
		fetched({ .error = BackendError::Download });
	});
}

void CloudBackend::upload(const QByteArray &data, Fn<void(Uploaded)> done) {
	cancel();
	_uploaded = std::move(done);
	const auto chunks = EncodeChunks(data);
	if (chunks.isEmpty()) {
		uploaded({ .error = BackendError::TooLarge });
		return;
	}
	// The manifest moves to the new id last, so a failure keeps the old backup.
	save((base::RandomValue<uint64>() >> 12) + 1, chunks, 0);
}

void CloudBackend::save(quint64 id, QStringList chunks, int index) {
	const auto last = (index == chunks.size());
	_storage.save(
		last ? ManifestKey() : ChunkKey(id, index),
		last ? SerializeManifest({ id, int(chunks.size()) }) : chunks[index],
		[=] {
			if (last) {
				_manifestId = id;
				uploaded({ .id = id });
			} else {
				save(id, chunks, index + 1);
			}
		},
		[=] { uploaded({ .error = BackendError::Upload }); });
}

void CloudBackend::remove(const std::vector<quint64> &ids) {
	if (ids.empty()) {
		return;
	}
	const auto manifest = ranges::contains(ids, _manifestId);
	if (manifest) {
		_manifestId = 0;
	}
	// A separate client: this cleanup must outlive the next operation.
	_cleanup.keys([=](const QStringList &keys) {
		auto list = QStringList();
		if (manifest) {
			list.push_back(ManifestKey());
		}
		for (const auto &key : keys) {
			const auto chunk = ParseChunkKey(key);
			if (chunk && ranges::contains(ids, chunk->id)) {
				list.push_back(key);
			}
		}
		if (!list.isEmpty()) {
			_cleanup.remove(list, [] {}, [] {});
		}
	}, [] {});
}

} // namespace

std::unique_ptr<Backend> MakeCloudStorageBackend(
		not_null<Main::Session*> session) {
	return std::make_unique<CloudBackend>(session);
}

} // namespace Nagram::Sync
