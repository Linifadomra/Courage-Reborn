#include "cr/mod/game_api.hpp"

#include "cr/mod/api/anim.hpp"
#include "cr/mod/api/assets_override.hpp"
#include "cr/mod/api/attach.hpp"
#include "cr/mod/api/attention.hpp"
#include "cr/mod/api/actor_class.hpp"
#include "cr/mod/api/audio.hpp"
#include "cr/mod/api/combat.hpp"
#include "cr/mod/api/corpses.hpp"
#include "cr/mod/api/darknut.hpp"
#include "cr/mod/api/pace.hpp"
#include "cr/mod/api/tracks.hpp"
#include "cr/mod/api/custom_items.hpp"
#include "cr/mod/api/cutscenes.hpp"
#include "cr/mod/api/dialog.hpp"
#include "cr/mod/api/enemies.hpp"
#include "cr/mod/api/exits.hpp"
#include "cr/mod/api/game.hpp"
#include "cr/mod/api/game_music.hpp"
#include "cr/mod/api/grass.hpp"
#include "cr/mod/api/hands.hpp"
#include "cr/mod/api/holds.hpp"
#include "cr/mod/api/hud.hpp"
#include "cr/mod/api/input.hpp"
#include "cr/mod/api/microphone.hpp"
#include "cr/mod/api/mounts.hpp"
#include "cr/mod/api/npcs.hpp"
#include "cr/mod/api/mods.hpp"
#include "cr/mod/api/player.hpp"
#include "cr/mod/api/component.hpp"
#include "cr/mod/api/items.hpp"
#include "cr/mod/api/j2d.hpp"
#include "cr/mod/api/layout.hpp"
#include "cr/mod/api/res_redirect.hpp"
#include "cr/mod/api/game_events.hpp"
#include "cr/mod/api/shaders.hpp"
#include "cr/mod/api/spawns.hpp"
#include "cr/mod/api/stage.hpp"
#include "cr/mod/api/travel.hpp"
#include "cr/mod/api/world_actions.hpp"
#include "cr/mod/api/world_labels.hpp"
#include "cr/mod/api/world_props.hpp"
#include "cr/mod/context.hpp"
#include "cr/mod/events.hpp"
#include "cr/mod/lua_util.hpp"
#include "cr/mod/runtime.hpp"

#include <lua.h>
#include <lualib.h>
#include <petrichor/petrichor.h>

#include "prelude_courage_hooks_inc.h"

namespace cr::mod {
    namespace {
    }

    void requireGameReady(lua_State *L, const char *what) {
        if (!gameReady())
            luaL_error(L, "%s: the game is not running yet (wait for pre_frame or scene_load)", what);
    }

    int openCourageHooks(lua_State *L) {
        if (!lua::loadSharedModule(L, "Courage.Hooks", courage_hooks_luau, courage_hooks_luau_len))
            luaL_error(L, "Courage.Hooks: failed to load");
        if (lua_istable(L, -1))
            lua_setreadonly(L, -1, true);
        return 1;
    }

    bool inPlayScene() {
        return gameReady() && events::sceneLoaded();
    }

    void registerGameModules() {
        petrichor::luau_register_module("Courage.Player", openCouragePlayer);
        petrichor::luau_register_module("Courage.World", openCourageWorld);
        petrichor::luau_register_module("Courage.Save", openCourageSave);
        petrichor::luau_register_module("Courage.Actors", openCourageActors);
        petrichor::luau_register_module("Courage.Input", openCourageInput);
        petrichor::luau_register_module("Courage.Camera", openCourageCamera);
        petrichor::luau_register_module("Courage.Assets", openCourageAssets);
        petrichor::luau_register_module("Courage.Game", openCourageGame);
        petrichor::luau_register_module("Courage.Grass", api::openCourageGrass);
        petrichor::luau_register_module("Courage.Hooks", openCourageHooks);
        petrichor::luau_register_module("Courage.Attach", api::openCourageAttach);
        petrichor::luau_register_module("Courage.Anim", api::openCourageAnim);
        petrichor::luau_register_module("Courage.Attention", api::openCourageAttention);
        petrichor::luau_register_module("Courage.Audio", api::openCourageAudio);
        petrichor::luau_register_module("Courage.J2D", api::openCourageJ2d);
        petrichor::luau_register_module("Courage.Shaders", api::openCourageShaders);
        petrichor::luau_register_module("Courage.Layout", api::openCourageLayout);
        petrichor::luau_register_module("Courage.ActorClass", openCourageApiActorClass);
        petrichor::luau_register_module("Courage.Model", openCourageApiModel);
        petrichor::luau_register_module("Courage.Microphone", api::openCourageMicrophone);
        petrichor::luau_register_module("Courage.GameEvents", api::openCourageGameEvents);
        petrichor::luau_register_module("Courage.Mods", api::openCourageMods);
        petrichor::luau_register_module("Courage.Combat", api::openCourageCombat);
        petrichor::luau_register_module("Courage.Hud", api::openCourageHud);
        petrichor::luau_register_module("Courage.Items", api::openCourageItems);
        petrichor::luau_register_module("Courage.Dialog", api::openCourageDialog);
        petrichor::luau_register_module("Courage.Npcs", api::openCourageNpcs);
        petrichor::luau_register_module("Courage.Hands", api::openCourageHands);

        api::AttachmentManager::instance().install();
        api::AnimationManager::instance().install();
        api::AttentionManager::instance().install();
        api::ResRedirectManager::instance().install();
        api::WorldPropManager::instance().install();
        api::WorldLabelManager::instance().install();

        ModuleRegistry::instance().registerModule(&api::AttachmentManager::instance());
        ModuleRegistry::instance().registerModule(&api::AnimationManager::instance());
        ModuleRegistry::instance().registerModule(&api::AttentionManager::instance());
        ModuleRegistry::instance().registerModule(&api::AudioManager::instance());
        ModuleRegistry::instance().registerModule(&api::J2DManager::instance());
        ModuleRegistry::instance().registerModule(&api::ShaderManager::instance());
        ModuleRegistry::instance().registerModule(&api::ResRedirectManager::instance());
        ModuleRegistry::instance().registerModule(&api::AssetsOverrideManager::instance());
        ModuleRegistry::instance().registerModule(&api::LayoutManager::instance());
        ModuleRegistry::instance().registerModule(&api::ComponentManager::instance());
        ModuleRegistry::instance().registerModule(&api::StageManager::instance());
        ModuleRegistry::instance().registerModule(&api::ActorClassManager::instance());
        ModuleRegistry::instance().registerModule(&api::MicrophoneManager::instance());
        ModuleRegistry::instance().registerModule(&api::WorldPropManager::instance());
        ModuleRegistry::instance().registerModule(&api::WorldLabelManager::instance());
        ModuleRegistry::instance().registerModule(&api::WorldActionQueue::instance());
        ModuleRegistry::instance().registerModule(&api::HitEventQueue::instance());
        ModuleRegistry::instance().registerModule(&api::CorpseManager::instance());
        ModuleRegistry::instance().registerModule(&api::PaceManager::instance());
        ModuleRegistry::instance().registerModule(&api::DarknutManager::instance());
        ModuleRegistry::instance().registerModule(&api::TrackManager::instance());
        ModuleRegistry::instance().registerModule(&api::SpawnManager::instance());
        ModuleRegistry::instance().registerModule(&api::DialogManager::instance());
        ModuleRegistry::instance().registerModule(&api::ExitHoldManager::instance());
        ModuleRegistry::instance().registerModule(&api::UnlockedDoorManager::instance());
        ModuleRegistry::instance().registerModule(&api::MountHoldManager::instance());
        ModuleRegistry::instance().registerModule(&api::HoldManager::instance());
        ModuleRegistry::instance().registerModule(&api::CutsceneManager::instance());
        ModuleRegistry::instance().registerModule(&api::GameMusicManager::instance());
        ModuleRegistry::instance().registerModule(&api::GrassManager::instance());
        ModuleRegistry::instance().registerModule(&api::NpcManager::instance());
        ModuleRegistry::instance().registerModule(&api::HandManager::instance());
        ModuleRegistry::instance().registerModule(&api::CustomItemManager::instance());

        addReleaseHandler([](std::string_view modId) {
            ModuleRegistry::instance().notifyModUnload(modId);
        });
        addReleaseHandler(&api::releaseCombat);
        addReleaseHandler(&api::releaseGame);
        addReleaseHandler(&api::releaseHud);
        addReleaseHandler(&api::releaseItems);
        addReleaseHandler(&api::releaseInput);
        addReleaseHandler(&api::releasePlayer);
    }

    void shutdownGameModules() {
        ModuleRegistry::instance().notifyShutdown();
    }
}
