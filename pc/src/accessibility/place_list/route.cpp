#include "route.hpp"

#include "d/actor/d_a_horse.h"
#include "d/actor/d_a_player.h"
#include "d/d_bg_s_gnd_chk.h"
#include "d/d_bg_s_lin_chk.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_mng.h"

#include "../ground.hpp"
#include "../places.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <optional>
#include <queue>
#include <unordered_map>
#include <utility>
#include <vector>

namespace cr::accessibility::placelist::route {
namespace {

using Clock = std::chrono::steady_clock;
using OpenNode = std::pair<f32, int>;

constexpr f32 kCellSize = 100.0f;
constexpr f32 kPathHalfWidth = 30.0f;
constexpr f32 kMaxRises[] = {ground::kSameFloorHeight, 250.0f};
constexpr f32 kMaxDropHeight = 350.0f;
constexpr f32 kPassedDist = 90.0f;
constexpr f32 kClimbStartDist = 45.0f;
constexpr f32 kGoalMovedDist = 150.0f;
constexpr f32 kMovedOnDist = 300.0f;
constexpr f32 kMaxShortcutDist = 1000.0f;
constexpr size_t kMaxNodes = 20000;
constexpr size_t kShortcutPoints = 5;
constexpr auto kSearchTimeLimit = std::chrono::microseconds(300);
constexpr auto kShortcutInterval = std::chrono::milliseconds(200);
constexpr auto kLostTimeout = std::chrono::seconds(1);

struct Node {
    cXyz position;
    int from = -1;
    f32 cost = 0.0f;
    const char* climb = nullptr;
    bool isClosed = false;
};

struct Search {
    cXyz goal;
    Cue cue;
    std::vector<Node> nodes;
    std::unordered_map<u64, int> cells;
    std::priority_queue<OpenNode, std::vector<OpenNode>, std::greater<> > open;
    int nearest = 0;
    f32 nearestRemaining = G_CM3D_F_INF;
};

struct Route {
    cXyz goal;
    std::vector<Node> points;
    bool isPartial;
    Clock::time_point lastReachable = Clock::now();
    Clock::time_point nextShortcutCheck = Clock::now() + kSearchTimeLimit;
    size_t index = 0;
    bool hasEnded = false;
};

std::optional<Search> s_search;
std::optional<Route> s_route;

bool isPathClear(const cXyz& from, const cXyz& to) {
    dBgS_LinkLinChk line;
    return !ground::isBlocked(from, to, std::max(from.y, to.y) + ground::kChestHeight, line);
}

bool hasFloor(const cXyz& from, const cXyz& to) {
    for (const f32 part : {0.25f, 0.5f, 0.75f}) {
        cXyz between = from + (to - from) * part;
        between.y = std::max(from.y, to.y) + ground::kChestHeight;
        if (ground::getFloorHeight(between) < std::min(from.y, to.y) - kMaxDropHeight) {
            return false;
        }
    }
    return true;
}

u64 cellKey(const cXyz& position) {
    const auto part = [](f32 value, f32 size) {
        return static_cast<u64>(std::llround(value / size)) & 0x1FFFFF;
    };
    return part(position.x, kCellSize) << 42 | part(position.z, kCellSize) << 21 |
           part(position.y, ground::kSameFloorHeight);
}

bool isCheaper(const cXyz& position, f32 cost) {
    const auto cell = s_search->cells.find(cellKey(position));
    if (cell == s_search->cells.end()) {
        return true;
    }
    const Node& node = s_search->nodes[cell->second];
    return !node.isClosed && node.cost > cost;
}

std::optional<cXyz> findStep(const cXyz& from, f32 x, f32 z, const Node* searched = nullptr) {
    for (const f32 rise : kMaxRises) {
        const cXyz to(x, ground::getFloorHeight({x, from.y + rise + 20.0f, z}), z);
        if (to.y - from.y <= rise && from.y - to.y <= kMaxDropHeight &&
            (!searched || isCheaper(to, searched->cost + (to - from).absXZ())) &&
            isPathClear(from, to) && ground::canClimbTo(from, to) && hasFloor(from, to))
        {
            return to;
        }
    }
    return std::nullopt;
}

bool isDropOff(const cXyz& from, f32 x, f32 z) {
    return from.y - ground::getFloorHeight({x, from.y + ground::kSameFloorHeight, z}) >
               ground::kSameFloorHeight &&
           isPathClear(from, {x, from.y, z});
}

bool canWalkStraight(const cXyz& from, const cXyz& to) {
    const cXyz delta = to - from;
    if (delta.absXZ() > kMaxShortcutDist) {
        return false;
    }
    const int pieces = static_cast<int>(std::ceil(delta.absXZ() / kCellSize));
    const cXyz side = cXyz(delta.z, 0.0f, -delta.x) * (kPathHalfWidth / delta.absXZ());
    cXyz here = from;
    for (int piece = 1; piece <= pieces; piece++) {
        const cXyz goal = from + delta * (static_cast<f32>(piece) / pieces);
        const auto next = findStep(here, goal.x, goal.z);
        if (!next || std::abs(next->y - here.y) > ground::kStepHeight ||
            !isPathClear(here + side, *next + side) || !isPathClear(here - side, *next - side) ||
            isDropOff(*next, next->x + 2.0f * side.x, next->z + 2.0f * side.z) ||
            isDropOff(*next, next->x - 2.0f * side.x, next->z - 2.0f * side.z))
        {
            return false;
        }
        here = *next;
    }
    return std::abs(here.y - to.y) <= ground::kStepHeight;
}

void addNode(const cXyz& position, int from, f32 cost, const char* climb = nullptr) {
    if (!isCheaper(position, cost)) {
        return;
    }
    Search& search = *s_search;
    const auto [cell, isNew] =
        search.cells.try_emplace(cellKey(position), static_cast<int>(search.nodes.size()));
    if (isNew) {
        search.nodes.emplace_back();
    }
    search.nodes[cell->second] = {position, from, cost, climb};
    const cXyz remaining = search.goal - position;
    search.open.push(
        {cost + remaining.absXZ() * 1.4f + std::abs(remaining.y) * 0.5f, cell->second});
}

bool isClimbable(const cXyz& foot, const cXyz& head, f32 top) {
    dBgS_LinkLinChk line;
    for (f32 y = foot.y + ground::kChestHeight; y < top; y += ground::kKneeHeight) {
        const int code =
            ground::isBlocked(foot, head, y, line) ? dComIfG_Bgsp().GetWallCode(line) : 0;
        if ((code != 1 && code != 4 && code != 5) || !ground::isVerticalWall(dBgS_GetNY(line))) {
            return false;
        }
    }
    return true;
}

void addClimbs(int index) {
    const Node node = s_search->nodes[index];
    for (const places::Climb& climb : places::findClimbs(node.position, 2.0f * kCellSize)) {
        if ((climb.position - node.position).absXZ() >
            ground::kSameFloorHeight + ground::kStandDist)
        {
            continue;
        }
        const cXyz standOffset = climb.normal * ground::kStandDist;
        cXyz foot = climb.position + standOffset;
        foot.y = ground::getFloorHeight({foot.x, climb.bottom + ground::kSameFloorHeight, foot.z});
        cXyz head = climb.position - standOffset;
        head.y = ground::getFloorHeight({head.x, climb.top + ground::kSameFloorHeight, head.z});
        const bool isDown = node.position.abs2(head) < node.position.abs2(foot);
        const cXyz& start = isDown ? head : foot;
        const cXyz& end = isDown ? foot : head;
        const f32 toStart = node.cost + node.position.abs(start);
        const f32 cost = toStart + head.y - foot.y + 200.0f;
        if (head.y > climb.top - ground::kSameFloorHeight &&
            node.position.abs(start) < ground::kSameFloorHeight && isCheaper(end, cost) &&
            isPathClear(node.position, start) && isClimbable(foot, head, climb.top))
        {
            s_search->nodes.push_back({start, index, toStart, nullptr, true});
            addNode(end, static_cast<int>(s_search->nodes.size()) - 1, cost, climb.names[isDown]);
        }
    }
}

void expandNode(int index) {
    const Node node = s_search->nodes[index];
    const cXyz& from = node.position;
    const f32 x = std::round(from.x / kCellSize) * kCellSize;
    const f32 z = std::round(from.z / kCellSize) * kCellSize;
    for (const f32 dx : {-kCellSize, 0.0f, kCellSize}) {
        for (const f32 dz : {-kCellSize, 0.0f, kCellSize}) {
            if (const auto to = findStep(from, x + dx, z + dz, &node)) {
                addNode(*to, index, node.cost + (*to - from).absXZ());
            }
        }
    }
    addClimbs(index);
}

void finishSearch(int last, bool isPartial) {
    Route route{.goal = s_search->goal, .isPartial = isPartial};
    if (!isPartial) {
        route.points.push_back({s_search->goal, -1, s_search->nodes[last].cost});
    }
    for (int index = last; index >= 0; index = s_search->nodes[index].from) {
        route.points.push_back(s_search->nodes[index]);
    }
    std::ranges::reverse(route.points);
    const cXyz& playerPos = dComIfGp_getPlayer(0)->current.pos;
    route.index =
        std::ranges::min_element(
            route.points, {}, [&](const Node& point) { return point.position.abs2(playerPos); }) -
        route.points.begin();
    s_route = std::move(route);
    s_search.reset();
}

void continueSearch() {
    const Clock::time_point end = Clock::now() + kSearchTimeLimit;
    while (Clock::now() < end) {
        if (s_search->open.empty() || s_search->nodes.size() > kMaxNodes) {
            finishSearch(s_search->nearest, true);
            return;
        }
        const int index = s_search->open.top().second;
        s_search->open.pop();
        Node& node = s_search->nodes[index];
        if (node.isClosed) {
            continue;
        }
        node.isClosed = true;
        const cXyz delta = s_search->goal - node.position;
        const f32 remaining = delta.absXZ() + std::abs(delta.y);
        dBgS_LinkLinChk line;
        const auto isGoal = [&] {
            const fopAc_ac_c* actor = dComIfG_Bgsp().GetActorPointer(line);
            return (actor && actor->current.pos.abs(s_search->goal) < 1.0f) ||
                   (line.GetCross() - s_search->goal).absXZ() <
                       (s_search->cue == Cue::Door ? 45.0f : 10.0f);
        };
        if (delta.absXZ() < 155.0f && std::abs(delta.y) < 200.0f &&
            hasFloor(node.position, s_search->goal) &&
            (!ground::isBlocked(node.position, s_search->goal,
                                std::max(node.position.y, s_search->goal.y) + ground::kChestHeight,
                                line) ||
             isGoal()))
        {
            finishSearch(index, false);
            return;
        }
        if (remaining < s_search->nearestRemaining) {
            s_search->nearest = index;
            s_search->nearestRemaining = remaining;
        }
        expandNode(index);
    }
}

void startSearch(const cXyz& playerPos, const cXyz& goal, Cue cue) {
    s_search = Search{.goal = goal, .cue = cue};
    s_search->nodes.reserve(kMaxNodes);
    addNode(playerPos, -1, 0.0f);
}

bool isNear(const cXyz& playerPos, const Node& point, f32 range = kPassedDist) {
    const cXyz delta = point.position - playerPos;
    return delta.absXZ() < range && std::abs(delta.y) < ground::kSameFloorHeight;
}

void advanceRoute(const cXyz& playerPos, bool isStanding) {
    Route& route = *s_route;
    const size_t last = route.points.size() - 1;
    while (route.index < last && isNear(playerPos, route.points[route.index])) {
        const Node& after = route.points[route.index + 1];
        if (!isNear(playerPos, route.points[route.index], kClimbStartDist) &&
            (after.climb || !findStep(playerPos, after.position.x, after.position.z)))
        {
            break;
        }
        route.index++;
    }
    const Clock::time_point now = Clock::now();
    const bool isClimb = route.points[route.index].climb && !daPy_py_c::checkNowWolf() &&
                         (!isStanding || isNear(playerPos, route.points[route.index - 1]));
    if (now >= route.nextShortcutCheck && !isClimb && !s_search) {
        route.nextShortcutCheck = now + kShortcutInterval;
        for (size_t index = std::min(last, route.index + kShortcutPoints) + 1;
             index-- > route.index;)
        {
            if (canWalkStraight(playerPos, route.points[index].position)) {
                route.index = index;
                route.lastReachable = now;
                break;
            }
        }
    }
    const cXyz& next = route.points[route.index].position;
    if (isClimb ||
        ((next - playerPos).absXZ() < 2.0f * kCellSize && findStep(playerPos, next.x, next.z)))
    {
        route.lastReachable = now;
    }
}

}  // namespace

Waypoint getNextWaypoint(const cXyz& goal, Cue cue) {
    const fopAc_ac_c* rider = dComIfGp_getPlayer(0);
    cXyz playerPos = (dComIfGp_getLinkPlayer()->checkHorseRide() ? dComIfGp_getHorseActor() : rider)
                         ->current.pos;
    const f32 straight = goal.abs(playerPos);
    const f32 floor =
        ground::getFloorHeight({playerPos.x, playerPos.y + ground::kChestHeight, playerPos.z});
    const bool isStanding = playerPos.y - floor < ground::kSameFloorHeight;
    if (isStanding) {
        playerPos.y = floor;
    }
    if (s_search) {
        continueSearch();
    }
    if (!s_route) {
        if (!s_search && isStanding) {
            startSearch(playerPos, goal, cue);
        }
        return {goal, straight};
    }
    advanceRoute(playerPos, isStanding);
    Route& route = *s_route;
    route.hasEnded |= route.isPartial && isNear(playerPos, route.points.back());
    const bool isLost = Clock::now() - route.lastReachable > kLostTimeout;
    const bool isOver =
        route.hasEnded ? route.points.front().position.abs(playerPos) > kMovedOnDist : isLost;
    const bool hasMoved = cue < Cue::Exit && route.goal.abs(goal) > kGoalMovedDist;
    if (!s_search && isStanding && (isOver || hasMoved)) {
        startSearch(playerPos, goal, cue);
    }
    if (route.hasEnded || isLost) {
        return {goal, straight, nullptr, route.isPartial};
    }
    const Node& next = route.points[route.index];
    if (next.climb) {
        const cXyz& foot = route.points[route.index - 1].position;
        const cXyz wall((foot.x + next.position.x) * 0.5f, foot.y,
                        (foot.z + next.position.z) * 0.5f);
        return {wall, wall.abs(playerPos), next.climb, route.isPartial};
    }
    const f32 remaining = next.position.abs(playerPos) + route.points.back().cost - next.cost;
    return {next.position, route.isPartial ? straight : remaining, nullptr, route.isPartial};
}

void clear() {
    s_search.reset();
    s_route.reset();
}

}  // namespace cr::accessibility::placelist::route
