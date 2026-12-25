#include "nagram/menu/selection.h"

#include "data/data_peer_id.h"
#include "history/history_inner_widget.h"
#include "history/history_widget.h"
#include "history/view/history_view_list_widget.h"
#include "history/history.h"
#include "history/history_item.h"
#include "lang/lang_keys.h"
#include "window/window_session_controller.h"

#include <utility>

namespace Nagram::Menu {
namespace {

using OrderKey = std::pair<int, MsgId>;

OrderKey InnerKey(const History *migrated, not_null<HistoryItem*> item) {
	return { (migrated && item->history() == migrated) ? 0 : 1, item->id };
}

OrderKey ListKey(FullMsgId id) {
	return { peerIsChannel(id.peer) ? 1 : 0, id.msg };
}

} // namespace

void Selection::Select(HistoryInner *widget, HistoryItem *source) {
	if (!widget || widget->hasSelectRestriction()) {
		return;
	}
	auto selected = widget->_selected;
	const auto selectAll = !source && selected.empty();
	auto minKey = OrderKey();
	auto maxKey = OrderKey();
	if (!source && !selectAll) {
		if (selected.size() < 2) {
			return;
		}
		auto first = true;
		for (const auto &item : selected) {
			const auto key = InnerKey(widget->_migrated, item);
			if (first) {
				minKey = maxKey = key;
				first = false;
			} else {
				if (key < minKey) {
					minKey = key;
				}
				if (key > maxKey) {
					maxKey = key;
				}
			}
		}
	}
	auto views = std::vector<not_null<HistoryItem*>>();
	for (const auto &history : { widget->_migrated, widget->_history.get() }) {
		if (history) {
			for (const auto &block : history->blocks) {
				for (const auto &view : block->messages) {
					views.push_back(view->data());
				}
			}
		}
	}
	for (const auto &item : views) {
		if (!item->canBeSelected()) {
			continue;
		}
		if (source) {
			if (item->from() != source->from()) {
				continue;
			}
		} else if (!selectAll) {
			const auto key = InnerKey(widget->_migrated, item);
			if (key < minKey || key > maxKey) {
				continue;
			}
		}
		if (!selected.contains(item) && selected.size() >= MaxSelectedItems) {
			widget->_controller->showToast(
				tr::lng_nagram_menu_selection_limit(tr::now));
			break;
		}
		widget->changeSelection(&selected, item,
			HistoryInner::SelectAction::Select);
	}
	widget->clearTextSelection();
	widget->_selected = std::move(selected);
	widget->_accessibilitySelectionAnchor = nullptr;
	widget->update();
	widget->_widget->updateTopBarSelection();
}

void Selection::Select(HistoryView::ListWidget *widget, HistoryItem *source) {
	if (!widget || widget->hasSelectRestriction()) {
		return;
	}
	auto selected = widget->_selected;
	const auto selectAll = !source && selected.empty();
	auto minKey = OrderKey();
	auto maxKey = OrderKey();
	if (!source && !selectAll) {
		if (selected.size() < 2) {
			return;
		}
		auto first = true;
		for (const auto &[id, _] : selected) {
			const auto key = ListKey(id);
			if (first) {
				minKey = maxKey = key;
				first = false;
			} else {
				if (key < minKey) {
					minKey = key;
				}
				if (key > maxKey) {
					maxKey = key;
				}
			}
		}
	}
	auto views = std::vector<not_null<HistoryItem*>>();
	for (const auto &view : widget->_items) {
		views.push_back(view->data());
	}
	for (const auto &item : views) {
		if (!widget->_delegate->listIsItemGoodForSelection(item)) {
			continue;
		}
		if (source) {
			if (item->from() != source->from()) {
				continue;
			}
		} else if (!selectAll) {
			const auto key = ListKey(item->fullId());
			if (key < minKey || key > maxKey) {
				continue;
			}
		}
		if (!selected.contains(item->fullId())
			&& selected.size() >= MaxSelectedItems) {
			widget->controller()->showToast(
				tr::lng_nagram_menu_selection_limit(tr::now));
			break;
		}
		widget->changeSelection(selected, item,
			HistoryView::ListWidget::SelectAction::Select);
	}
	widget->clearTextSelection();
	widget->_selected = std::move(selected);
	widget->_accessibilitySelectionAnchor = nullptr;
	widget->pushSelectedItems();
	widget->update();
}

} // namespace Nagram::Menu
