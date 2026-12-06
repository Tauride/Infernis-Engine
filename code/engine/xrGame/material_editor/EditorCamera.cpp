#include "stdafx.h"
#include "EditorCamera.h"
#include "../Level.h"
#include "../../xrEngine/CameraManager.h"
#include "../../xrEngine/CameraBase.h"
#include "../../xrEngine/IGame_Persistent.h"
#include "../../xrEngine/Environment.h"

namespace {
const float kMinDistance = 0.05f;
const float kMaxDistance = 500.f;
const float kMaxPitch = PI_DIV_2 - 0.01f; // straight up or down has no "up" to build the view from
const float kZoomStep = 0.88f;            // distance factor of one wheel notch
const float kFarWithoutWeather = 300.f;
} // namespace

CEditorCamera::CEditorCamera() : m_distance(3.f), m_yaw(0.f), m_pitch(0.f), m_fov(55.f) {
    m_position.set(0.f, 0.f, 0.f);
    TargetFromPosition();
}

Fvector CEditorCamera::Direction() const {
    Fvector d;
    d.setHP(m_yaw, m_pitch);
    return d;
}

void CEditorCamera::ClampAngles() {
    clamp(m_pitch, -kMaxPitch, kMaxPitch);
    m_yaw = angle_normalize_signed(m_yaw);
}

void CEditorCamera::PositionFromTarget() { m_position.mad(m_target, Direction(), -m_distance); }

void CEditorCamera::TargetFromPosition() { m_target.mad(m_position, Direction(), m_distance); }

void CEditorCamera::SetPose(const Fvector& position, float yaw, float pitch, float orbit_distance) {
    m_position = position;
    m_yaw = yaw;
    m_pitch = pitch;
    m_distance = orbit_distance;
    clamp(m_distance, kMinDistance, kMaxDistance);
    ClampAngles();
    TargetFromPosition();
}

void CEditorCamera::Frame(const Fvector& centre, float radius) {
    // the sphere inside the vertical field of view, with some air around it
    const float half_fov = deg2rad(m_fov) * 0.5f;
    m_target = centre;
    m_distance = std::max(radius, 0.01f) / std::sin(half_fov) * 1.15f;
    clamp(m_distance, kMinDistance, kMaxDistance);
    PositionFromTarget();
}

void CEditorCamera::OrbitRotate(float d_yaw, float d_pitch) {
    m_yaw += d_yaw;
    m_pitch += d_pitch;
    ClampAngles();
    PositionFromTarget();
}

void CEditorCamera::OrbitZoom(float steps) {
    m_distance *= std::pow(kZoomStep, steps);
    clamp(m_distance, kMinDistance, kMaxDistance);
    PositionFromTarget();
}

void CEditorCamera::OrbitPan(float right, float up) {
    // the same hand movement moves the target by the same part of the picture at any distance
    const float view_height = 2.f * m_distance * std::tan(deg2rad(m_fov) * 0.5f);
    Fvector d = Direction(), r, u;
    r.crossproduct(Fvector().set(0.f, 1.f, 0.f), d).normalize_safe();
    u.crossproduct(d, r);
    m_target.mad(r, right * view_height);
    m_target.mad(u, up * view_height);
    PositionFromTarget();
}

void CEditorCamera::FlyRotate(float d_yaw, float d_pitch) {
    m_yaw += d_yaw;
    m_pitch += d_pitch;
    ClampAngles();
    TargetFromPosition();
}

void CEditorCamera::FlyMove(float forward, float right, float up) {
    Fvector d = Direction(), r;
    r.crossproduct(Fvector().set(0.f, 1.f, 0.f), d).normalize_safe();
    m_position.mad(d, forward);
    m_position.mad(r, right);
    m_position.y += up;
    TargetFromPosition();
}

void CEditorCamera::SetFov(float degrees) {
    m_fov = degrees;
    clamp(m_fov, 5.f, 120.f);
}

void CEditorCamera::Update() {
    const Fvector d = Direction();
    Fvector r, n;
    r.crossproduct(Fvector().set(0.f, 1.f, 0.f), d).normalize_safe();
    n.crossproduct(d, r);

    CEnvDescriptor* env = g_pGamePersistent->Environment().CurrentEnv;
    const float far_plane = env ? env->far_plane : kFarWithoutWeather;

    // Rigid: the editor's camera is where it was put, with none of the game camera's inertia
    Level().Cameras().Update(m_position, d, n, m_fov, 1.f, far_plane,
                             CCameraBase::flPositionRigid | CCameraBase::flDirectionRigid);
}
