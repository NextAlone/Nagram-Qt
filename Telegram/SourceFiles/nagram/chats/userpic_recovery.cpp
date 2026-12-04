#include "nagram/chats/userpic_recovery.h"

#include "apiwrap.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "main/main_session.h"
#include "ui/image/image_location.h"

namespace Nagram::Chats {
namespace {

constexpr auto kUserpicFailedRefreshTimeout = 5 * 60 * crl::time(1000);

struct UserpicRefreshState {
	PhotoId failedPhotoId = 0;
	crl::time lastRefresh = 0;
	bool retryAfterFull = false;
};

using UserpicRefreshMap = base::flat_map<PeerId, UserpicRefreshState>;

[[nodiscard]] base::flat_map<
	not_null<Main::Session*>,
	std::unique_ptr<UserpicRefreshMap>> &UserpicRefreshMaps() {
	static auto result = base::flat_map<
		not_null<Main::Session*>,
		std::unique_ptr<UserpicRefreshMap>>();
	return result;
}

[[nodiscard]] UserpicRefreshMap *FindUserpicRefreshStates(
		not_null<Main::Session*> session) {
	auto &maps = UserpicRefreshMaps();
	const auto i = maps.find(session);
	return (i != end(maps)) ? i->second.get() : nullptr;
}

[[nodiscard]] UserpicRefreshMap &EnsureUserpicRefreshStates(
		not_null<Main::Session*> session) {
	if (const auto existing = FindUserpicRefreshStates(session)) {
		return *existing;
	}
	const auto result = UserpicRefreshMaps().emplace(
		session,
		std::make_unique<UserpicRefreshMap>()).first->second.get();
	session->lifetime().add([session] {
		UserpicRefreshMaps().remove(session);
	});
	return *result;
}

void HandleUserpicLoadFailed(
		not_null<PeerData*> peer,
		PhotoId failedPhotoId,
		const ImageLocation &failedLocation) {
	if (!peer->hasUserpic()
		|| !failedPhotoId
		|| peer->userpicPhotoUnknown()
		|| peer->userpicPhotoId() != failedPhotoId
		|| peer->userpicLocation() != failedLocation) {
		return;
	}
	if (const auto active = peer->activeUserpicView().cloud
		; active && !active->isNull()) {
		return;
	}
	if (const auto user = peer->asUser(); user && user->isInaccessible()) {
		return;
	} else if (const auto chat = peer->asChat()
		; chat && (chat->isForbidden() || chat->isDeactivated())) {
		return;
	} else if (const auto channel = peer->asChannel()
		; channel && channel->isForbidden()) {
		return;
	}
	auto &state = EnsureUserpicRefreshStates(&peer->session())[peer->id];
	const auto now = crl::now();
	if (state.failedPhotoId == failedPhotoId
		&& state.lastRefresh
		&& now < state.lastRefresh + kUserpicFailedRefreshTimeout) {
		return;
	}
	state.failedPhotoId = failedPhotoId;
	state.lastRefresh = now;
	state.retryAfterFull = true;
	peer->session().api().requestFullPeer(peer);
}

} // namespace

void ClearUserpicRefreshRetry(not_null<PeerData*> peer) {
	if (const auto states = FindUserpicRefreshStates(&peer->session())) {
		if (const auto i = states->find(peer->id); i != end(*states)) {
			i->second.retryAfterFull = false;
		}
	}
}

bool ConsumeUserpicRefreshRetry(not_null<PeerData*> peer) {
	if (const auto states = FindUserpicRefreshStates(&peer->session())) {
		if (const auto i = states->find(peer->id)
			; i != end(*states) && i->second.retryAfterFull) {
			i->second.retryAfterFull = false;
			return true;
		}
	}
	return false;
}

Fn<void(bool)> MakeUserpicLoadFailHandler(
		not_null<const PeerData*> peer,
		const ImageLocation &failedLocation) {
	const auto failedPhotoId = peer->userpicPhotoId();
	const auto weak = base::make_weak(&peer->session());
	const auto peerId = peer->id;
	return [=](bool) {
		crl::on_main(weak, [=] {
			if (const auto strong = weak.get()) {
				if (const auto loaded = strong->data().peerLoaded(peerId)) {
					HandleUserpicLoadFailed(
						loaded,
						failedPhotoId,
						failedLocation);
				}
			}
		});
	};
}

} // namespace Nagram::Chats
