#pragma once

#include "core/sdk/entity.h"
#include <array>
#include <optional>
#include <span>
#include <string_view>

namespace Features::ChamsPose {

struct BoneMatrix3x4 {
  float m[3][4]{};

  static BoneMatrix3x4 Identity();
  BoneMatrix3x4 Multiply(const BoneMatrix3x4 &other) const;
  SDK::Vector3 Rotate(const SDK::Vector3 &vector) const;
  SDK::Vector3 TransformPoint(const SDK::Vector3 &point) const;
  SDK::Vector3 GetOrigin() const;
  void SetOrigin(const SDK::Vector3 &origin);
  bool IsValid() const;
  void To4x4RowMajor(float out[16]) const;
};

struct BodyBone {
  std::string_view name;
  int index;
  int parent;
  int aimChild;
};

struct SkinJoint {
  BoneMatrix3x4 inverseBind;
  SDK::Vector3 bindOrigin;
  int parent = -1;
  int bodyAnchor = -1;
  int worldIndex = -1;
};
inline constexpr size_t kMaxSkinJoints = 128;

struct HeadBounds {
  SDK::Vector3 center{1.5f, 1.5f, 0.0f};
  SDK::Vector3 halfSize{5.6f, 4.7f, 4.1f};
};

// Parents precede children so a missing sample can use the posed parent.
inline constexpr BodyBone kBodyBones[] = {
    {"pelvis", BONE_PELVIS, -1, -1},
    {"spine_1", BONE_SPINE_2, BONE_PELVIS, BONE_SPINE_1},
    {"spine_3", BONE_SPINE_1, BONE_SPINE_2, BONE_NECK},
    {"neck_0", BONE_NECK, BONE_SPINE_1, BONE_HEAD},
    {"head_0", BONE_HEAD, BONE_NECK, -1},
    {"arm_upper_L", BONE_ARM_UP_L, BONE_NECK, BONE_ARM_LO_L},
    {"arm_lower_L", BONE_ARM_LO_L, BONE_ARM_UP_L, BONE_HAND_L},
    {"hand_L", BONE_HAND_L, BONE_ARM_LO_L, -1},
    {"arm_upper_R", BONE_ARM_UP_R, BONE_NECK, BONE_ARM_LO_R},
    {"arm_lower_R", BONE_ARM_LO_R, BONE_ARM_UP_R, BONE_HAND_R},
    {"hand_R", BONE_HAND_R, BONE_ARM_LO_R, -1},
    {"leg_upper_L", BONE_LEG_UP_L, BONE_PELVIS, BONE_LEG_LO_L},
    {"leg_lower_L", BONE_LEG_LO_L, BONE_LEG_UP_L, BONE_ANKLE_L},
    {"ankle_L", BONE_ANKLE_L, BONE_LEG_LO_L, -1},
    {"leg_upper_R", BONE_LEG_UP_R, BONE_PELVIS, BONE_LEG_LO_R},
    {"leg_lower_R", BONE_LEG_LO_R, BONE_LEG_UP_R, BONE_ANKLE_R},
    {"ankle_R", BONE_ANKLE_R, BONE_LEG_LO_R, -1},
};

using BindPositions = std::array<SDK::Vector3, BONE_COUNT>;
using SkinMatrices = std::array<BoneMatrix3x4, BONE_COUNT>;

using ModelBoneOrder = std::array<int, BONE_COUNT>;
using SkeletonJoints = std::array<std::optional<SDK::Vector3>, BONE_COUNT>;

struct VisualSkeleton {
  SkeletonJoints joints;
  std::optional<BoneMatrix3x4> head;
  std::array<std::optional<SDK::Vector3>, 2> toes;
};

int WorldModelBoneIndex(std::string_view name);
SkeletonJoints ResolveSkeleton(std::span<const SDK::Vector3> positions,
                               const SDK::Vector3 &playerOrigin);
VisualSkeleton ResolveVisualSkeleton(std::span<const SDK::Vector3> positions,
                                     std::span<const SDK::BoneTransform> transforms,
                                     const SDK::Vector3 &playerOrigin);
bool BuildAgentSkinMatrices(const BindPositions &bind, const ModelBoneOrder &modelOrder,
                            std::span<const SkinJoint> rig,
                            std::span<const SDK::Vector3> positions,
                            std::span<const SDK::BoneTransform> transforms,
                            const SDK::Vector3 &playerOrigin,
                            std::span<BoneMatrix3x4> skin);
std::optional<SkinMatrices>
BuildSkinMatrices(const BindPositions &bind,
                  std::span<const SDK::Vector3> positions,
                  const SDK::Vector3 &playerOrigin,
                  const ModelBoneOrder *modelOrder = nullptr);

} // namespace Features::ChamsPose
