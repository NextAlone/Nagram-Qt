#pragma once

class ImageLocation;
class PeerData;

namespace Nagram::Chats {

void ClearUserpicRefreshRetry(not_null<PeerData*> peer);
[[nodiscard]] bool ConsumeUserpicRefreshRetry(not_null<PeerData*> peer);
[[nodiscard]] Fn<void(bool)> MakeUserpicLoadFailHandler(
	not_null<const PeerData*> peer,
	const ImageLocation &failedLocation);

} // namespace Nagram::Chats
