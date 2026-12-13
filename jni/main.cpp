#include <jni.h>
#include <android/log.h>
#include <pthread.h>
#include <unistd.h>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <unordered_map>
#include <string>
#include "Dobby/dobby.h"

#define LOG_TAG "PW20_MOD"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

// ============================================================================
// 1. OFFSETS EXACTOS DE DUMP.CS (POWER WARRIORS 20.0 - ARMEABI-V7A)
// ============================================================================
namespace RVA {
    constexpr uintptr_t Player_Start                 = 0x59FD74;
    constexpr uintptr_t Player_Update                = 0x5A099C;
    constexpr uintptr_t Player_HandleBars            = 0x5A1804;
    constexpr uintptr_t Player_HandleEvade           = 0x5A44F4;
    constexpr uintptr_t Player_ReduceKi              = 0x5A5014;
    constexpr uintptr_t Player_StartDash             = 0x5A5114;
    constexpr uintptr_t Player_Detransform           = 0x5A5C3C;
    constexpr uintptr_t Player_GuardHit              = 0x5AD4D0;
    constexpr uintptr_t Player_PlayerHit             = 0x5AE64C;
    constexpr uintptr_t Player_ModifyHealth          = 0x5B17F8;
    constexpr uintptr_t Player_StartStun             = 0x599620;
    constexpr uintptr_t Player_KillPlayer            = 0x5AC844;
    constexpr uintptr_t Battle_TransformCharacter    = 0xB39EFC;
    constexpr uintptr_t Battle_CharacterDied         = 0xB37788;
    constexpr uintptr_t Battle_SetStats              = 0xB2E770;
}

namespace Offsets {
    // PlayerController Fields
    constexpr uintptr_t fullSpecialDamage         = 0x4C;
    constexpr uintptr_t usesKi                    = 0x6D;
    constexpr uintptr_t energyCost                = 0x78;
    constexpr uintptr_t speed                     = 0x7C;
    constexpr uintptr_t specialMiddleDamage       = 0x80;
    constexpr uintptr_t totalHealth               = 0x90;
    constexpr uintptr_t totalKi                   = 0x94;
    constexpr uintptr_t health                    = 0x98;
    constexpr uintptr_t ki                        = 0x9C;
    constexpr uintptr_t attackDamage              = 0xA0;
    constexpr uintptr_t energyDamage              = 0xA4;
    constexpr uintptr_t specialDamage             = 0xA8;
    constexpr uintptr_t dashAttackMult            = 0xAC;
    constexpr uintptr_t dashEnergyMult            = 0xB0;
    constexpr uintptr_t dashSpecialMult           = 0xB4;
    constexpr uintptr_t strongAttackDamage        = 0xB8;
    constexpr uintptr_t rushAttackDamage          = 0xBC;
    constexpr uintptr_t strongEnergyDamage        = 0xC0;
    constexpr uintptr_t humanPlayer               = 0xC4;
    constexpr uintptr_t giant                     = 0x1CD;
    constexpr uintptr_t guardAbsorbAll            = 0x1DC;
    constexpr uintptr_t defenseIncreasePercent    = 0x1E4;
    constexpr uintptr_t dead                      = 0x181;
    constexpr uintptr_t superArmor                = 0x194;
    constexpr uintptr_t detransformationUnlocked  = 0x19F;
    constexpr uintptr_t dashing                   = 0x2B0;
    constexpr uintptr_t invincible                = 0x2B3;
    constexpr uintptr_t originalSpeed             = 0x2D4;

    // BattleSceneManager Fields
    constexpr uintptr_t playerHealthBarImage      = 0x110;
    constexpr uintptr_t enemyHealthBarImage       = 0x120;
}

// ============================================================================
// 2. HELPERS DE MEMORIA Y LECTURA DE STRINGS IL2CPP
// ============================================================================
template<typename T>
T Read(void* inst, uintptr_t off) {
    return *reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(inst) + off);
}

template<typename T>
void Write(void* inst, uintptr_t off, T val) {
    *reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(inst) + off) = val;
}

std::string ReadIl2CppString(void* strPtr) {
    if (!strPtr) return "";
    int32_t len = *reinterpret_cast<int32_t*>(reinterpret_cast<uintptr_t>(strPtr) + 0x8);
    if (len <= 0 || len > 128) return "";
    uint16_t* chars = reinterpret_cast<uint16_t*>(reinterpret_cast<uintptr_t>(strPtr) + 0xC);
    std::string res;
    res.reserve(len);
    for (int i = 0; i < len; ++i) {
        if (chars[i] < 128) res.push_back(static_cast<char>(chars[i]));
    }
    return res;
}

// ============================================================================
// 3. TABLA MAESTRA DE PODER Y ESTADOS DINÁMICOS POR PERSONAJE
// ============================================================================
constexpr float RESISTENCIA_GLOBAL = 1.5f;

struct FighterState {
    std::string nombreForma = "Base";
    float multBase = 3.0f;
    float multActual = 3.0f;
    float multExtra = 1.0f;

    // Timers y Contadores
    float timerEstado = 0.0f;         // Fusión, Ira, Meditación, Sobrecarga 35s, Buutenks
    float timerQuietud = 0.0f;        // Meditación Goku UI (15s) / Guardia Supervivencia Gohan (5s)
    float timerEsquive = 0.0f;
    float timerVulnerable = 0.0f;     // Maestro Roshi (7s / 21s)
    float timerSinGolpes = 0.0f;      // Regeneración Majin (3s)
    float timerDash = 0.0f;           // 0.5s post-dash

    int esquivesMax = 0;
    int esquivesRestantes = 0;
    float cooldownEsquive = 20.0f;

    int golpesSeguidos = 0;
    int superRecibidos = 0;
    int bajasZombie = 0;

    // Flags de Facción / Personaje
    bool esMajin = false;
    bool esAndroide = false;
    bool esZombie = false;
    bool esAngel = false;
    bool esBills = false;
    bool esGoku = false;
    bool esVegeta = false;
    bool esGohan = false;
    bool esBrolyZ = false;
    bool esBrolySuper = false;
    bool esKrilin = false;
    bool esKrilinMusculoso = false;
    bool esRoshi = false;
    bool ataqueCortante = false;

    // Estados Especiales Activos
    bool endurecimientoActivo = false;
    bool voluntadSupervivencia = false;
    bool iraEquipoActiva = false;
    bool iraPermanente = false;
    bool meditacionActiva = false;
    bool frenesiHakai = false;
    bool sobrecargaFinal35s = false;
    bool caminoMaestriaActivo = false;
};

std::unordered_map<void*, FighterState> g_Fighters;
uintptr_t g_Il2CppBase = 0;

void ConfigurarPersonajePorNombre(FighterState& st, const std::string& rawName) {
    st.nombreForma = rawName;
    std::string n = rawName;
    for (auto& c : n) c = tolower(c);

    // Reset de flags de forma
    st.ataqueCortante = (n.find("trunks") != std::string::npos || n.find("janemba") != std::string::npos ||
                         n.find("zamasu") != std::string::npos || n.find("rose") != std::string::npos ||
                         n.find("tapion") != std::string::npos || n.find("yajirobe") != std::string::npos);

    st.esMajin = (n.find("buu") != std::string::npos || n.find("boo") != std::string::npos || n.find("uub") != std::string::npos);
    st.esAndroide = (n.find("android") != std::string::npos || n.find("17") != std::string::npos ||
                     n.find("18") != std::string::npos || n.find("16") != std::string::npos ||
                     n.find("13") != std::string::npos || n.find("gamma") != std::string::npos);
    st.esZombie = (n.find("zombie") != std::string::npos);
    st.esAngel = (n.find("whis") != std::string::npos || n.find("vados") != std::string::npos ||
                  n.find("daishinkan") != std::string::npos || n.find("marcarita") != std::string::npos ||
                  n.find("cus") != std::string::npos || n.find("korn") != std::string::npos || n.find("merus") != std::string::npos);
    st.esBills = (n.find("beerus") != std::string::npos || n.find("bills") != std::string::npos);
    st.esGoku = (n.find("goku") != std::string::npos);
    st.esVegeta = (n.find("vegeta") != std::string::npos);
    st.esGohan = (n.find("gohan") != std::string::npos);
    st.esBrolyZ = (n.find("broly") != std::string::npos && n.find("super") == std::string::npos && n.find("ssj4") == std::string::npos);
    st.esBrolySuper = (n.find("broly") != std::string::npos && n.find("super") != std::string::npos);
    st.esKrilin = (n.find("krillin") != std::string::npos || n.find("krilin") != std::string::npos);
    st.esRoshi = (n.find("roshi") != std::string::npos);

    // Asignación Directa por Fase (Prioridad Top General)
    if (n.find("gogeta") != std::string::npos && n.find("kaioken") != std::string::npos) { st.multBase = 2100.0f; st.timerEstado = 120.0f; }
    else if (n.find("gogeta") != std::string::npos || n.find("vegetto") != std::string::npos || n.find("vegito") != std::string::npos) {
        if (n.find("rose") != std::string::npos) st.multBase = 1350.0f;
        else if (n.find("ssb") != std::string::npos || n.find("ssj4") != std::string::npos) st.multBase = 1500.0f;
        else st.multBase = 450.0f;
        st.timerEstado = 180.0f;
    }
    else if (n.find("omni") != std::string::npos) st.multBase = 1500.0f;
    else if (n.find("limit") != std::string::npos && n.find("broly") != std::string::npos) st.multBase = 1150.0f;
    else if (n.find("universal") != std::string::npos) st.multBase = 1050.0f;
    else if (n.find("buutenks") != std::string::npos) { st.multBase = 1010.0f; st.timerEstado = 45.0f; }
    else if (st.esAngel) {
        st.multBase = (n.find("merus") != std::string::npos) ? 450.0f : 1000.0f;
        st.esquivesMax = 4; st.esquivesRestantes = 4; st.cooldownEsquive = 21.0f;
    }
    else if (n.find("cumber") != std::string::npos) {
        if (n.find("ssj3") != std::string::npos) st.multBase = 990.0f;
        else if (n.find("ssj") != std::string::npos) st.multBase = 616.0f;
        else st.multBase = 160.0f;
    }
    else if (n.find("gotenks") != std::string::npos) {
        if (n.find("ssj3") != std::string::npos) { st.multBase = 960.0f; st.timerEstado = 360.0f; }
        else if (n.find("ssj") != std::string::npos) { st.multBase = 120.0f; st.timerEstado = 720.0f; }
        else st.multBase = 24.0f;
    }
    else if (st.esBills) {
        st.esquivesMax = 3; st.esquivesRestantes = 3; st.cooldownEsquive = 29.0f;
    }
    else if (n.find("black") != std::string::npos && n.find("frieza") != std::string::npos) st.multBase = 880.0f;
    else if (n.find("mui") != std::string::npos) {
        st.multBase = (n.find("kaioken") != std::string::npos) ? 820.0f : 400.0f;
        if (n.find("kaioken") != std::string::npos) st.timerEstado = 60.0f;
        st.esquivesMax = 3; st.esquivesRestantes = 3; st.cooldownEsquive = 20.0f;
    }
    else if (n.find("ui") != std::string::npos || n.find("omen") != std::string::npos) {
        st.multBase = 290.0f;
        st.esquivesMax = 3; st.esquivesRestantes = 3; st.cooldownEsquive = 20.0f;
    }
    else if (n.find("ego") != std::string::npos) st.multBase = 380.0f;
    else if (n.find("beast") != std::string::npos || n.find("bestia") != std::string::npos) {
        st.multBase = 300.0f;
        st.esquivesMax = 1; st.esquivesRestantes = 1; st.cooldownEsquive = 20.0f;
    }
    else if (n.find("orange") != std::string::npos) st.multBase = 260.0f;
    else if (n.find("jiren") != std::string::npos) st.multBase = (n.find("full") != std::string::npos) ? 400.0f : 240.0f;
    else if (n.find("ssb") != std::string::npos || n.find("blue") != std::string::npos) {
        st.multBase = (n.find("kaioken") != std::string::npos || n.find("evol") != std::string::npos) ? 300.0f : 200.0f;
    }
    else if (n.find("ssj4") != std::string::npos) st.multBase = (n.find("xeno") != std::string::npos) ? 210.0f : 140.0f;
    else if (st.esZombie) st.multBase = 190.0f;
    else if (n.find("hit") != std::string::npos) { st.multBase = 160.0f; st.esquivesMax = 1; st.esquivesRestantes = 1; st.cooldownEsquive = 15.0f; }
    else if (n.find("ssg") != std::string::npos || n.find("god") != std::string::npos) st.multBase = 110.0f;
    else if (n.find("mystic") != std::string::npos || n.find("ultimate") != std::string::npos) st.multBase = 100.0f;
    else if (n.find("ssj3") != std::string::npos) st.multBase = 60.0f;
    else if (n.find("ssj2") != std::string::npos) st.multBase = (st.esGohan && n.find("teen") != std::string::npos) ? 32.0f : 45.0f;
    else if (n.find("ssj") != std::string::npos) st.multBase = (n.find("super trunks") != std::string::npos) ? 70.0f : 15.0f;
    else if (st.esBrolyZ || st.esBrolySuper) st.multBase = 40.0f;
    else if (n.find("cell") != std::string::npos) st.multBase = (n.find("super") != std::string::npos) ? 29.0f : 25.0f;
    else if (st.esMajin) st.multBase = 40.0f;
    else if (st.esAndroide) st.multBase = 15.0f;
    else if (st.esRoshi) {
        st.multBase = (n.find("buff") != std::string::npos || n.find("full") != std::string::npos) ? 10.0f : 1.0f;
        if (st.multBase >= 10.0f) { st.esquivesMax = 2; st.esquivesRestantes = 2; st.cooldownEsquive = 30.0f; }
    }
    else if (st.esKrilin) st.multBase = 1.2f;
    else if (n.find("super") != std::string::npos || n.find("sh") != std::string::npos) st.multBase = 6.0f;
    else st.multBase = 3.0f;

    st.multActual = st.multBase;
}

// ============================================================================
// 4. HOOKS DE COMBATE (PLAYERCONTROLLER Y BATTLESCENEMANAGER)
// ============================================================================

void (*orig_StartStun)(void* instance, float time);
void hook_StartStun(void* instance, float time) {
    return;
}

void (*orig_StartDash)(void* instance);
void hook_StartDash(void* instance) {
    orig_StartDash(instance);
    if (!instance) return;
    FighterState& st = g_Fighters[instance];
    st.timerDash = 0.5f;
    float multDash = (st.esVegeta && st.nombreForma.find("ego") != std::string::npos) ? 2.2f : 1.5f;
    Write<float>(instance, Offsets::dashAttackMult, multDash);
    Write<float>(instance, Offsets::dashEnergyMult, multDash);
    Write<float>(instance, Offsets::dashSpecialMult, multDash);
}

void (*orig_ReduceKi)(void* instance, float amount);
void hook_ReduceKi(void* instance, float amount) {
    if (!instance) return;
    FighterState& st = g_Fighters[instance];

    if (st.esAndroide || st.esZombie || st.sobrecargaFinal35s) {
        return;
    }

    float multCosto = 1.0f;
    std::string n = st.nombreForma;
    for (auto& c : n) c = tolower(c);

    if (n.find("base") != std::string::npos || n.find("mystic") != std::string::npos || n.find("ultimate") != std::string::npos) {
        multCosto = 0.5f;
    } else if (n.find("ssg") != std::string::npos) {
        multCosto = 0.666f;
    } else if (n.find("ssj3") != std::string::npos) {
        multCosto = 1.2f;
    } else if (n.find("super trunks") != std::string::npos) {
        multCosto = 1.4f;
    } else if (st.esBills) {
        multCosto = 1.5f;
    }

    orig_ReduceKi(instance, amount * multCosto);
}

void (*orig_Update)(void* instance);
void hook_Update(void* instance) {
    orig_Update(instance);
    if (!instance) return;

    FighterState& st = g_Fighters[instance];
    float dt = 0.0166f;
    float hp = Read<float>(instance, Offsets::health);
    float maxHp = Read<float>(instance, Offsets::totalHealth);
    float ki = Read<float>(instance, Offsets::ki);
    float maxKi = Read<float>(instance, Offsets::totalKi);
    bool ultimaBarra = (maxHp > 0.0f && hp <= maxHp * 0.33f);
    bool barraAmarilla = (maxHp > 0.0f && hp <= maxHp * 0.66f);

    if (st.esAndroide || st.esZombie || st.sobrecargaFinal35s) {
        Write<float>(instance, Offsets::ki, maxKi);
    }

    st.timerSinGolpes += dt;
    if (st.esMajin && st.timerSinGolpes >= 3.0f && hp > 0.0f && hp < maxHp) {
        Write<float>(instance, Offsets::health, std::min(maxHp, hp + (maxHp * 0.03f * dt)));
    }

    if (st.esGohan && st.nombreForma.find("ssj2") != std::string::npos && st.multBase < 45.0f) {
        st.multBase = std::min(45.0f, st.multBase + 0.25f * dt);
    }
    if (st.esGohan && st.nombreForma.find("beast") != std::string::npos && st.multBase < 460.0f) {
        st.multBase = std::min(460.0f, st.multBase + 1.5f * dt);
    }
    if (st.esVegeta && st.nombreForma.find("ego") != std::string::npos) {
        if (ultimaBarra && !st.frenesiHakai) {
            st.frenesiHakai = true;
            st.multBase = 900.0f;
        } else if (!st.frenesiHakai) {
            if (barraAmarilla && st.multBase < 600.0f) st.multBase = 600.0f;
            else if (st.multBase < 600.0f) st.multBase = std::min(600.0f, st.multBase + 1.5f * dt);
        }
        if (st.frenesiHakai && ki < maxKi * 0.5f) {
            Write<float>(instance, Offsets::ki, maxKi * 0.5f);
        }
    }
    if (st.esBrolyZ) st.multBase += 0.50f * dt;
    if (st.esBrolySuper) st.multBase += 1.00f * dt;

    if (st.esquivesMax > 0 && st.esquivesRestantes < st.esquivesMax) {
        st.timerEsquive += dt;
        if (st.timerEsquive >= st.cooldownEsquive) {
            st.timerEsquive = 0.0f;
            st.esquivesRestantes = st.esquivesMax;
        }
    }

    float multSituacional = 1.0f;
    if (st.esGohan) {
        if (st.iraPermanente) multSituacional = 2.8f;
        else if (st.iraEquipoActiva) multSituacional = 2.0f;
        else {
            if (st.endurecimientoActivo) multSituacional *= 1.5f;
            if (st.voluntadSupervivencia) multSituacional *= 1.5f;
        }
    }
    if (st.timerDash > 0.0f) {
        st.timerDash -= dt;
        multSituacional *= (st.esVegeta && st.nombreForma.find("ego") != std::string::npos) ? 2.2f : 1.5f;
    }

    float bonoMeditacion = st.meditacionActiva ? 200.0f : 0.0f;
    st.multActual = (st.multBase + bonoMeditacion) * multSituacional;

    float origSpd = Read<float>(instance, Offsets::originalSpeed);
    if (origSpd > 0.0f) {
        float bonusVel = std::min(0.25f, std::floor(st.multActual / 100.0f) * 0.05f);
        if (st.esBills) bonusVel = 0.35f;
        if (st.sobrecargaFinal35s) bonusVel = 1.00f;
        Write<float>(instance, Offsets::speed, origSpd * (1.0f + bonusVel));
    }

    Write<float>(instance, Offsets::attackDamage, st.multActual * 0.50f);
    Write<float>(instance, Offsets::energyDamage, st.multActual * (st.esVegeta ? 1.00f : 0.40f));
    Write<float>(instance, Offsets::specialDamage, st.multActual * 1.60f);
    Write<float>(instance, Offsets::fullSpecialDamage, st.multActual * 3.00f);

    bool sa = false;
    if (st.esZombie) sa = true;
    else if (st.frenesiHakai || ultimaBarra) sa = false;
    else sa = (st.multActual >= 100.0f);
    Write<bool>(instance, Offsets::superArmor, sa);
}

void (*orig_ModifyHealth)(void* instance, float amount);
void hook_ModifyHealth(void* instance, float amount) {
    if (!instance) return;
    FighterState& st = g_Fighters[instance];

    if (amount < 0.0f) {
        st.timerSinGolpes = 0.0f;

        if (st.esquivesRestantes > 0) {
            st.esquivesRestantes--;
            return;
        }

        float danoNeto = (-amount) / RESISTENCIA_GLOBAL;
        if (st.esRoshi && st.multBase >= 10.0f) danoNeto *= 0.5f;

        if (st.esVegeta && st.nombreForma.find("ego") != std::string::npos) {
            if (st.frenesiHakai) st.multBase += danoNeto;
            else if (st.multBase < 600.0f) st.multBase = std::min(600.0f, st.multBase + danoNeto * 0.20f);
        }
        if (st.esBrolyZ) st.multBase += danoNeto * 0.07f;
        if (st.esBrolySuper) st.multBase += danoNeto * 0.12f;

        if (st.esGohan) {
            st.golpesSeguidos++;
            if (st.golpesSeguidos > 8) st.endurecimientoActivo = true;
        }

        orig_ModifyHealth(instance, -danoNeto);
        return;
    }

    orig_ModifyHealth(instance, amount);
}

void (*orig_TransformCharacter)(void* instance, void* characterGO, void* transformNameStr, bool force);
void hook_TransformCharacter(void* instance, void* characterGO, void* transformNameStr, bool force) {
    orig_TransformCharacter(instance, characterGO, transformNameStr, force);
    std::string formName = ReadIl2CppString(transformNameStr);
    for (auto& pair : g_Fighters) {
        ConfigurarPersonajePorNombre(pair.second, formName);
    }
}

// ============================================================================
// 5. HILO PRINCIPAL DE INYECCIÓN
// ============================================================================
uintptr_t FindLibBase(const char* name) {
    FILE* fp = fopen("/proc/self/maps", "r");
    if (!fp) return 0;
    char line[512];
    uintptr_t base = 0;
    while (fgets(line, sizeof(line), fp)) {
        if (strstr(line, name)) {
            base = strtoull(line, nullptr, 16);
            break;
        }
    }
    fclose(fp);
    return base;
}

void* MainThread(void*) {
    while ((g_Il2CppBase = FindLibBase("libil2cpp.so")) == 0) {
        usleep(100000);
    }
    LOGI("PW20 Mod activado. Base libil2cpp.so: 0x%x", g_Il2CppBase);

    DobbyHook((void*)(g_Il2CppBase + RVA::Player_Update), (void*)hook_Update, (void**)&orig_Update);
    DobbyHook((void*)(g_Il2CppBase + RVA::Player_ModifyHealth), (void*)hook_ModifyHealth, (void**)&orig_ModifyHealth);
    DobbyHook((void*)(g_Il2CppBase + RVA::Player_ReduceKi), (void*)hook_ReduceKi, (void**)&orig_ReduceKi);
    DobbyHook((void*)(g_Il2CppBase + RVA::Player_StartDash), (void*)hook_StartDash, (void**)&orig_StartDash);
    DobbyHook((void*)(g_Il2CppBase + RVA::Player_StartStun), (void*)hook_StartStun, (void**)&orig_StartStun);
    DobbyHook((void*)(g_Il2CppBase + RVA::Battle_TransformCharacter), (void*)hook_TransformCharacter, (void**)&orig_TransformCharacter);

    return nullptr;
}

__attribute__((constructor))
void InitMod() {
    pthread_t t;
    pthread_create(&t, nullptr, MainThread, nullptr);
}

        st.multBase = 900.0f;
