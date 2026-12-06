#pragma once
#include "../../xrCDB/ISpatial.h"
#include "../../xrEngine/IRenderable.h"

// What the material editor shows a material on: a visual drawn by the game's renderer at one place of the level.
// It is no game object: nothing on the server, no physics, no collision; the renderer finds it in the spatial
// database as it finds particles.
//
// The built-in shapes (sphere, cube, plane) are made here as models in memory, in the format of the game's rigid
// models, so that the same shaders draw them as draw any game model. Each is made for one texture: a visual
// gets its shader, and with it the material's permutation, when it is created.
class CPreviewObject : public ISpatial, public IRenderable {
public:
    enum EShape { sSphere = 0, sCube, sPlane, sModel, sCount };
    static LPCSTR ShapeName(EShape shape);

    CPreviewObject();
    virtual ~CPreviewObject();

    // The centre of the shapes; a game model stands with its own origin there
    void SetPosition(const Fvector& position);
    const Fvector& Position() const { return m_position; }

    // Shows a built-in shape with a texture, or a game model ($game_meshes$ name; texture is not used).
    // The visual is made anew, from the materials as the renderer has them now. False: the model could not
    // be made, and nothing is shown.
    bool Show(EShape shape, LPCSTR texture, LPCSTR model);
    // The same shape again: after a change the renderer takes into account only when it creates a visual
    bool Rebuild();
    void Clear();

    EShape Shape() const { return m_shape; }
    const shared_str& Model() const { return m_model; }
    bool Visible() const { return !!renderable.visual; }
    // What the camera should look at
    Fvector Centre() const;
    float Radius() const;

    virtual void renderable_Render();
    virtual BOOL renderable_ShadowGenerate() { return TRUE; }
    virtual BOOL renderable_ShadowReceive() { return TRUE; }
    virtual IRenderable* dcast_Renderable() { return this; }

private:
    void UpdateSpatial();

    Fvector m_position;
    EShape m_shape;
    shared_str m_texture;
    shared_str m_model;
    u32 m_serial; // of the built-in models: each has its own name in the renderer's model pool
};
