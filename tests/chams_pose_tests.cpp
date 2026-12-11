#include "features/chams/chams_pose.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>

namespace {

using Features::ChamsPose::BindPositions;
using Features::ChamsPose::BoneMatrix3x4;
using Features::ChamsPose::BuildAgentSkinMatrices;
using Features::ChamsPose::BuildSkinMatrices;
using Features::ChamsPose::kBodyBones;
using Features::ChamsPose::ModelBoneOrder;
using Features::ChamsPose::ResolveSkeleton;
using Features::ChamsPose::SkinMatrices;
using Features::ChamsPose::SkinJoint;
using Features::ChamsPose::WorldModelBoneIndex;

void Require(bool condition, std::string_view message) {
  if (!condition) {
    std::cerr << message << '\n';
    std::exit(1);
  }
}

bool Near(SDK::Vector3 a, SDK::Vector3 b, float tolerance = 0.001f) {
  return std::abs(a.x - b.x) < tolerance && std::abs(a.y - b.y) < tolerance &&
         std::abs(a.z - b.z) < tolerance;
}

float Distance(SDK::Vector3 a, SDK::Vector3 b) {
  return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

BindPositions BindPose() {
  BindPositions points{};
  points[BONE_PELVIS] = {-3, 0, 43};
  points[BONE_SPINE_2] = {-2, 0, 48};
  points[BONE_SPINE_1] = {-4, 0, 59};
  points[BONE_NECK] = {-3, 0, 65};
  points[BONE_HEAD] = {-1, 0, 71};
  points[BONE_ARM_UP_L] = {-3, 7, 62};
  points[BONE_ARM_LO_L] = {-5, 15, 53};
  points[BONE_HAND_L] = {-1, 21, 44};
  points[BONE_ARM_UP_R] = {-3, -7, 62};
  points[BONE_ARM_LO_R] = {-5, -15, 53};
  points[BONE_HAND_R] = {-1, -21, 44};
  points[BONE_LEG_UP_L] = {-2, 4, 39};
  points[BONE_LEG_LO_L] = {-2, 4, 21};
  points[BONE_ANKLE_L] = {-3, 5, 4};
  points[BONE_LEG_UP_R] = {-2, -4, 39};
  points[BONE_LEG_LO_R] = {-2, -4, 21};
  points[BONE_ANKLE_R] = {-3, -5, 4};
  return points;
}

ModelBoneOrder PlayerGlbOrder() {
  ModelBoneOrder order;
  order.fill(-1);
  order[BONE_PELVIS] = 1;
  order[BONE_SPINE_2] = 3;
  order[BONE_SPINE_1] = 5;
  order[BONE_NECK] = 6;
  order[BONE_HEAD] = 7;
  order[BONE_ARM_UP_L] = 9;
  order[BONE_ARM_LO_L] = 10;
  order[BONE_HAND_L] = 11;
  order[BONE_ARM_UP_R] = 13;
  order[BONE_ARM_LO_R] = 14;
  order[BONE_HAND_R] = 15;
  order[BONE_LEG_UP_L] = 17;
  order[BONE_LEG_LO_L] = 18;
  order[BONE_ANKLE_L] = 19;
  order[BONE_LEG_UP_R] = 20;
  order[BONE_LEG_LO_R] = 21;
  order[BONE_ANKLE_R] = 22;
  return order;
}

void CheckRigid(const SkinMatrices &skin) {
  for (const auto &bone : kBodyBones) {
    const auto &matrix = skin[bone.index];
    const auto x = matrix.Rotate({1, 0, 0});
    const auto y = matrix.Rotate({0, 1, 0});
    const auto z = matrix.Rotate({0, 0, 1});
    Require(Near({x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z,
                  x.x * y.y - x.y * y.x}, z), "Mirrored rotation");
    Require(std::abs(Distance(x, {}) - 1) < 0.001f &&
            std::abs(Distance(y, {}) - 1) < 0.001f &&
            std::abs(Distance(z, {}) - 1) < 0.001f, "Bone scaled");
  }
}

void CheckLiveRotations(const BindPositions &bind, const BoneMatrix3x4 &turn,
                        const SDK::Vector3 &origin) {
  const auto modelOrder = PlayerGlbOrder();
  std::array<SDK::BoneTransform, SDK::kWorldModelPoseSize> transforms{};
  std::array<SkinJoint, BONE_COUNT> rig{};
  for (const auto &bone : kBodyBones) {
    const auto &point = bind[bone.index];
    auto &joint = rig[modelOrder[bone.index]];
    joint.worldIndex = WorldModelBoneIndex(bone.name);
    Require(joint.worldIndex >= 0, "missing world skeleton joint");
    joint.bodyAnchor = bone.index;
    joint.bindOrigin = point;
    joint.inverseBind = BoneMatrix3x4::Identity();
    joint.inverseBind.SetOrigin({-point.x, -point.y, -point.z});
    if (bone.parent >= 0) joint.parent = modelOrder[bone.parent];
    auto &live = transforms[joint.worldIndex];
    live.position = turn.TransformPoint(point);
    live.qz = live.qw = std::sqrt(0.5f);
  }
  for (const int body : {BONE_HAND_L, BONE_ANKLE_R}) {
    auto &live = transforms[rig[modelOrder[body]].worldIndex];
    live.qx = live.qy = live.qz = live.qw = 0.5f;
  }
  BindPositions positions;
  for (size_t i = 0; i < positions.size(); ++i) positions[i] = transforms[i].position;
  SkinMatrices skin{};
  Require(BuildAgentSkinMatrices(bind, modelOrder, rig, positions,
                                 std::span(transforms).first(28), origin, skin),
          "Low-LOD pose did not preserve live rotations");
  for (const int body : {BONE_HAND_L, BONE_ANKLE_R}) {
    const auto &anchor = bind[body];
    const int slot = modelOrder[body];
    const auto live = transforms[rig[slot].worldIndex].position;
    Require(Near(skin[slot].TransformPoint({anchor.x, anchor.y + 3.0f, anchor.z}),
                 {live.x, live.y, live.z + 3.0f}, 0.005f),
            "Wrist or ankle lost its own rotation");
  }
  const int leftHand = modelOrder[BONE_HAND_L];
  const int rightAnkle = modelOrder[BONE_ANKLE_R];
  const auto anklePoint = skin[rightAnkle].TransformPoint({-3, -2, 4});
  auto &hand = transforms[rig[leftHand].worldIndex];
  hand.qx = hand.qy = hand.qz = hand.qw = 0.0f;
  Require(BuildAgentSkinMatrices(bind, modelOrder, rig, positions, transforms, origin, skin),
          "Missing wrist rotation discarded the agent");
  Require(Near(skin[leftHand].TransformPoint(bind[BONE_HAND_L]), hand.position),
          "Reconstructed wrist lost its measured position");
  Require(Near(skin[rightAnkle].TransformPoint({-3, -2, 4}), anklePoint),
          "Reconstructing a wrist changed the healthy ankle pose");

  // The GLB palette can put a child before its parent. The finger tip still
  // has an old world position after the intermediate finger stopped updating.
  constexpr int fingerTip = 28;
  constexpr int fingerBase = 29;
  const auto makeFinger = [&](int slot, int parent, std::string_view name, SDK::Vector3 point) {
    auto &joint = rig[slot];
    joint.worldIndex = WorldModelBoneIndex(name);
    Require(joint.worldIndex >= 0, "missing finger joint");
    joint.parent = parent;
    joint.bindOrigin = point;
    joint.inverseBind = BoneMatrix3x4::Identity();
    joint.inverseBind.SetOrigin({-point.x, -point.y, -point.z});
  };
  makeFinger(fingerBase, leftHand, "finger_index_0_L", {-1, 23, 44});
  makeFinger(fingerTip, fingerBase, "finger_index_1_L", {-1, 25, 44});
  auto &tip = transforms[rig[fingerTip].worldIndex];
  tip.position = turn.TransformPoint(rig[fingerTip].bindOrigin);
  tip.position.x += 18.0f;
  tip.qz = tip.qw = std::sqrt(0.5f);
  Require(BuildAgentSkinMatrices(bind, modelOrder, rig, positions, transforms, origin, skin),
          "Stale high-LOD finger discarded the agent");
  Require(Near(skin[fingerTip].TransformPoint(rig[fingerTip].bindOrigin),
               skin[leftHand].TransformPoint(rig[fingerTip].bindOrigin)),
          "Stale finger tip detached when its parent sample was unavailable");

  const auto handWorldIndex = rig[leftHand].worldIndex;
  positions[handWorldIndex] = {std::numeric_limits<float>::quiet_NaN(), 0, 0};
  Require(BuildAgentSkinMatrices(bind, modelOrder, rig, positions, transforms, origin, skin),
          "Missing wrist position discarded the agent");
  Require(Near(skin[leftHand].TransformPoint(bind[BONE_HAND_L]),
               skin[modelOrder[BONE_ARM_LO_L]].TransformPoint(bind[BONE_HAND_L])),
          "Wrist without a position failed to inherit from the forearm");

  positions[handWorldIndex] = hand.position;
  const int leftForearm = modelOrder[BONE_ARM_LO_L];
  auto &forearm = transforms[rig[leftForearm].worldIndex];
  forearm.qz = -std::sqrt(0.5f);
  Require(BuildAgentSkinMatrices(bind, modelOrder, rig, positions, transforms, origin, skin),
          "One stale forearm rotation discarded the agent");
  Require(Near(skin[leftForearm].TransformPoint(bind[BONE_HAND_L]), hand.position),
          "A stale normalized rotation twisted the forearm away from its wrist");

  transforms[rig[modelOrder[BONE_PELVIS]].worldIndex] = {};
  Require(!BuildAgentSkinMatrices(bind, modelOrder, rig, positions, transforms, origin, skin),
          "A pose without a valid torso root was drawn");
}

} // namespace

int main() {
  const auto bind = BindPose();
  const SDK::Vector3 origin{4000, -1800, 120};
  const BoneMatrix3x4 world{{{0, -1, 0, origin.x},
                            {1, 0, 0, origin.y},
                            {0, 0, 1, origin.z}}};
  CheckLiveRotations(bind, world, origin);
  auto positions = bind;
  for (auto &point : positions) {
    point = world.TransformPoint(point);
  }
  auto skin = BuildSkinMatrices(bind, positions, origin);
  Require(skin.has_value(), "Turned pose failed to resolve");
  CheckRigid(*skin);
  for (const auto &bone : kBodyBones) {
    Require(Near((*skin)[bone.index].TransformPoint({5, -2, 50}),
                 world.TransformPoint({5, -2, 50}), 0.005f),
            "Rigid turn changed joint shape");
  }

  const auto shoulder = positions[BONE_ARM_UP_L];
  const float upperLength = Distance(bind[BONE_ARM_UP_L], bind[BONE_ARM_LO_L]);
  const float lowerLength = Distance(bind[BONE_ARM_LO_L], bind[BONE_HAND_L]);
  positions[BONE_ARM_LO_L] = {shoulder.x, shoulder.y + upperLength, shoulder.z};
  const auto elbow = positions[BONE_ARM_LO_L];
  positions[BONE_HAND_L] = {elbow.x, elbow.y, elbow.z + lowerLength};
  skin = BuildSkinMatrices(bind, positions, origin);
  Require(skin.has_value(), "Bent arm pose failed to resolve");
  CheckRigid(*skin);
  Require(Near((*skin)[BONE_ARM_UP_L].TransformPoint(bind[BONE_ARM_LO_L]),
               positions[BONE_ARM_LO_L], 0.005f), "Elbow did not follow arm");
  Require(Near((*skin)[BONE_ARM_LO_L].TransformPoint(bind[BONE_HAND_L]),
               positions[BONE_HAND_L], 0.005f), "Wrist did not follow forearm");

  positions[BONE_ARM_LO_R] = {};
  positions[BONE_HAND_R] = {12000, -2000, 200};
  positions[BONE_ANKLE_R] = {0, std::numeric_limits<float>::quiet_NaN(), 4};
  positions[BONE_ARM_UP_R] = positions[BONE_NECK];
  skin = BuildSkinMatrices(bind, positions, origin);
  Require(skin.has_value(), "Invalid limb sample discarded the whole pose");
  CheckRigid(*skin);
  for (const int bone : {BONE_ARM_UP_R, BONE_ARM_LO_R, BONE_HAND_R, BONE_ANKLE_R}) {
    Require(Distance((*skin)[bone].TransformPoint(bind[bone]), origin) < 85,
            "Invalid limb stretched away from player");
  }
  Require(Near((*skin)[BONE_ARM_LO_R].TransformPoint(bind[BONE_ARM_LO_R]),
               (*skin)[BONE_ARM_UP_R].TransformPoint(bind[BONE_ARM_LO_R])),
          "Invalid elbow failed to inherit shoulder transform");

  positions = bind;
  positions[BONE_ARM_LO_L] = {-1, -1, 71};
  positions[BONE_HAND_L] = {-5, -7, 80};
  skin = BuildSkinMatrices(bind, positions, {});
  Require(skin.has_value(), "Opposite segment direction failed to resolve");
  CheckRigid(*skin);
  Require(Near((*skin)[BONE_ARM_UP_L].TransformPoint(bind[BONE_ARM_LO_L]),
               positions[BONE_ARM_LO_L], 0.005f), "180-degree turn missed elbow");

  positions[BONE_NECK] = positions[BONE_PELVIS];
  skin = BuildSkinMatrices(bind, positions, {});
  Require(skin.has_value(), "Degenerate torso dropped the model");
  CheckRigid(*skin);
  Require(Near((*skin)[BONE_PELVIS].TransformPoint(bind[BONE_PELVIS]), bind[BONE_PELVIS]),
          "Degenerate torso moved the pelvis");

  for (auto &point : positions) {
    point = world.TransformPoint(point);
  }
  positions[BONE_PELVIS] = origin;
  positions[BONE_NECK] = world.TransformPoint(bind[BONE_NECK]);
  skin = BuildSkinMatrices(bind, positions, origin);
  Require(skin.has_value(), "Root-motion sample dropped the model");
  Require(Near((*skin)[BONE_PELVIS].TransformPoint(bind[BONE_PELVIS]),
               world.TransformPoint(bind[BONE_PELVIS]), 0.5f),
          "The pelvis was positioned at the feet");

  skin = BuildSkinMatrices(bind, {}, origin);
  Require(skin.has_value(), "Missing skeleton dropped the model");
  CheckRigid(*skin);
  for (const auto &bone : kBodyBones) {
    const auto &point = bind[bone.index];
    Require(Near((*skin)[bone.index].TransformPoint(point),
                 {origin.x + point.x, origin.y + point.y, origin.z + point.z}),
            "Missing skeleton displaced the bind pose");
  }

  auto aimPose = bind;
  aimPose[BONE_ARM_LO_L] = {7, 11, 57};
  aimPose[BONE_HAND_L] = {16, 5, 61};
  aimPose[BONE_ARM_LO_R] = {7, -11, 57};
  aimPose[BONE_HAND_R] = {16, -5, 61};
  aimPose[BONE_LEG_LO_L] = {7, 4, 23};
  aimPose[BONE_ANKLE_L] = {11, 5, 7};
  aimPose[BONE_LEG_LO_R] = {-8, -4, 22};
  aimPose[BONE_ANKLE_R] = {-13, -5, 6};
  for (auto &point : aimPose) {
    point = world.TransformPoint(point);
  }
  const auto order = PlayerGlbOrder();
  BindPositions authored;
  authored.fill(origin);
  for (const auto &bone : kBodyBones) {
    authored[order[bone.index]] = aimPose[bone.index];
  }
  // These slots are weapon and face joints in the exported skeleton.
  authored[23] = world.TransformPoint({12, 0, 60});
  authored[24] = world.TransformPoint({21, 0, 62});
  authored[25] = world.TransformPoint({2, 1, 73});
  authored[26] = world.TransformPoint({2, -1, 73});
  authored[27] = world.TransformPoint({28, 0, 75});

  const auto verifyLayout = [&](std::span<const SDK::Vector3> raw) {
    const auto mapped = BuildSkinMatrices(bind, raw, origin, &order);
    const auto skeleton = ResolveSkeleton(raw, origin);
    Require(mapped.has_value(), "Bone order did not produce a pose");
    CheckRigid(*mapped);
    for (const auto &bone : kBodyBones) {
      Require(Near((*mapped)[bone.index].TransformPoint(bind[bone.index]),
                   aimPose[bone.index], 0.02f),
              "Mapped body joint did not reach its live position");
      Require(skeleton[bone.index] && Near(*skeleton[bone.index], aimPose[bone.index]),
              "ESP skeleton used a joint from the wrong layout");
    }
  };
  verifyLayout(authored);
  auto animation = authored;
  // The shared worldmodel.vnmskel has six leg joints at 16..21 followed by
  // weapon attachments. The mesh skeleton has an extra jiggle joint at 16.
  for (int i = 16; i <= 21; ++i) {
    animation[i] = authored[i + 1];
  }
  animation[22] = authored[23];
  animation[23] = authored[24];
  animation[24] = aimPose[BONE_HAND_L];
  animation[25] = aimPose[BONE_HAND_R];
  verifyLayout(animation);
  verifyLayout(aimPose);

  aimPose[BONE_ANKLE_L] = aimPose[BONE_HAND_L];
  aimPose[BONE_LEG_LO_R] = aimPose[BONE_HAND_R];
  aimPose[BONE_ANKLE_R] = aimPose[BONE_HAND_R];
  const auto incomplete = ResolveSkeleton(aimPose, origin);
  Require(incomplete[BONE_HEAD] && incomplete[BONE_HAND_L] &&
              !incomplete[BONE_ANKLE_L] && !incomplete[BONE_LEG_LO_R] &&
              !incomplete[BONE_ANKLE_R],
          "ESP connected missing legs to weapon attachments");
  for (const auto &joint : ResolveSkeleton({}, origin)) {
    Require(!joint, "ESP invented a missing live joint");
  }
  skin = BuildSkinMatrices(bind, aimPose, origin);
  Require(skin.has_value(), "Weapon samples dropped the model");
  CheckRigid(*skin);
  for (const int ankle : {BONE_ANKLE_L, BONE_ANKLE_R}) {
    const auto foot = (*skin)[ankle].TransformPoint(bind[ankle]);
    Require(foot.z < aimPose[BONE_PELVIS].z - 7, "Foot followed an arm");
  }
  std::cout << "Chams pose tests passed\n";
}
