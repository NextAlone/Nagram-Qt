#include "nagram/compose/confirm.h"

#include "data/data_document.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "main/session/session_show.h"
#include "nagram/compose/options.h"
#include "nagram/messages/options.h"
#include "ui/boxes/confirm_box.h"
#include "ui/layers/show.h"

#include <crl/crl_time.h>

namespace Nagram::Compose {
namespace {

constexpr auto kConfirmedTimeout = crl::time(60'000);

struct Confirmed {
	DocumentId id = 0;
	crl::time at = 0;
};

Confirmed LastConfirmed;

// WHY: payment approval re-enters the send, so one confirmation must
// cover the retry of the same document.
[[nodiscard]] bool TakeConfirmed(not_null<DocumentData*> document) {
	const auto matches = (LastConfirmed.id == document->id)
		&& (crl::now() - LastConfirmed.at < kConfirmedTimeout);
	LastConfirmed = {};
	return matches;
}

} // namespace

bool ConfirmBeforeSend(
		std::shared_ptr<Ui::Show> show,
		DocumentData *document,
		Fn<void()> resend) {
	if (!document) {
		return false;
	}
	const auto sticker = document->sticker()
		&& ForDevice().Get(kConfirmSticker);
	const auto gif = !document->sticker()
		&& (document->isAnimation() || document->isGifv())
		&& ForDevice().Get(kConfirmGif);
	if ((!sticker && !gif) || TakeConfirmed(document)) {
		return false;
	}
	const auto id = document->id;
	show->showBox(Ui::MakeConfirmBox({
		.text = sticker
			? tr::lng_nagram_confirm_send_sticker()
			: tr::lng_nagram_confirm_send_gif(),
		.confirmed = [=](Fn<void()> close) {
			close();
			LastConfirmed = { .id = id, .at = crl::now() };
			resend();
		},
		.confirmText = tr::lng_send_button(),
	}));
	return true;
}

bool ConfirmStarsReaction(not_null<const Main::Session*> session) {
	return Messages::PremiumOptionActive(
		session->premium(),
		ForDevice().Get(kConfirmStarsReaction));
}

bool ConfirmPaidReactionBeforeSend(
		std::shared_ptr<Main::SessionShow> show,
		int count,
		Fn<void()> proceed,
		Fn<void()> cancelled) {
	if (count <= 0 || !show || !ConfirmStarsReaction(&show->session())) {
		return false;
	}
	const auto decided = std::make_shared<bool>(false);
	auto text = (count == 1)
		? tr::lng_nagram_confirm_send_stars_reaction_one()
		: tr::lng_nagram_confirm_send_stars_reaction_many(
			lt_amount,
			rpl::single(QString::number(count)));
	show->showBox(Ui::MakeConfirmBox({
		.text = std::move(text),
		.confirmed = [=](Fn<void()> close) {
			if (*decided) {
				close();
				return;
			}
			*decided = true;
			close();
			if (proceed) {
				proceed();
			}
		},
		.cancelled = [=](Fn<void()> close) {
			close();
			if (!*decided) {
				*decided = true;
				if (cancelled) {
					cancelled();
				}
			}
		},
		.confirmText = tr::lng_send_button(),
	}));
	return true;
}

} // namespace Nagram::Compose
