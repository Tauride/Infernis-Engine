#include "stdafx.h"
#include "PreviewObject.h"
#include "../../xrEngine/Fmesh.h"
#include "../../xrEngine/bone.h"
#include "xrRender/RenderVisual.h"
#include "xrRender/Kinematics.h"

namespace {
const char* const kShader = "models\\model";
const float kHalf = 0.5f; // the shapes are a metre across

struct SMesh {
    xr_vector<vertBoned1W> vertices;
    xr_vector<u16> indices;

    u16 Add(const Fvector& p, const Fvector& n, const Fvector& t, const Fvector& b, float u, float v) {
        vertBoned1W vertex;
        vertex.P = p;
        vertex.N = n;
        vertex.T = t;
        vertex.B = b;
        vertex.u = u;
        vertex.v = v;
        vertex.matrix = 0;
        vertices.push_back(vertex);
        return u16(vertices.size() - 1);
    }
    // The renderer draws the side a triangle is clockwise from; here that is the side its vertex normals
    // point to, whichever order the corners come in
    void Triangle(u16 a, u16 b, u16 c) {
        Fvector ab, ac, face, normal;
        ab.sub(vertices[b].P, vertices[a].P);
        ac.sub(vertices[c].P, vertices[a].P);
        face.crossproduct(ab, ac);
        normal.add(vertices[a].N, vertices[b].N).add(vertices[c].N);
        if (face.dotproduct(normal) < 0.f)
            std::swap(b, c);
        indices.push_back(a);
        indices.push_back(b);
        indices.push_back(c);
    }
};

// Tangent along u, binormal along v (down the picture), and tangent x binormal = normal: the texture is not
// mirrored on any of the shapes.
void build_sphere(SMesh& mesh) {
    const u32 around = 48, down = 24;
    for (u32 j = 0; j <= down; ++j) {
        const float phi = PI * float(j) / float(down);
        for (u32 i = 0; i <= around; ++i) {
            const float theta = PI_MUL_2 * float(i) / float(around);
            Fvector n, t, b, p;
            n.set(sinf(phi) * cosf(theta), cosf(phi), sinf(phi) * sinf(theta));
            t.set(-sinf(theta), 0.f, cosf(theta));
            b.set(cosf(phi) * cosf(theta), -sinf(phi), cosf(phi) * sinf(theta));
            p.mul(n, kHalf);
            // twice around: the sphere is twice as long around as from pole to pole
            mesh.Add(p, n, t, b, 2.f * float(i) / float(around), float(j) / float(down));
        }
    }
    const u32 row = around + 1;
    for (u32 j = 0; j < down; ++j)
        for (u32 i = 0; i < around; ++i) {
            const u16 a = u16(j * row + i), b = u16(a + 1), c = u16(a + row), d = u16(c + 1);
            if (j != 0)
                mesh.Triangle(a, b, c);
            if (j != down - 1)
                mesh.Triangle(b, d, c);
        }
}

void add_quad(SMesh& mesh, const Fvector& centre, const Fvector& n, const Fvector& t, float half, float tiles) {
    Fvector b;
    b.crossproduct(n, t);
    u16 corner[4];
    for (u32 k = 0; k < 4; ++k) {
        const float st = (k & 1) ? 1.f : -1.f, sb = (k & 2) ? 1.f : -1.f;
        Fvector p = centre;
        p.mad(t, st * half).mad(b, sb * half);
        corner[k] = mesh.Add(p, n, t, b, (st + 1.f) * 0.5f * tiles, (sb + 1.f) * 0.5f * tiles);
    }
    mesh.Triangle(corner[0], corner[1], corner[2]);
    mesh.Triangle(corner[1], corner[3], corner[2]);
}

void build_cube(SMesh& mesh) {
    const Fvector faces[6][2] = { { { 0.f, 0.f, -1.f }, { 1.f, 0.f, 0.f } },  { { 0.f, 0.f, 1.f }, { -1.f, 0.f, 0.f } },
                                  { { 1.f, 0.f, 0.f }, { 0.f, 0.f, 1.f } },   { { -1.f, 0.f, 0.f }, { 0.f, 0.f, -1.f } },
                                  { { 0.f, 1.f, 0.f }, { 1.f, 0.f, 0.f } },   { { 0.f, -1.f, 0.f }, { 1.f, 0.f, 0.f } } };
    for (const auto& face : faces) {
        Fvector centre;
        centre.mul(face[0], kHalf);
        add_quad(mesh, centre, face[0], face[1], kHalf, 1.f);
    }
}

// Two metres across, lying flat a little under the centre: a piece of floor or ground
void build_plane(SMesh& mesh) {
    const Fvector centre = { 0.f, -kHalf, 0.f }, up = { 0.f, 1.f, 0.f }, right = { 1.f, 0.f, 0.f };
    add_quad(mesh, centre, up, right, 1.f, 2.f);
}

void write_header(IWriter& file, u8 type, const Fbox& box) {
    Fvector centre;
    box.getcenter(centre);
    file.open_chunk(OGF_HEADER);
    file.w_u8(xrOGF_FormatVersion);
    file.w_u8(type);
    file.w_u16(0);
    file.w_fvector3(box.min);
    file.w_fvector3(box.max);
    file.w_fvector3(centre);
    file.w_float(box.getradius());
    file.close_chunk();
}

// A rigid model of one bone and one part, as the game's own (CKinematics::Load, CSkeletonX::_Load)
void write_model(IWriter& file, const SMesh& mesh, LPCSTR texture) {
    Fbox box;
    box.invalidate();
    for (const vertBoned1W& vertex : mesh.vertices)
        box.modify(vertex.P);
    box.grow(EPS_L); // the plane has no height

    write_header(file, MT_SKELETON_RIGID, box);

    file.open_chunk(OGF_CHILDREN);
    file.open_chunk(0);
    {
        write_header(file, MT_SKELETON_GEOMDEF_ST, box);

        file.open_chunk(OGF_TEXTURE);
        file.w_stringZ(texture);
        file.w_stringZ(kShader);
        file.close_chunk();

        file.open_chunk(OGF_VERTICES);
        file.w_u32(OGF_VERTEXFORMAT_FVF_1L);
        file.w_u32(u32(mesh.vertices.size()));
        file.w(&mesh.vertices.front(), u32(mesh.vertices.size() * sizeof(vertBoned1W)));
        file.close_chunk();

        file.open_chunk(OGF_INDICES);
        file.w_u32(u32(mesh.indices.size()));
        file.w(&mesh.indices.front(), u32(mesh.indices.size() * sizeof(u16)));
        file.close_chunk();
    }
    file.close_chunk();
    file.close_chunk();

    Fobb obb;
    obb.m_rotate.identity();
    box.getcenter(obb.m_translate);
    box.getradius(obb.m_halfsize);

    file.open_chunk(OGF_S_BONE_NAMES);
    file.w_u32(1);
    file.w_stringZ("root");
    file.w_stringZ("");
    file.w(&obb, sizeof(obb));
    file.close_chunk();

    SBoneShape shape; // none: nothing collides with it
    SJointIKData joint;
    joint.Reset();
    joint.type = jtRigid;
    const Fvector zero = { 0.f, 0.f, 0.f };

    file.open_chunk(OGF_S_IKDATA);
    file.w_u32(1); // the version with friction
    file.w_stringZ("default_object");
    file.w(&shape, sizeof(shape));
    file.w_u32(joint.type);
    file.w(joint.limits, sizeof(SJointLimit) * 3);
    file.w_float(joint.spring_factor);
    file.w_float(joint.damping_factor);
    file.w_u32(joint.ik_flags.get());
    file.w_float(joint.break_force);
    file.w_float(joint.break_torque);
    file.w_float(joint.friction);
    file.w_fvector3(zero); // bind rotation
    file.w_fvector3(zero); // bind offset
    file.w_float(1.f);     // mass
    file.w_fvector3(zero); // centre of mass
    file.close_chunk();
}
} // namespace

LPCSTR CPreviewObject::ShapeName(EShape shape) {
    switch (shape) {
    case sSphere:
        return "sphere";
    case sCube:
        return "cube";
    case sPlane:
        return "plane";
    case sModel:
        return "model";
    default:
        return "?";
    }
}

CPreviewObject::CPreviewObject() : ISpatial(g_SpatialSpace), m_shape(sSphere), m_serial(0) {
    m_position.set(0.f, 0.f, 0.f);
    renderable.xform.identity();
    spatial.type = STYPE_RENDERABLE;
    spatial.sphere.set(m_position, 1.f);
}

CPreviewObject::~CPreviewObject() {
    Clear();
    spatial_unregister();
}

void CPreviewObject::Clear() {
    if (renderable.visual) {
        spatial_unregister();
        // with its base in the model pool: the next one is made from the materials as they are then
        ::Render->model_Delete(renderable.visual, TRUE);
    }
}

void CPreviewObject::SetPosition(const Fvector& position) {
    m_position = position;
    UpdateSpatial();
}

void CPreviewObject::UpdateSpatial() {
    renderable.xform.translate(m_position);
    if (!renderable.visual)
        return;
    spatial.sphere.set(Centre(), Radius());
    if (spatial.node_ptr)
        spatial_move();
    else
        spatial_register();
}

Fvector CPreviewObject::Centre() const {
    Fvector centre = m_position;
    if (renderable.visual)
        renderable.xform.transform_tiny(centre, renderable.visual->getVisData().sphere.P);
    return centre;
}

float CPreviewObject::Radius() const { return renderable.visual ? renderable.visual->getVisData().sphere.R : kHalf; }

bool CPreviewObject::Show(EShape shape, LPCSTR texture, LPCSTR model) {
    Clear();
    m_shape = shape;
    m_texture = texture ? texture : "";
    m_model = model ? model : "";

    if (shape == sModel) {
        string_path name, path;
        xr_strcpy(name, m_model.c_str());
        if (!strext(name) || 0 != stricmp(strext(name), ".ogf"))
            xr_strcat(name, ".ogf");
        if (!m_model.size() || !FS.exist(path, "$game_meshes$", name)) {
            Msg("! material editor: no model [%s]", m_model.c_str());
            return false;
        }
        renderable.visual = ::Render->model_Create(m_model.c_str());
    } else {
        if (!m_texture.size())
            return false;
        SMesh mesh;
        if (shape == sCube)
            build_cube(mesh);
        else if (shape == sPlane)
            build_plane(mesh);
        else
            build_sphere(mesh);

        CMemoryWriter file;
        write_model(file, mesh, m_texture.c_str());
        IReader reader(file.pointer(), file.size());
        string64 name;
        xr_sprintf(name, "$material_editor$\\%s_%u", ShapeName(shape), ++m_serial);
        renderable.visual = ::Render->model_Create(name, &reader);
    }
    if (!renderable.visual)
        return false;
    if (IKinematics* kinematics = renderable.visual->dcast_PKinematics()) {
        kinematics->CalculateBones_Invalidate();
        kinematics->CalculateBones(TRUE);
    }
    UpdateSpatial();
    return true;
}

bool CPreviewObject::Rebuild() {
    const shared_str texture = m_texture, model = m_model;
    return Show(m_shape, texture.c_str(), model.c_str());
}

void CPreviewObject::renderable_Render() {
    if (!renderable.visual)
        return;
    ::Render->set_Transform(&renderable.xform);
    ::Render->add_Visual(renderable.visual);
}
