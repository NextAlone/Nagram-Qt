#include "nagram/display/view_refresher.h"

#include "base/call_delayed.h"
#include "base/flat_map.h"
#include "nagram/core/options.h"
#include "data/data_session.h"
#include "history/history_item.h"
#include "main/main_session.h"

#include <algorithm>
#include <memory>
#include <vector>

namespace Nagram {
namespace {

constexpr auto kRefreshChunkSize = std::size_t(128);

struct RefreshBatch {
	std::vector<FullMsgId> ids;
	std::size_t index = 0;
	bool cancelled = false;
};

base::flat_map<Main::Session*, std::shared_ptr<RefreshBatch>> &ActiveBatches() {
	static auto result = base::flat_map<
		Main::Session*,
		std::shared_ptr<RefreshBatch>>();
	return result;
}

void ProcessChunk(
		not_null<Main::Session*> session,
		std::shared_ptr<RefreshBatch> batch) {
	if (batch->cancelled) {
		return;
	}
	auto &data = session->data();
	const auto end = std::min(
		batch->index + kRefreshChunkSize,
		batch->ids.size());
	for (; batch->index < end; ++batch->index) {
		const auto id = batch->ids[batch->index];
		if (const auto item = data.message(id); item && item->mainView()) {
			data.requestItemViewRefresh(item);
			if (const auto refreshed = data.message(id);
				refreshed && refreshed->mainView()) {
				data.requestItemResize(refreshed);
			}
		}
	}
	if (batch->index < batch->ids.size()) {
		base::call_delayed(0, session, [session, batch = std::move(batch)]() mutable {
			ProcessChunk(session, std::move(batch));
		});
	} else {
		auto &batches = ActiveBatches();
		if (const auto it = batches.find(session.get());
			it != batches.end() && it->second == batch) {
			batches.erase(it);
		}
	}
}

} // namespace

void ViewRefresher::Attach(not_null<Main::Session*> session) {
	session->lifetime().add([session] {
		auto &batches = ActiveBatches();
		if (const auto it = batches.find(session.get()); it != batches.end()) {
			it->second->cancelled = true;
			batches.erase(it);
		}
	});
	ForDevice().changes(
	) | rpl::filter([](std::string_view key) {
		return RegisteredOptions().HasFlag(key, Flag::RefreshMessageView);
	}
	) | rpl::on_next([session](std::string_view) {
		Refresh(session->data());
	}, session->lifetime());
	ForAccount(session).changes(
	) | rpl::filter([](std::string_view key) {
		return RegisteredOptions().HasFlag(key, Flag::RefreshMessageView);
	}
	) | rpl::on_next([session](std::string_view) {
		Refresh(session->data());
	}, session->lifetime());
}

void ViewRefresher::Refresh(Data::Session &data) {
	const auto session = not_null(&data.session());
	auto &batches = ActiveBatches();
	if (const auto it = batches.find(session.get()); it != batches.end()) {
		it->second->cancelled = true;
	}
	auto batch = std::make_shared<RefreshBatch>();
	for (const auto &peer : data._messages) {
		for (const auto &message : peer.second) {
			if (message.second->mainView()) {
				batch->ids.push_back(message.second->fullId());
			}
		}
	}
	if (batch->ids.empty()) {
		batches.erase(session.get());
		return;
	}
	batches.insert_or_assign(session.get(), batch);
	ProcessChunk(session, std::move(batch));
}

} // namespace Nagram
