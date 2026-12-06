#pragma once

// The camera of the material editor. There is no actor and no other view entity in the editor's level, and the
// level's camera manager is fed by entities only: without them nothing places the camera and the renderer draws
// no level geometry. This class takes that place: it keeps a pose and gives it to the camera manager every frame.
//
// Two ways to move it, over one pose (so switching between them never jumps):
//   orbit: around a target point at a distance (rotate, zoom, pan)
//   fly:   free look and movement from the camera's own position
// It knows nothing of input devices: the editor turns mouse and keys into the calls below.
class CEditorCamera {
public:
    CEditorCamera();

    // A pose as a place and a direction: yaw and pitch in radians, as Fvector::setHP takes them.
    // The orbit target is put orbit_distance in front of it.
    void SetPose(const Fvector& position, float yaw, float pitch, float orbit_distance = 3.f);
    // Looks at a sphere so that it fills the view, from the current direction.
    void Frame(const Fvector& centre, float radius);

    // Orbit. Angles in radians, zoom in steps (one wheel notch), pan in parts of the view height.
    void OrbitRotate(float d_yaw, float d_pitch);
    void OrbitZoom(float steps);
    void OrbitPan(float right, float up);

    // Fly. Angles in radians; movement in metres along the camera's own axes.
    void FlyRotate(float d_yaw, float d_pitch);
    void FlyMove(float forward, float right, float up);

    // Gives the pose to the level's camera manager. Once a frame, when the level is ready.
    void Update();

    const Fvector& Position() const { return m_position; }
    const Fvector& Target() const { return m_target; }
    Fvector Direction() const;
    float Yaw() const { return m_yaw; }
    float Pitch() const { return m_pitch; }
    float Distance() const { return m_distance; }
    float Fov() const { return m_fov; }
    void SetFov(float degrees);

private:
    void ClampAngles();
    void PositionFromTarget();
    void TargetFromPosition();

    Fvector m_position;
    Fvector m_target;
    float m_distance;
    float m_yaw;
    float m_pitch;
    float m_fov;
};
