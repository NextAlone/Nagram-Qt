#pragma once

#include "base/flat_set.h"
#include "mtproto/sender.h"

#include <QtCore/QHash>
#include <QtCore/QStringList>

class UserData;

namespace Main {
class Session;
} // namespace Main

namespace Nagram {

// Telegram keeps up to 1024 such keys for one account.
inline constexpr auto kCloudStorageKeyLimit = 128;
inline constexpr auto kCloudStorageValueLimit = 4096;

[[nodiscard]] bool ValidCloudStorageKey(const QString &key);

// Key-value storage of the current account on Telegram servers.
class CloudStorage final {
public:
	explicit CloudStorage(not_null<Main::Session*> session);
	~CloudStorage();

	void keys(Fn<void(QStringList)> done, Fn<void()> fail);
	void values(
		const QStringList &keys,
		Fn<void(QHash<QString, QString>)> done,
		Fn<void()> fail);
	void save(
		const QString &key,
		const QString &value,
		Fn<void()> done,
		Fn<void()> fail);
	void remove(const QStringList &keys, Fn<void()> done, Fn<void()> fail);
	void cancel();

private:
	void withBot(Fn<void()> done, Fn<void()> fail);
	void invoke(
		const QString &method,
		const QJsonObject &params,
		Fn<void(QByteArray)> done,
		Fn<void()> fail);

	const not_null<Main::Session*> _session;
	MTP::Sender _api;
	UserData *_bot = nullptr;
	base::flat_set<mtpRequestId> _requests;

};

} // namespace Nagram
