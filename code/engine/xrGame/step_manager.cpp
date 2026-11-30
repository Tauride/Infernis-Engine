#include "stdafx.h"
#include "step_manager.h"
#include "entity_alive.h"
#include "xrRender/Kinematics.h"
#include "level.h"
#include "gamepersistent.h"
#include "material_manager.h"
#include "profiler.h"
#include "IKLimbsController.h"

#ifdef DEBUG
BOOL debug_step_info = FALSE;
BOOL debug_step_info_load = FALSE;
#endif

extern float psHUDStepSoundVolume;

CStepManager::CStepManager() {}

CStepManager::~CStepManager() {}

DLL_Pure* CStepManager::_construct() {
    m_object = smart_cast<CEntityAlive*>(this);
    VERIFY(m_object);
    return (m_object);
}

void CStepManager::reload(LPCSTR section) {
    m_legs_count = pSettings->r_u8(section, "LegsCount");
    LPCSTR anim_section = pSettings->r_string(section, "step_params");

    if (!pSettings->section_exist(anim_section)) {
#ifdef DEBUG
        Msg("! no step_params section for :%s section :s", m_object->cName().c_str(), section);
#endif
        return;
    }
    VERIFY((m_legs_count >= MIN_LEGS_COUNT) && (m_legs_count <= MAX_LEGS_COUNT));

    SStepParam param;
    param.step[0].time = 0.1f; // avoid warning

    LPCSTR anim_name, val;
    string16 cur_elem;

    IKinematicsAnimated* skeleton_animated = smart_cast<IKinematicsAnimated*>(m_object->Visual());

    VERIFY3(skeleton_animated, "object is not animated", m_object->cNameVisual().c_str());
#ifdef DEBUG
    if (debug_step_info_load)
        Msg("loading step_params for object :%s, visual: %s, section: %s, step_params section: %s "
            " ",
            m_object->cName().c_str(), m_object->cNameVisual().c_str(), section, anim_section);
#endif

    for (u32 i = 0; pSettings->r_line(anim_section, i, &anim_name, &val); ++i) {
        _GetItem(val, 0, cur_elem);

        param.cycles = u8(atoi(cur_elem));
        R_ASSERT(param.cycles >= 1);

        for (u32 j = 0; j < m_legs_count; j++) {
            _GetItem(val, 1 + j * 2, cur_elem);
            param.step[j].time = float(atof(cur_elem));
            _GetItem(val, 1 + j * 2 + 1, cur_elem);
            param.step[j].power = float(atof(cur_elem));
            VERIFY(xr::valid(param.step[j].power));
        }

        MotionID motion_id = skeleton_animated->ID_Cycle_Safe(anim_name);
        if (!motion_id) {
#ifdef DEBUG

            IKinematicsAnimated* KA = smart_cast<IKinematicsAnimated*>(m_object->Visual());
            VERIFY(KA);

            Msg("! (CStepManager::reload) no anim :%s object:%s, visual: %s, step_params section: "
                "%s ",
                anim_name, m_object->cName().c_str(), m_object->cNameVisual().c_str(),
                anim_section);

#endif
            continue;
        }
#ifdef DEBUG
        if (debug_step_info_load) {
            IKinematicsAnimated* KA = smart_cast<IKinematicsAnimated*>(m_object->Visual());
            VERIFY(KA);
            std::pair<LPCSTR, LPCSTR> anim_name = KA->LL_MotionDefName_dbg(motion_id);
            Msg("step_params loaded for object :%s, visual: %s, motion: %s, anim set: %s  ",
                m_object->cName().c_str(), m_object->cNameVisual().c_str(), anim_name.first,
                anim_name.second);
        }
#endif
        m_steps_map.insert(std::make_pair(motion_id, param));
    }

#ifdef DEBUG
    if (m_steps_map.empty())
        Msg("! no steps info loaded for :%s, section :s, step_params section: %s ",
            m_object->cName().c_str(), section, anim_section);
#endif
    // reload foot bones
    for (u32 i = 0; i < MAX_LEGS_COUNT; i++)
        m_foot_bones[i] = BI_NONE;
    reload_foot_bones();

    m_time_anim_started = 0;
    m_blend = 0;
}

void CStepManager::on_animation_start(MotionID motion_id, CBlend* blend) {
    m_blend = blend;
    if (!m_blend)
        return;

    if (m_object->character_ik_controller())
        m_object->character_ik_controller()->PlayLegs(blend);

    m_time_anim_started = Device.dwTimeGlobal;

    // искать текущую анимацию в STEPS_MAP
    STEPS_MAP_IT it = m_steps_map.find(motion_id);
    if (it == m_steps_map.end()) {
#ifdef DEBUG
        if (debug_step_info) {
            IKinematicsAnimated* KA = smart_cast<IKinematicsAnimated*>(m_object->Visual());
            VERIFY(KA);
            std::pair<LPCSTR, LPCSTR> anim_name = KA->LL_MotionDefName_dbg(motion_id);
            Msg("! no step_params found for object :%s, visual: %s, motion: %s, anim set: %s  ",
                m_object->cName().c_str(), m_object->cNameVisual().c_str(), anim_name.first,
                anim_name.second);
        }
#endif
        m_step_info.disable = true;
        return;
    }

    m_step_info.disable = false;
    m_step_info.params = it->second;
    m_step_info.cur_cycle = 1; // all cycles are 1-based

    for (u32 i = 0; i < m_legs_count; i++) {
        m_step_info.activity[i].handled = false;
        m_step_info.activity[i].cycle = m_step_info.cur_cycle;
    }

    VERIFY(m_blend);
}

// Infernis: a foot set down in a filled rain puddle (level.puddles) steps in water. The puddle's surface must
// stand above the ground the object is on, by no more than puddle_step_depth: deeper than that it is not a
// puddle under the feet but a quad that hangs over lower ground or lies over a floor above.
static const float puddle_step_depth = 0.5f;
// A puddle is shallow water: only some of its steps raise a splash, and the player's own steps in it sound
// quieter than the water material's. The volume of a step is also how far NPCs hear it (xrSound takes the range
// of a sound's event from its volume), so other walkers' steps keep theirs.
static const float puddle_step_volume = 0.5f;
static const float puddle_splash_chance = 0.35f;

static bool puddle_step(CEntityAlive* object, const Fvector& foot, float wetness, SGameMtlPair*& pair,
                        Fvector& position) {
    const CLevelPuddles& puddles = Level().Puddles;
    Fvector start;
    start.set(foot.x, object->Position().y + puddle_step_depth, foot.z);
    CLevelPuddles::Hit surface;
    if (!puddles.Trace(start, Fvector().set(0.f, -1.f, 0.f), puddle_step_depth - 0.01f, wetness, surface))
        return false;

    SGameMtlPair* own = puddles.GetMaterialPair(object->material().self_material_idx());
    SGameMtlPair* water = own && !own->StepSounds.empty() ? own : puddles.GetDefaultStepPair();
    if (!water || water->StepSounds.empty())
        return false;

    pair = water;
    position = surface.Position;
    return true;
}

// Infernis: a foot set down on ground the level's wet mask has turned to standing water (level.wetmask). The
// step keeps the ground's own sound and gets a quiet water step with it; nothing splashes, and the ground
// raises no dust. Where the ground is only damp the step is the ground's.
static const float wet_ground_step_volume = 0.3f;   // of the step's own volume
static const float wet_ground_step_from = 0.6f;     // the wetness from which the ground stands as water
static const float wet_ground_step_height = 0.5f;   // how far a foot may be from the painted ground

// True on standing water; pair: the water step to play with the ground's, null if the walker has none.
static bool wet_ground_step(CEntityAlive* object, const Fvector& foot, SGameMtlPair*& pair) {
    pair = nullptr;
    if (!::Render->WetMaskEnabled())
        return false;
    const CLevelWetMask& mask = Level().WetMask;
    if (!mask.Valid())
        return false;
    Fvector place;
    place.set(foot.x, object->Position().y, foot.z);
    if (mask.WetnessAt(place, g_pGamePersistent->Environment().wetness_factor, wet_ground_step_height) <
        wet_ground_step_from)
        return false;
    pair = mask.GetStepPair(object->material().self_material_idx());
    return true;
}

void CStepManager::update(bool b_hud_view) {
    START_PROFILE("Step Manager")

    if (m_step_info.disable)
        return;
    if (!m_blend)
        return;

    float dist_sqr = m_object->Position().distance_to_sqr(Device.vCameraPosition);
    bool b_play = dist_sqr < 400.0f; // 20m

    // получить параметры шага
    SStepParam& step = m_step_info.params;
    u32 cur_time = Device.dwTimeGlobal;

    // время одного цикла анимации
    float cycle_anim_time = get_blend_time() / step.cycles;

    // пройти по всем ногам и проверить время
    SGameMtlPair* mtl_pair = 0;
    bool material_picked = false;

    for (u32 i = 0; i < m_legs_count; i++) {

        // если событие уже обработано для этой ноги, то skip
        if (m_step_info.activity[i].handled &&
            (m_step_info.activity[i].cycle == m_step_info.cur_cycle))
            continue;

        // вычислить смещённое время шага в соответствии с параметрами анимации ходьбы
        u32 offset_time =
            m_time_anim_started + u32(1000 * (cycle_anim_time * (m_step_info.cur_cycle - 1) +
                                              cycle_anim_time * step.step[i].time));
        if (offset_time <= cur_time) {

            if (!material_picked) {
                mtl_pair = m_object->material().get_current_pair();

                material_picked = true;
            }

            if (!mtl_pair)
                break;

            // Играть звук
            SGameMtlPair* const ground_pair = mtl_pair;
            Fvector splash_position;
            const float wetness = b_play && is_on_ground() ? Level().GetPuddleWetness() : 0.f;
            const bool in_puddle = wetness > 0.f &&
                puddle_step(m_object,
                            m_foot_bones[i] != BI_NONE ? get_foot_position(ELegType(i)) : m_object->Position(),
                            wetness, mtl_pair, splash_position);

            // (a puddle standing on wet ground is the puddle's step)
            SGameMtlPair* wet_pair = nullptr;
            const bool on_wet_ground = b_play && is_on_ground() && !in_puddle &&
                wet_ground_step(m_object,
                                m_foot_bones[i] != BI_NONE ? get_foot_position(ELegType(i)) : m_object->Position(),
                                wet_pair);

            if (b_play && is_on_ground())
                m_step_sound.play_next(mtl_pair, m_object,
                                       m_step_info.params.step[i].power *
                                           (in_puddle && b_hud_view ? puddle_step_volume : 1.f),
                                       b_hud_view);

            // Играть партиклы
            if (wet_pair)
                m_wet_step_sound.play_next(wet_pair, m_object,
                                           m_step_info.params.step[i].power * wet_ground_step_volume, b_hud_view);

            if (b_play && !mtl_pair->CollideParticles.empty() && !on_wet_ground &&
                (!in_puddle || ::Random.randF() < puddle_splash_chance)) {
                LPCSTR ps_name =
                    *mtl_pair
                         ->CollideParticles[::Random.randI(0, mtl_pair->CollideParticles.size())];

                //отыграть партиклы столкновения материалов
                CParticlesObject* ps = CParticlesObject::Create(ps_name, TRUE);

                // вычислить позицию и направленность партикла
                Fmatrix pos;

                // установить направление
                pos.k.set(Fvector().set(0.0f, 1.0f, 0.0f));
                Fvector::generate_orthonormal_basis(pos.k, pos.j, pos.i);

                // установить позицию
                pos.c.set(in_puddle ? splash_position : get_foot_position(ELegType(i)));

                ps->UpdateParent(pos, Fvector().set(0.f, 0.f, 0.f));
                GamePersistent().ps_needtoplay.push_back(ps);
            }

            mtl_pair = ground_pair; // the other legs pick their own

            // Play Camera FXs
            event_on_step();

            // обновить поле handle
            m_step_info.activity[i].handled = true;
            m_step_info.activity[i].cycle = m_step_info.cur_cycle;
        }
    }

    // определить текущий цикл
    if (m_step_info.cur_cycle < step.cycles)
        m_step_info.cur_cycle =
            1 + u8(float(cur_time - m_time_anim_started) / (1000.f * cycle_anim_time));

    // если анимация циклическая...
    u32 time_anim_end =
        m_time_anim_started + u32(get_blend_time() * 1000); // время завершения работы анимации
    if (!m_blend->stop_at_end && (time_anim_end < cur_time)) {

        m_time_anim_started = time_anim_end;
        m_step_info.cur_cycle = 1;

        for (u32 i = 0; i < m_legs_count; i++) {
            m_step_info.activity[i].handled = false;
            m_step_info.activity[i].cycle = m_step_info.cur_cycle;
        }
    }
    STOP_PROFILE
}

//////////////////////////////////////////////////////////////////////////
// Function for foot processing
//////////////////////////////////////////////////////////////////////////
Fvector CStepManager::get_foot_position(ELegType leg_type) {
    R_ASSERT2(m_foot_bones[leg_type] != BI_NONE, "foot bone had not been set");

    IKinematics* pK = smart_cast<IKinematics*>(m_object->Visual());
    const Fmatrix& bone_transform = pK->LL_GetBoneInstance(m_foot_bones[leg_type]).mTransform;

    Fmatrix global_transform;
    global_transform.mul_43(m_object->XFORM(), bone_transform);

    return global_transform.c;
}

void CStepManager::load_foot_bones(CInifile::Sect& data) {
    for (auto I = data.Data.cbegin(); I != data.Data.cend(); ++I) {
        const CInifile::Item& item = *I;

        u16 index = smart_cast<IKinematics*>(m_object->Visual())->LL_BoneID(*item.second);
        VERIFY3(index != BI_NONE, "foot bone not found", *item.second);

        if (xr_strcmp(*item.first, "front_left") == 0)
            m_foot_bones[eFrontLeft] = index;
        else if (xr_strcmp(*item.first, "front_right") == 0)
            m_foot_bones[eFrontRight] = index;
        else if (xr_strcmp(*item.first, "back_right") == 0)
            m_foot_bones[eBackRight] = index;
        else if (xr_strcmp(*item.first, "back_left") == 0)
            m_foot_bones[eBackLeft] = index;
    }
}

void CStepManager::reload_foot_bones() {
    CInifile* ini = smart_cast<IKinematics*>(m_object->Visual())->LL_UserData();
    if (ini && ini->section_exist("foot_bones")) {
        load_foot_bones(ini->r_section("foot_bones"));
    } else {
        if (!pSettings->line_exist(*m_object->cNameSect(), "foot_bones"))
            R_ASSERT2(false, "section [foot_bones] not found in monster user_data");
        load_foot_bones(
            pSettings->r_section(pSettings->r_string(*m_object->cNameSect(), "foot_bones")));
    }

    // проверка на соответсвие
    int count = 0;
    for (u32 i = 0; i < MAX_LEGS_COUNT; i++)
        if (m_foot_bones[i] != BI_NONE)
            count++;

    VERIFY(count == m_legs_count);
}

float CStepManager::get_blend_time() { return (m_blend->timeTotal / m_blend->speed); }

void CStepManager::material_sound::play_next(SGameMtlPair* mtl_pair, CEntityAlive* object,
                                             float volume, bool b_hud_mode) {
    if (mtl_pair->StepSounds.empty())
        return;

    Fvector sound_pos = object->Position();
    sound_pos.y += 0.5;

    if (last_mtl_pair != mtl_pair || m_last_step_sound_played == u8(-1)) {
        m_last_step_sound_played = u8(Random.randI(mtl_pair->StepSounds.size()));
        last_mtl_pair = mtl_pair;
    } else {

        u8 new_played =
            u8((m_last_step_sound_played + 1 + Random.randI(mtl_pair->StepSounds.size() - 1)) %
               mtl_pair->StepSounds.size());

        m_last_step_sound_played = new_played;
    }

    float vol = (b_hud_mode) ? volume * psHUDStepSoundVolume : volume;
    if (b_hud_mode)
        sound_pos.set(0, 0, 0);

    mtl_pair->StepSounds[m_last_step_sound_played].play_no_feedback(object, b_hud_mode ? sm_2D : 0,
                                                                    0, &sound_pos, &vol);
}