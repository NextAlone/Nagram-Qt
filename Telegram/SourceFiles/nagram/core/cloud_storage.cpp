#include "nagram/core/cloud_storage.h"

#include "data/data_session.h"
#include "data/data_user.h"
#include "main/main_session.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

namespace Nagram {
namespace {

// Mini App cloud storage of this bot, the one Nagram for Android uses.
constexpr auto kBotId = uint64(1433866570);

[[nodiscard]] QString BotUsername() {
	return QStringLiteral("NextAloneBot");
}

[[nodiscard]] QJsonObject KeysParams(const QStringList &keys) {
	return QJsonObject{
		{ QStringLiteral("keys"), QJsonArray::fromStringList(keys) },
	};
}

} // namespace

bool ValidCloudStorageKey(const QString &key) {
	if (key.isEmpty() || key.size() > kCloudStorageKeyLimit) {
		return false;
	}
	for (const auto ch : key) {
		const auto code = ch.unicode();
		if (!(code >= 'A' && code <= 'Z')
			&& !(code >= 'a' && code <= 'z')
			&& !(code >= '0' && code <= '9')
			&& (code != '_')
			&& (code != '-')) {
			return false;
		}
	}
	return true;
}

CloudStorage::CloudStorage(not_null<Main::Session*> session)
: _session(session)
, _api(&session->mtp()) {
}

CloudStorage::~CloudStorage() {
	cancel();
}

void CloudStorage::cancel() {
	for (const auto id : base::take(_requests)) {
		_api.request(id).cancel();
	}
}

void CloudStorage::withBot(Fn<void()> done, Fn<void()> fail) {
	if (!_bot) {
		_bot = _session->data().userLoaded(UserId(kBotId));
	}
	if (_bot) {
		done();
		return;
	}
	const auto id = std::make_shared<mtpRequestId>();
	*id = _api.request(MTPcontacts_ResolveUsername(
		MTP_flags(0),
		MTP_string(BotUsername()),
		MTP_string()
	)).done([=](const MTPcontacts_ResolvedPeer &result) {
		_requests.remove(*id);
		const auto &data = result.data();
		_session->data().processUsers(data.vusers());
		_session->data().processChats(data.vchats());
		const auto user = _session->data().userLoaded(UserId(kBotId));
		if (user
			&& user->isBot()
			&& (peerFromMTP(data.vpeer()) == user->id)) {
			_bot = user;
			done();
		} else {
			fail();
		}
	}).fail([=] {
		_requests.remove(*id);
		fail();
	}).send();
	_requests.emplace(*id);
}

void CloudStorage::invoke(
		const QString &method,
		const QJsonObject &params,
		Fn<void(QByteArray)> done,
		Fn<void()> fail) {
	withBot([=] {
		const auto id = std::make_shared<mtpRequestId>();
		*id = _api.request(MTPbots_InvokeWebViewCustomMethod(
			_bot->inputUser(),
			MTP_string(method),
			MTP_dataJSON(MTP_bytes(
				QJsonDocument(params).toJson(QJsonDocument::Compact)))
		)).done([=](const MTPDataJSON &result) {
			_requests.remove(*id);
			done(result.data().vdata().v);
		}).fail([=] {
			_requests.remove(*id);
			fail();
		}).send();
		_requests.emplace(*id);
	}, fail);
}

void CloudStorage::keys(Fn<void(QStringList)> done, Fn<void()> fail) {
	invoke(u"getStorageKeys"_q, {}, [=](const QByteArray &data) {
		const auto document = QJsonDocument::fromJson(data);
		if (!document.isArray()) {
			fail();
			return;
		}
		auto result = QStringList();
		for (const auto &value : document.array()) {
			result.push_back(value.toString());
		}
		done(std::move(result));
	}, fail);
}

void CloudStorage::values(
		const QStringList &keys,
		Fn<void(QHash<QString, QString>)> done,
		Fn<void()> fail) {
	invoke(u"getStorageValues"_q, KeysParams(keys), [=](
			const QByteArray &data) {
		const auto document = QJsonDocument::fromJson(data);
		if (!document.isObject()) {
			fail();
			return;
		}
		const auto object = document.object();
		auto result = QHash<QString, QString>();
		for (const auto &key : keys) {
			result.insert(key, object.value(key).toString());
		}
		done(std::move(result));
	}, fail);
}

void CloudStorage::save(
		const QString &key,
		const QString &value,
		Fn<void()> done,
		Fn<void()> fail) {
	Expects(ValidCloudStorageKey(key));
	Expects(value.size() <= kCloudStorageValueLimit);

	invoke(u"saveStorageValue"_q, QJsonObject{
		{ u"key"_q, key },
		{ u"value"_q, value },
	}, [=](const QByteArray &) {
		done();
	}, fail);
}

void CloudStorage::remove(
		const QStringList &keys,
		Fn<void()> done,
		Fn<void()> fail) {
	invoke(u"deleteStorageValues"_q, KeysParams(keys), [=](
			const QByteArray &) {
		done();
	}, fail);
}

} // namespace Nagram
