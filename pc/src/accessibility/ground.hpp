#pragma once

#include "SSystem/SComponent/c_xyz.h"
#include "d/d_bg_s_lin_chk.h"

namespace cr::accessibility::ground {
inline constexpr f32 kKneeHeight = 45.0f;
inline constexpr f32 kChestHeight = 70.0f;
inline constexpr f32 kStandDist = 60.0f;
inline constexpr f32 kStepHeight = 60.0f;
inline constexpr f32 kSameFloorHeight = 150.0f;

[[nodiscard]] f32 getFloorHeight(const cXyz& position);
[[nodiscard]] bool isBlocked(const cXyz& from, const cXyz& to, f32 height, dBgS_LinkLinChk& line);
[[nodiscard]] bool isVerticalWall(f32 normalY);
[[nodiscard]] bool isSlippery(const cBgS_PolyInfo& face);
[[nodiscard]] bool canClimbTo(const cXyz& from, const cXyz& to);
}  // namespace cr::accessibility::ground
