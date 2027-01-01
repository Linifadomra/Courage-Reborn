#include "cr/ui/bridge/module.hpp"

#include "cr/mod/runtime.hpp"
#include "cr/ui/overlay.hpp"
#include "cr/ui/session.hpp"

#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace cr::ui::bridge {
    namespace {
        constexpr float kModToastSeconds = 3.6f;

        class ModUi final : public Module {
        public:
            ModUi() {
                answer("modui/popup/active", &ModUi::activePopups);
                answer("modui/popup/bundle", &ModUi::popupBundle);
                answer("modui/panel/active", &ModUi::activePanel);
                answer("modui/panel/bundle", &ModUi::panelBundle);
                answer("modui/state", &ModUi::getState);
                answer("modui/items", &ModUi::items);
                on("modui/emit", &ModUi::onEmit);
                on("modui/item", &ModUi::onItem);
                on("modui/show", &ModUi::onShow);
                on("modui/hide", &ModUi::onHide);

                token_ = mod::subscribeUiEvents([this](const mod::UiEvent &event) {
                    onUiEvent(event);
                });

                mod::uiTakePendingShows();
            }

            ~ModUi() override {
                if (token_) {
                    mod::unsubscribeUiEvents(token_);
                    token_ = 0;
                }
            }

            void tick(float) override {
                std::vector<Json> queued;
                bool itemsChanged = false;
                {
                    std::lock_guard lock(mutex_);
                    queued.swap(pendingEvents_);
                    std::swap(itemsChanged, itemsChanged_);
                }
                for (const auto &ev: queued) {
                    if (ev.value("type", "") == "modui/toast")
                        overlay().holdOpen(kModToastSeconds);
                    emit(ev);
                }
                if (itemsChanged) {
                    Json event = itemsJson();
                    event["type"] = "modui/items";
                    emit(event);
                }
                syncPanelMenu();
            }

        private:
            void syncPanelMenu() {
                if (!overlay().visible())
                    ownsMenu_ = false;
                std::string panel = mod::uiActivePanel();
                if (panel == shownPanel_)
                    return;
                shownPanel_ = std::move(panel);
                if (shownPanel_.empty()) {
                    if (ownsMenu_)
                        overlay().closeMenu();
                    ownsMenu_ = false;
                } else if (phase() == Phase::Game && !overlay().visible()) {
                    overlay().openMenu("/panel");
                    ownsMenu_ = true;
                }
            }

            void onUiEvent(const mod::UiEvent &event) {
                std::lock_guard lock(mutex_);
                switch (event.type) {
                    case mod::UiEventType::Show:
                        pendingEvents_.push_back({{"type", "modui/panel/show"}, {"modId", event.modId}});
                        break;
                    case mod::UiEventType::Hide:
                        pendingEvents_.push_back({{"type", "modui/panel/hide"}});
                        break;
                    case mod::UiEventType::PopupShow:
                        pendingEvents_.push_back({{"type", "modui/popup/show"}, {"modId", event.modId}});
                        break;
                    case mod::UiEventType::PopupHide:
                        pendingEvents_.push_back({{"type", "modui/popup/hide"}, {"modId", event.modId}});
                        break;
                    case mod::UiEventType::State:
                        pendingEvents_.push_back({
                            {"type", "modui/state"},
                            {"modId", event.modId},
                            {"state", event.stateJson.empty() ? "{}" : event.stateJson},
                        });
                        break;
                    case mod::UiEventType::Toast:
                        pendingEvents_.push_back({
                            {"type", "modui/toast"},
                            {"modId", event.modId},
                            {"title", event.title},
                            {"detail", event.detail},
                            {"tone", event.tone},
                        });
                        break;
                    case mod::UiEventType::Items:
                        itemsChanged_ = true;
                        break;
                }
            }

            static Json itemsJson() {
                Json itemList = Json::array();
                for (const mod::ModUiItem &item: mod::uiItems()) {
                    itemList.push_back({
                        {"uiId", item.id},
                        {"modId", item.modId},
                        {"itemId", item.itemId},
                        {"label", item.label},
                        {"hint", item.hint},
                        {"scope", item.scope},
                        {"icon", item.icon},
                        {"group", item.group},
                        {"key", item.key},
                        {"badge", item.badge},
                        {"order", item.order},
                    });
                }
                Json overrideList = Json::array();
                for (const mod::ModUiOverride &entry: mod::uiOverrides()) {
                    overrideList.push_back({
                        {"target", entry.target},
                        {"modId", entry.modId},
                        {"itemId", entry.itemId},
                        {"label", entry.label},
                        {"hint", entry.hint},
                    });
                }
                Json profileList = Json::array();
                for (const mod::ModUiProfile &entry: mod::uiProfiles()) {
                    Json profile = Json::parse(entry.json, nullptr, false);
                    if (!profile.is_object())
                        profile = Json::object();
                    profile["modId"] = entry.modId;
                    profileList.push_back(std::move(profile));
                }
                return {
                    {"items", std::move(itemList)},
                    {"overrides", std::move(overrideList)},
                    {"profiles", std::move(profileList)},
                };
            }

            static Json items(const Json &) {
                return itemsJson();
            }

            static Json activePanel(const Json &) {
                return {{"modId", mod::uiActivePanel()}};
            }

            static Json activePopups(const Json &) {
                return {{"popups", mod::uiActivePopups()}};
            }

            static Json getState(const Json &req) {
                return {{"state", mod::uiStateJson(req.value("modId", ""))}};
            }

            static Json readBundle(const Json &req, bool popup) {
                std::string bundle;
                if (!mod::uiReadBundle(req.value("modId", ""), popup, bundle))
                    return {{"ok", false}, {"bundle", ""}};
                return {{"ok", true}, {"bundle", std::move(bundle)}};
            }

            static Json panelBundle(const Json &req) {
                return readBundle(req, false);
            }

            static Json popupBundle(const Json &req) {
                return readBundle(req, true);
            }

            static void onShow(const Json &msg) {
                mod::uiShow(msg.value("modId", ""));
            }

            static void onHide(const Json &) {
                mod::uiHide();
            }

            static void onItem(const Json &msg) {
                const std::string itemId = msg.value("itemId", "");
                if (!itemId.empty())
                    mod::uiEmit(msg.value("modId", ""), "item/" + itemId, "{}");
            }

            static void onEmit(const Json &msg) {
                std::string dataJson = "{}";
                if (msg.contains("data")) {
                    if (msg["data"].is_string())
                        dataJson = msg["data"].get<std::string>();
                    else
                        dataJson = msg["data"].dump();
                }
                mod::uiEmit(msg.value("modId", ""), msg.value("action", ""), std::move(dataJson));
            }

            int token_ = 0;
            std::mutex mutex_;
            std::vector<Json> pendingEvents_;
            bool itemsChanged_ = false;
            std::string shownPanel_;
            bool ownsMenu_ = false;
        };

        CR_BRIDGE_MODULE(ModUi)
    }
}
