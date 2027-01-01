#include "route.hpp"

#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_horse.h"
#include "d/actor/d_a_player.h"
#include "d/d_bg_s_gnd_chk.h"
#include "d/d_bg_s_lin_chk.h"
#include "d/d_bg_s_roof_chk.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_mng.h"

#include "../places.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <optional>
#include <queue>
#include <utility>
#include <vector>

namespace cr::accessibility::placelist::route {
namespace {

using Clock = std::chrono::steady_clock;
using Open = std::pair<f32, int>;

constexpr f32 kCell = 100.0f;
constexpr f32 kChest = 70.0f;
constexpr f32 kKnee = 45.0f;
constexpr f32 kHalfWidth = 30.0f;
constexpr f32 kEasyRise = 60.0f;
constexpr f32 kLevel = 150.0f;
constexpr f32 kMostRises[] = {kLevel, 220.0f};
constexpr f32 kMostDrop = 350.0f;
constexpr f32 kSwimmerRise = 35.0f;
constexpr f32 kStand = 60.0f;
constexpr f32 kAutoStep = 30.01f;
constexpr f32 kPassed = 90.0f;
constexpr f32 kFootReach = 45.0f;
constexpr f32 kMoved = 150.0f;
constexpr f32 kGoneOn = 300.0f;
constexpr f32 kFarthestLook = 1000.0f;
constexpr size_t kMostNodes = 20000;
constexpr size_t kCells = 1 << 16;
constexpr size_t kLookAhead = 5;
constexpr auto kSlice = std::chrono::microseconds(300);
constexpr auto kLookPause = std::chrono::milliseconds(200);
constexpr auto kLostPause = std::chrono::seconds(1);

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
    std::vector<int> cells = std::vector<int>(kCells, -1);
    std::priority_queue<Open, std::vector<Open>, std::greater<> > open;
    int nearest = 0;
    f32 nearestLeft = G_CM3D_F_INF;
};

struct Route {
    cXyz goal;
    std::vector<Node> points;
    bool isPartial;
    Clock::time_point lastReachable = Clock::now();
    Clock::time_point nextLook = Clock::now() + kSlice;
    size_t index = 0;
    bool hasEnded = false;
};

std::optional<Search> s_search;
std::optional<Route> s_route;

bool isBlocked(const cXyz& from, const cXyz& to, f32 height, dBgS_LinkLinChk& line) {
    const cXyz start(from.x, height, from.z);
    const cXyz end(to.x, height, to.z);
    line.Set(&start, &end, nullptr);
    return dComIfG_Bgsp().LineCross(&line);
}

bool isOpen(const cXyz& from, const cXyz& to) {
    dBgS_LinkLinChk line;
    return !isBlocked(from, to, std::max(from.y, to.y) + kChest, line);
}

bool isUpright(const dBgS_LinkLinChk& line) {
    return std::abs(dBgS_GetNY(line)) <= 0.05f;
}

bool isLedge(const cXyz& feet, const cXyz& wall, const cXyz& out) {
    dBgS& collision = dComIfG_Bgsp();
    const f32 hang =
        feet.y + (daPy_py_c::checkNowWolf() ? daAlinkHIO_wlWallHang_c0::m.mClimbHeight :
                                              daAlinkHIO_wallHang_c0::m.jump_hang_height);
    const auto floorAt = [&](const cXyz& spot, dBgS_LinkGndChk& ground) {
        const cXyz above(spot.x, hang, spot.z);
        ground.SetPos(&above);
        return collision.GroundCross(&ground);
    };
    dBgS_LinkGndChk lip;
    dBgS_LinkGndChk other;
    const f32 top = floorAt(wall - out * 1.5f, lip);
    if (top - places::floorBelow({wall.x + out.x, top, wall.z + out.z}) < kAutoStep) {
        return true;
    }
    dBgS_LinkLinChk line;
    if (top < feet.y || !cBgW_CheckBGround(dBgS_GetNY(lip)) ||
        std::abs(floorAt(wall - out * 7.5f, other) - top) >= kAutoStep ||
        (collision.GetGroundCode(lip) != 6 &&
         isBlocked(wall + out * 10.0f, wall - out * 36.5f, top + kAutoStep, line)))
    {
        return false;
    }
    if (isBlocked(feet, wall - out * 50.0f, hang, line)) {
        cM3dGPla behind;
        collision.GetTriPla(line, &behind);
        if (floorAt(line.GetCross() + behind.mNormal * 25.0f, other) <= feet.y + kAutoStep ||
            !cBgW_CheckBGround(dBgS_GetNY(other)))
        {
            return false;
        }
    }
    dBgS_LinkRoofChk roof;
    roof.SetPos(feet);
    return collision.RoofChk(&roof) > hang + 10.0f;
}

bool canRise(const cXyz& from, const cXyz& to) {
    const f32 rise = to.y - from.y;
    if (rise <= kSwimmerRise) {
        return true;
    }
    dBgS_LinkLinChk line;
    const bool isWall =
        isBlocked(from, to, from.y + kKnee, line) && (isUpright(line) || places::isSlide(line));
    cM3dGPla wall;
    cXyz feet = from;
    cXyz top = to;
    if (isWall) {
        dComIfG_Bgsp().GetTriPla(line, &wall);
        feet = line.GetCross() + wall.mNormal * kStand;
        feet.y = places::floorBelow(feet);
        top = line.GetCross() - wall.mNormal * 7.5f;
    }
    top.y = to.y + kChest;
    dBgS_LinkGndChk ground;
    ground.SetPos(&top);
    if ((isWall && dComIfG_Bgsp().GetWallCode(line) == 2) ||
        (dComIfG_Bgsp().GroundCross(&ground) > to.y - kEasyRise && places::isSlide(ground)))
    {
        return false;
    }
    const f32 knee = feet.y - kKnee;
    const bool isWet = fopAcM_wt_c::waterCheck(&feet);
    if (to.y - feet.y > kMostRises[1] || places::floorBelow({feet.x, knee, feet.z}) > knee ||
        (isWet && fopAcM_wt_c::getWaterY() - feet.y > kChest))
    {
        return false;
    }
    if (!isWall || !isUpright(line)) {
        return rise <= (isWall ? kEasyRise : kLevel);
    }
    return isLedge(feet, line.GetCross(), wall.mNormal) &&
           (rise <= kEasyRise || places::floorBelow(top) >= to.y - kEasyRise);
}

bool hasFloor(const cXyz& from, const cXyz& to) {
    for (const f32 part : {0.25f, 0.5f, 0.75f}) {
        cXyz between = from + (to - from) * part;
        between.y = std::max(from.y, to.y) + kChest;
        if (places::floorBelow(between) < std::min(from.y, to.y) - kMostDrop) {
            return false;
        }
    }
    return true;
}

u64 keyOf(const cXyz& position) {
    const auto part = [](f32 value, f32 size) {
        return static_cast<u64>(std::llround(value / size)) & 0x1FFFFF;
    };
    return part(position.x, kCell) << 42 | part(position.z, kCell) << 21 | part(position.y, kLevel);
}

int& cellOf(const cXyz& position) {
    Search& search = *s_search;
    const u64 key = keyOf(position);
    size_t cell = key * 0x9E3779B97F4A7C15 >> 48;
    while (search.cells[cell] >= 0 && keyOf(search.nodes[search.cells[cell]].position) != key) {
        cell = (cell + 1) % kCells;
    }
    return search.cells[cell];
}

bool isBetter(const cXyz& position, f32 cost) {
    const int cell = cellOf(position);
    return cell < 0 || (!s_search->nodes[cell].isClosed && s_search->nodes[cell].cost > cost);
}

std::optional<cXyz> step(const cXyz& from, f32 x, f32 z, const Node* searched = nullptr) {
    for (const f32 rise : kMostRises) {
        const cXyz to(x, places::floorBelow({x, from.y + rise + 20.0f, z}), z);
        if (to.y - from.y <= rise && from.y - to.y <= kMostDrop &&
            (!searched || isBetter(to, searched->cost + (to - from).absXZ())) && isOpen(from, to) &&
            canRise(from, to) && hasFloor(from, to))
        {
            return to;
        }
    }
    return std::nullopt;
}

bool isFall(const cXyz& from, f32 x, f32 z) {
    return from.y - places::floorBelow({x, from.y + kLevel, z}) > kLevel &&
           isOpen(from, {x, from.y, z});
}

bool isStraight(const cXyz& from, const cXyz& to) {
    const cXyz way = to - from;
    if (way.absXZ() > kFarthestLook) {
        return false;
    }
    const int pieces = static_cast<int>(std::ceil(way.absXZ() / kCell));
    const cXyz side = cXyz(way.z, 0.0f, -way.x) * (kHalfWidth / way.absXZ());
    cXyz here = from;
    for (int piece = 1; piece <= pieces; piece++) {
        const cXyz goal = from + way * (static_cast<f32>(piece) / pieces);
        const auto next = step(here, goal.x, goal.z);
        if (!next || std::abs(next->y - here.y) > kEasyRise || !isOpen(here + side, *next + side) ||
            !isOpen(here - side, *next - side) ||
            isFall(*next, next->x + 2.0f * side.x, next->z + 2.0f * side.z) ||
            isFall(*next, next->x - 2.0f * side.x, next->z - 2.0f * side.z))
        {
            return false;
        }
        here = *next;
    }
    return std::abs(here.y - to.y) <= kEasyRise;
}

void add(const cXyz& position, int from, f32 cost, const char* climb = nullptr) {
    if (!isBetter(position, cost)) {
        return;
    }
    Search& search = *s_search;
    int& cell = cellOf(position);
    if (cell < 0) {
        cell = static_cast<int>(search.nodes.size());
        search.nodes.emplace_back();
    }
    search.nodes[cell] = {position, from, cost, climb};
    const cXyz left = search.goal - position;
    search.open.push({cost + left.absXZ() * 1.4f + std::abs(left.y) * 0.5f, cell});
}

bool isClimbable(const cXyz& foot, const cXyz& head, f32 high) {
    dBgS_LinkLinChk line;
    for (f32 y = foot.y + kChest; y < high; y += kKnee) {
        const int code = isBlocked(foot, head, y, line) ? dComIfG_Bgsp().GetWallCode(line) : 0;
        if ((code != 1 && code != 4 && code != 5) || !isUpright(line)) {
            return false;
        }
    }
    return true;
}

void addClimbs(int index) {
    const Node node = s_search->nodes[index];
    for (const places::Climb& climb : places::climbsNear(node.position, 2.0f * kCell)) {
        if ((climb.position - node.position).absXZ() > kLevel + kStand) {
            continue;
        }
        const cXyz out = climb.out * kStand;
        cXyz foot = climb.position + out;
        foot.y = places::floorBelow({foot.x, climb.low + kLevel, foot.z});
        cXyz head = climb.position - out;
        head.y = places::floorBelow({head.x, climb.high + kLevel, head.z});
        const bool isDown = node.position.abs2(head) < node.position.abs2(foot);
        const cXyz& start = isDown ? head : foot;
        const cXyz& end = isDown ? foot : head;
        const f32 toStart = node.cost + node.position.abs(start);
        const f32 cost = toStart + head.y - foot.y + 200.0f;
        if (head.y > climb.high - kLevel && node.position.abs(start) < kLevel &&
            isBetter(end, cost) && isOpen(node.position, start) &&
            isClimbable(foot, head, climb.high))
        {
            s_search->nodes.push_back({start, index, toStart, nullptr, true});
            add(end, static_cast<int>(s_search->nodes.size()) - 1, cost, climb.names[isDown]);
        }
    }
}

void expand(int index) {
    const Node node = s_search->nodes[index];
    const cXyz& from = node.position;
    const f32 x = std::round(from.x / kCell) * kCell;
    const f32 z = std::round(from.z / kCell) * kCell;
    for (const f32 dx : {-kCell, 0.0f, kCell}) {
        for (const f32 dz : {-kCell, 0.0f, kCell}) {
            if (const auto to = step(from, x + dx, z + dz, &node)) {
                add(*to, index, node.cost + (*to - from).absXZ());
            }
        }
    }
    addClimbs(index);
}

void finish(int last, bool isPartial) {
    Route route{.goal = s_search->goal, .isPartial = isPartial};
    if (!isPartial) {
        route.points.push_back({s_search->goal, -1, s_search->nodes[last].cost});
    }
    for (int index = last; index >= 0; index = s_search->nodes[index].from) {
        route.points.push_back(s_search->nodes[index]);
    }
    std::ranges::reverse(route.points);
    const cXyz& me = dComIfGp_getPlayer(0)->current.pos;
    route.index =
        std::ranges::min_element(route.points, {},
                                 [&](const Node& point) { return point.position.abs2(me); }) -
        route.points.begin();
    s_route = std::move(route);
    s_search.reset();
}

void search() {
    const Clock::time_point end = Clock::now() + kSlice;
    while (Clock::now() < end) {
        if (s_search->open.empty() || s_search->nodes.size() > kMostNodes) {
            finish(s_search->nearest, true);
            return;
        }
        const int index = s_search->open.top().second;
        s_search->open.pop();
        Node& node = s_search->nodes[index];
        if (node.isClosed) {
            continue;
        }
        node.isClosed = true;
        const cXyz way = s_search->goal - node.position;
        const f32 left = way.absXZ() + std::abs(way.y);
        dBgS_LinkLinChk line;
        const auto isGoal = [&] {
            const fopAc_ac_c* actor = dComIfG_Bgsp().GetActorPointer(line);
            return (actor && actor->current.pos.abs(s_search->goal) < 1.0f) ||
                   (line.GetCross() - s_search->goal).absXZ() <
                       (s_search->cue == Cue::Door ? 45.0f : 10.0f);
        };
        if (way.absXZ() < 155.0f && std::abs(way.y) < 200.0f &&
            hasFloor(node.position, s_search->goal) &&
            (!isBlocked(node.position, s_search->goal,
                        std::max(node.position.y, s_search->goal.y) + kChest, line) ||
             isGoal()))
        {
            finish(index, false);
            return;
        }
        if (left < s_search->nearestLeft) {
            s_search->nearest = index;
            s_search->nearestLeft = left;
        }
        expand(index);
    }
}

void begin(const cXyz& me, const cXyz& goal, Cue cue) {
    s_search = Search{.goal = goal, .cue = cue};
    s_search->nodes.reserve(kMostNodes);
    add(me, -1, 0.0f);
}

bool isAt(const cXyz& me, const Node& point, f32 reach = kPassed) {
    const cXyz way = point.position - me;
    return way.absXZ() < reach && std::abs(way.y) < kLevel;
}

void advance(const cXyz& me, bool isStanding) {
    Route& route = *s_route;
    const size_t last = route.points.size() - 1;
    while (route.index < last && isAt(me, route.points[route.index])) {
        const Node& after = route.points[route.index + 1];
        if (!isAt(me, route.points[route.index], kFootReach) &&
            (after.climb || !step(me, after.position.x, after.position.z)))
        {
            break;
        }
        route.index++;
    }
    const Clock::time_point now = Clock::now();
    const bool isClimb = route.points[route.index].climb && !daPy_py_c::checkNowWolf() &&
                         (!isStanding || isAt(me, route.points[route.index - 1]));
    if (now >= route.nextLook && !isClimb && !s_search) {
        route.nextLook = now + kLookPause;
        for (size_t index = std::min(last, route.index + kLookAhead) + 1; index-- > route.index;) {
            if (isStraight(me, route.points[index].position)) {
                route.index = index;
                route.lastReachable = now;
                break;
            }
        }
    }
    const cXyz& next = route.points[route.index].position;
    if (isClimb || ((next - me).absXZ() < 2.0f * kCell && step(me, next.x, next.z))) {
        route.lastReachable = now;
    }
}

}  // namespace

Next follow(const cXyz& goal, Cue cue) {
    const fopAc_ac_c* rider = dComIfGp_getPlayer(0);
    cXyz me = (dComIfGp_getLinkPlayer()->checkHorseRide() ? dComIfGp_getHorseActor() : rider)
                  ->current.pos;
    const f32 straight = goal.abs(me);
    const f32 floor = places::floorBelow({me.x, me.y + kChest, me.z});
    const bool isStanding = me.y - floor < kLevel;
    if (isStanding) {
        me.y = floor;
    }
    if (s_search) {
        search();
    }
    if (!s_route) {
        if (!s_search && isStanding) {
            begin(me, goal, cue);
        }
        return {goal, straight};
    }
    advance(me, isStanding);
    Route& route = *s_route;
    route.hasEnded |= route.isPartial && isAt(me, route.points.back());
    const bool isLost = Clock::now() - route.lastReachable > kLostPause;
    const bool isOver = route.hasEnded ? route.points.front().position.abs(me) > kGoneOn : isLost;
    const bool hasMoved = cue < Cue::Exit && route.goal.abs(goal) > kMoved;
    if (!s_search && isStanding && (isOver || hasMoved)) {
        begin(me, goal, cue);
    }
    if (route.hasEnded || isLost) {
        return {goal, straight, nullptr, route.isPartial};
    }
    const Node& next = route.points[route.index];
    if (next.climb) {
        const cXyz& foot = route.points[route.index - 1].position;
        const cXyz wall((foot.x + next.position.x) * 0.5f, foot.y,
                        (foot.z + next.position.z) * 0.5f);
        return {wall, wall.abs(me), next.climb, route.isPartial};
    }
    const f32 left = next.position.abs(me) + route.points.back().cost - next.cost;
    return {next.position, route.isPartial ? straight : left, nullptr, route.isPartial};
}

void clear() {
    s_search.reset();
    s_route.reset();
}

}  // namespace cr::accessibility::placelist::route
