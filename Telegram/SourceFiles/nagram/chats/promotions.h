#pragma once

#include <rpl/rpl.h>

namespace Dialogs::TopBarSuggestions {
enum class Priority : int;
} // namespace Dialogs::TopBarSuggestions

namespace Nagram::Chats {

[[nodiscard]] bool HideSponsoredMessages();
[[nodiscard]] rpl::producer<bool> HideSponsoredMessagesValue();
[[nodiscard]] bool HideProxySponsor();
[[nodiscard]] bool HidePhoneSuggestion();
[[nodiscard]] bool HideSuggestion(Dialogs::TopBarSuggestions::Priority priority);

} // namespace Nagram::Chats
