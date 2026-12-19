#include "nagram/messages/reactions.h"

#include "nagram/core/options.h"
#include "nagram/messages/options.h"
#include "nagram/messages/content.h"
#include "data/data_peer.h"
#include "data/data_message_reactions.h"
#include "history/history_item.h"
#include "history/history.h"
#include "history/view/history_view_element.h"
#include "history/view/reactions/history_view_reactions.h"
#include "history/view/reactions/history_view_reactions_button.h"
#include "main/main_session.h"

namespace Nagram::Messages {

bool ReactionsHidden(not_null<const PeerData*> peer) {
	auto &options = ForDevice();
	return options.Get(kHideReactions)
		|| options.Get(peer->isUser()
			? kHidePrivateReactions
			: peer->isBroadcast()
			? kHideChannelReactions
			: kHideGroupReactions);
}

bool HideChannelStarsReaction(not_null<const Main::Session*> session) {
	return PremiumOptionActive(
		session->premium(),
		ForDevice().Get(kHideChannelStarsReaction));
}

void StripHiddenChannelPaidReactions(
		not_null<const Main::Session*> session,
		Data::PossibleItemReactionsRef &result) {
	if (!HideChannelStarsReaction(session)) {
		return;
	}
	result.recent.erase(
		ranges::remove_if(result.recent, [](not_null<const Data::Reaction*> r) {
			return r->id.paid();
		}),
		result.recent.end());
}

HistoryView::Reactions::InlineListData FilterInlineReactions(
		not_null<HistoryView::Element*> view,
		HistoryView::Reactions::InlineListData data) {
	if (ReactionsHidden(view->data()->history()->peer)) {
		data.reactions.clear();
	}
	return data;
}

HistoryView::Reactions::ButtonParameters FilterReactionButton(
		not_null<const PeerData*> peer,
		HistoryView::Reactions::ButtonParameters parameters) {
	return ReactionsHidden(peer)
		? HistoryView::Reactions::ButtonParameters()
		: parameters;
}

Data::PossibleItemReactionsRef MenuReactions(
		not_null<HistoryItem*> item) {
	if (ForDevice().Get(kHideReactionMenu)
		|| (item->reactionsAreTags() && HideSavedTags())) {
		return Data::PossibleItemReactionsRef();
	}
	auto result = Data::LookupPossibleReactions(item, true);
	StripHiddenChannelPaidReactions(&item->history()->session(), result);
	return result;
}

bool AllowReactionSelector(bool hasSelection) {
	return !hasSelection
		|| !ForDevice().Get(kHideReactionMenuWhenSelecting);
}

bool WhoReactedAtTop() {
	return ForDevice().Get(kMoveWhoReactedToTop);
}

} // namespace Nagram::Messages
