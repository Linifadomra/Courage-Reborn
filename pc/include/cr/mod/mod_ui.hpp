#ifndef CR_MOD_MOD_UI_HPP
#define CR_MOD_MOD_UI_HPP

#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct lua_State;

namespace cr::mod::modui {
    enum class ShowResult {
        Shown,
        Queued,
        NoBundle,
    };

    enum class ItemResult {
        Added,
        Replaced,
        LimitReached,
    };

    struct ItemFields {
        std::string label;
        std::string hint;
        std::string scope;
        std::string icon;
        std::string group;
        std::string key;
        std::string badge;
        double order = 0.0;
    };

    struct ItemPatch {
        std::optional<std::string> label;
        std::optional<std::string> hint;
        std::optional<std::string> icon;
        std::optional<std::string> key;
        std::optional<std::string> badge;
    };

    ShowResult showPanel(std::string_view modId);

    bool hidePanel(std::string_view modId);

    ShowResult showPopup(std::string_view modId);

    bool hidePopup(std::string_view modId);

    bool panelShown(std::string_view modId);

    bool validModId(std::string_view modId);

    bool popupShown(std::string_view modId);

    void showToast(std::string_view modId, std::string_view title, std::string_view detail, std::string_view tone);

    void setState(std::string_view modId, std::string_view json);

    const std::string *findState(std::string_view modId);

    ItemResult registerItem(std::string_view modId, std::string_view id, ItemFields fields);

    bool updateItem(std::string_view modId, std::string_view id, const ItemPatch &patch);

    void setProfile(std::string_view modId, std::string_view json);

    bool clearProfile(std::string_view modId);

    bool unregisterItem(std::string_view modId, std::string_view id);

    void unregisterItems(std::string_view modId);

    bool overridableTarget(std::string_view target);

    void overrideItem(std::string_view modId, std::string_view target, std::string_view id, std::string_view label,
                      std::string_view hint);

    bool clearOverride(std::string_view modId, std::string_view target);

    void registerModules();

    void deliverQueued();

    void releaseMod(std::string_view modId);

    void reset();

    int openCourageUi(lua_State *L);

    int openCourageSettings(lua_State *L);
}

#endif
