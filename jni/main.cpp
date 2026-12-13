#include <jni.h>
#include <android/log.h>
#include <pthread.h>
#include <unistd.h>
#include <dlfcn.h>
#include <sys/mman.h>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <unordered_map>
#include <string>

#define LOG_TAG "PW20_MOD"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

void InlineHookARM32(void* target, void* hook, void** orig) {
    uintptr_t addr = reinterpret_cast<uintptr_t>(target);
    bool isThumb = (addr & 1) != 0;
    uintptr_t realAddr = addr & ~1;

    size_t pageSize = sysconf(_SC_PAGESIZE);
    uintptr_t pageStart = realAddr & ~(pageSize - 1);
    mprotect(reinterpret_cast<void*>(pageStart), pageSize * 2, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint8_t* trampoline = static_cast<uint8_t*>(
        mmap(nullptr, 64, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0)
    );

    if (isThumb) {
        memcpy(trampoline, reinterpret_cast<void*>(realAddr), 8);
        uint16_t* tr = reinterpret_cast<uint16_t*>(trampoline + 8);
        tr[0] = 0xF8DF; tr[1] = 0xF000;
        *reinterpret_cast<uint32_t*>(trampoline + 12) = (realAddr + 8) | 1;
        *orig = reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(trampoline) | 1);

        uint16_t* dst = reinterpret_cast<uint16_t*>(realAddr);
        dst[0] = 0xF8DF; dst[1] = 0xF000;
        *reinterpret_cast<uint32_t*>(realAddr + 4) = reinterpret_cast<uintptr_t>(hook);
    } else {
        memcpy(trampoline, reinterpret_cast<void*>(realAddr), 8);
        uint32_t* tr = reinterpret_cast<uint32_t*>(trampoline + 8);
        tr[0] = 0xE51FF004;
        tr[1] = realAddr + 8;
        *orig = trampoline;

        uint32_t* dst = reinterpret_cast<uint32_t*>(realAddr);
        dst[0] = 0xE51FF004;
        dst[1] = reinterpret_cast<uintptr_t>(hook);
    }

    __builtin___clear_cache(reinterpret_cast<char*>(realAddr), reinterpret_cast<char*>(realAddr + 16));
    __builtin___clear_cache(reinterpret_cast<char*>(trampoline), reinterpret_cast<char*>(trampoline + 32));
}

namespace RVA {
    constexpr uintptr_t Player_Start                 = 0x59FD74;
    constexpr uintptr_t Player_Update                = 0x5A099C;
    constexpr uintptr_t Player_ReduceKi              = 0x5A5014;
    constexpr uintptr_t Player_StartDash             = 0x5A5114;
    constexpr uintptr_t Player_PlayerHit             = 0x5AE64C;
    constexpr uintptr_t Player_GuardHit              = 0x5AD4D0;
    constexpr uintptr_t Player_ModifyHealth          = 0x5B17F8;
    constexpr uintptr_t Player_Detransform           = 0x5A5C3C;
    constexpr uintptr_t Battle_TransformCharacter    = 0xB39EFC;
    constexpr uintptr_t Battle_CharacterDied         = 0xB37788;
    constexpr uintptr_t Battle_SetStats              = 0xB2E770;
}

namespace Offsets {
    constexpr uintptr_t speed                     = 0x7C;
    constexpr uintptr_t totalHealth               = 0x90;
    constexpr uintptr_t totalKi                   = 0x94;
    constexpr uintptr_t health                    = 0x98;
    constexpr uintptr_t ki                        = 0x9C;
    constexpr uintptr_t attackDamage              = 0xA0;
    constexpr uintptr_t humanPlayer               = 0xC4;
    constexpr uintptr_t giant                     = 0x1CD;
    constexpr uintptr_t superArmor                = 0x194;
    constexpr uintptr_t dashing                   = 0x2B0;
    constexpr uintptr_t originalSpeed             = 0x2D4;

    // BattleSceneManager
    constexpr uintptr_t playerHealthBarImage      = 0x110;
    constexpr uintptr_t enemyHealthBarImage       = 0x120;
}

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

struct UnityColor { float r, g, b, a; };
constexpr float RESISTENCIA_GLOBAL = 1.5f;

struct FighterState {
    void* gameObject = nullptr;
    std::string nombreForma = "Base";
    std::string etiquetaReloj = "";
    float multBase = 3.0f;
    float multActual = 3.0f;

    float timerEstado = 0.0f;
    float timerEsquive = 0.0f;
    float timerSinGolpes = 0.0f;
    float timerDash = 0.0f;
    float timerQuietud = 0.0f;
    float timerVulnerable = 0.0f;

    int esquivesMax = 0;
    int esquivesRestantes = 0;
    float cooldownEsquive = 20.0f;
    int golpesSeguidos = 0;
    int bajasZombie = 0;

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
    bool esPiccolo = false;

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
void* g_LastAttackerPlayer = nullptr;
uintptr_t g_Il2CppBase = 0;

using il2cpp_resolve_icall_t = void* (*)(const char*);
il2cpp_resolve_icall_t fn_resolve_icall = nullptr;

std::string GetGameObjectName(void* componentOrGO, bool isComponent) {
    if (!componentOrGO || !fn_resolve_icall) return "";
    void* go = componentOrGO;
    if (isComponent) {
        auto getGO = reinterpret_cast<void*(*)(void*)>(fn_resolve_icall("UnityEngine.Component::get_gameObject"));
        if (!getGO) return "";
        go = getGO(componentOrGO);
    }
    if (!go) return "";
    auto getName = reinterpret_cast<void*(*)(void*)>(fn_resolve_icall("UnityEngine.Object::GetName"));
    if (!getName) return "";
    return ReadIl2CppString(getName(go));
}

void ConfigurarPersonajePorNombre(FighterState& st, const std::string& rawName) {
    st.nombreForma = rawName;
    std::string n = rawName;
    for (auto& c : n) c = tolower(c);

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
    st.esPiccolo = (n.find("piccolo") != std::string::npos);
    st.esBrolyZ = (n.find("broly") != std::string::npos && n.find("super") == std::string::npos && n.find("ssj4") == std::string::npos);
    st.esBrolySuper = (n.find("broly") != std::string::npos && n.find("super") != std::string::npos);
    st.esKrilin = (n.find("krillin") != std::string::npos || n.find("krilin") != std::string::npos);
    st.esRoshi = (n.find("roshi") != std::string::npos);

    st.esquivesMax = 0; st.esquivesRestantes = 0;

    if (n.find("gogeta") != std::string::npos && n.find("kaioken") != std::string::npos) {
        st.multBase = 2100.0f; st.timerEstado = 120.0f; st.etiquetaReloj = "FUSION KK";
    }
    else if (n.find("gogeta") != std::string::npos || n.find("vegetto") != std::string::npos || n.find("vegito") != std::string::npos) {
        if (n.find("rose") != std::string::npos) st.multBase = 1350.0f;
        else if (n.find("ssb") != std::string::npos || n.find("ssj4") != std::string::npos) st.multBase = 1500.0f;
        else st.multBase = 450.0f;
        st.timerEstado = 180.0f; st.etiquetaReloj = "FUSION";
    }
    else if (n.find("omni") != std::string::npos) st.multBase = 1500.0f;
    else if (n.find("limit") != std::string::npos && n.find("broly") != std::string::npos) st.multBase = 1150.0f;
    else if (n.find("universal") != std::string::npos) st.multBase = 1050.0f;
    else if (n.find("buutenks") != std::string::npos) {
        st.multBase = 1010.0f; st.timerEstado = 45.0f; st.etiquetaReloj = "ABSORCION";
    }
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
        if (n.find("ssj3") != std::string::npos) { st.multBase = 960.0f; st.timerEstado = 360.0f; st.etiquetaReloj = "FUSION"; }
        else if (n.find("ssj") != std::string::npos) { st.multBase = 120.0f; st.timerEstado = 720.0f; st.etiquetaReloj = "FUSION"; }
        else st.multBase = 24.0f;
    }
    else if (st.esBills) {
        st.multBase = 900.0f;
        st.esquivesMax = 3; st.esquivesRestantes = 3; st.cooldownEsquive = 29.0f;
    }
    else if (n.find("black") != std::string::npos && n.find("frieza") != std::string::npos) st.multBase = 880.0f;
    else if (n.find("mui") != std::string::npos) {
        if (n.find("kaioken") != std::string::npos) {
            st.multBase = 820.0f; st.timerEstado = 60.0f; st.etiquetaReloj = "LIMITE KKx2";
        } else st.multBase = 400.0f;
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
    else if (st.esKrilin) {
        if (n.find("buff") != std::string::npos) { st.esKrilinMusculoso = true; st.multBase = 9.0f; }
        else st.multBase = 1.2f;
    }
    else if (n.find("super") != std::string::npos || n.find("sh") != std::string::npos) st.multBase = 6.0f;
    else st.multBase = 3.0f;

    st.multActual = st.multBase;
}
void (*orig_PlayerStart)(void* instance, void* method);
void hook_PlayerStart(void* instance, void* method) {
    orig_PlayerStart(instance, method);
    if (!instance) return;

    FighterState& st = g_Fighters[instance];
    if (fn_resolve_icall) {
        auto getGO = reinterpret_cast<void*(*)(void*)>(fn_resolve_icall("UnityEngine.Component::get_gameObject"));
        if (getGO) st.gameObject = getGO(instance);
    }
    std::string objName = GetGameObjectName(instance, true);
    if (!objName.empty()) {
        ConfigurarPersonajePorNombre(st, objName);
    }
}

void (*orig_PlayerHit)(void* instance, void* attackerGO, void* method);
void hook_PlayerHit(void* instance, void* attackerGO, void* method) {
    g_LastAttackerPlayer = nullptr;
    if (attackerGO) {
        for (auto& pair : g_Fighters) {
            if (pair.second.gameObject == attackerGO) {
                g_LastAttackerPlayer = pair.first;
                break;
            }
        }
    }
    orig_PlayerHit(instance, attackerGO, method);
}

void (*orig_StartDash)(void* instance, void* method);
void hook_StartDash(void* instance, void* method) {
    orig_StartDash(instance, method);
    if (!instance) return;
    g_Fighters[instance].timerDash = 0.5f;
}

void (*orig_ReduceKi)(void* instance, float amount, void* method);
void hook_ReduceKi(void* instance, float amount, void* method) {
    if (!instance) return;
    FighterState& st = g_Fighters[instance];
    if (st.esAndroide || st.esZombie || st.sobrecargaFinal35s) return;

    float multCosto = 1.0f;
    std::string n = st.nombreForma;
    for (auto& c : n) c = tolower(c);

    if (n.find("base") != std::string::npos || n.find("mystic") != std::string::npos || n.find("ultimate") != std::string::npos) multCosto = 0.5f;
    else if (n.find("ssg") != std::string::npos) multCosto = 0.666f;
    else if (n.find("ssj3") != std::string::npos) multCosto = 1.2f;
    else if (n.find("super trunks") != std::string::npos) multCosto = 1.4f;
    else if (st.esBills) multCosto = 1.5f;

    orig_ReduceKi(instance, amount * multCosto, method);
}

void (*orig_Update)(void* instance, void* method);
void hook_Update(void* instance, void* method) {
    orig_Update(instance, method);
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

    // Relojes activos
    if (st.timerEstado > 0.0f) {
        float velReloj = (st.etiquetaReloj == "FUSION KK") ? 2.0f : 1.0f;
        st.timerEstado = std::max(0.0f, st.timerEstado - dt * velReloj);
        if (st.timerEstado == 0.0f && st.etiquetaReloj == "ABSORCION") st.multBase = 52.0f;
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
    if (st.esPiccolo && Read<bool>(instance, Offsets::giant)) multSituacional *= 1.7f;
    if (st.esGohan) {
        if (st.iraPermanente) multSituacional *= 2.8f;
        else if (st.iraEquipoActiva) multSituacional *= 2.0f;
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
        if (st.esPiccolo && Read<bool>(instance, Offsets::giant)) bonusVel = -0.10f;
        Write<float>(instance, Offsets::speed, origSpd * (1.0f + bonusVel));
    }

    bool sa = false;
    if (st.esZombie) sa = true;
    else if (st.frenesiHakai || ultimaBarra) sa = false;
    else sa = (st.multActual >= 100.0f);
    Write<bool>(instance, Offsets::superArmor, sa);
}

void (*orig_ModifyHealth)(void* instance, float amount, void* method);
void hook_ModifyHealth(void* instance, float amount, void* method) {
    if (!instance) return;
    FighterState& def = g_Fighters[instance];

    if (amount < 0.0f) {
        def.timerSinGolpes = 0.0f;
        if (def.esquivesRestantes > 0) {
            def.esquivesRestantes--;
            return;
        }

        // Relación proporcional real entre atacante y defensor
        float poderAtacante = def.multActual;
        if (g_LastAttackerPlayer && g_Fighters.count(g_LastAttackerPlayer)) {
            poderAtacante = g_Fighters[g_LastAttackerPlayer].multActual;
        }

        float ratioPoder = std::clamp(poderAtacante / std::max(1.0f, def.multActual), 0.15f, 8.0f);
        float danoNeto = ((-amount) * ratioPoder) / RESISTENCIA_GLOBAL;
        if (def.esRoshi && def.multBase >= 10.0f) danoNeto *= 0.5f;

        if (def.esVegeta && def.nombreForma.find("ego") != std::string::npos) {
            if (def.frenesiHakai) def.multBase += danoNeto;
            else if (def.multBase < 600.0f) def.multBase = std::min(600.0f, def.multBase + danoNeto * 0.20f);
        }
        if (def.esBrolyZ) def.multBase += danoNeto * 0.07f;
        if (def.esBrolySuper) def.multBase += danoNeto * 0.12f;

        if (def.esGohan) {
            def.golpesSeguidos++;
            if (def.golpesSeguidos > 8) def.endurecimientoActivo = true;
        }

        orig_ModifyHealth(instance, -danoNeto, method);
        return;
    }

    orig_ModifyHealth(instance, amount, method);
}

void (*orig_TransformCharacter)(void* instance, void* characterGO, void* transformNameStr, bool force, void* method);
void hook_TransformCharacter(void* instance, void* characterGO, void* transformNameStr, bool force, void* method) {
    orig_TransformCharacter(instance, characterGO, transformNameStr, force, method);
    std::string formName = ReadIl2CppString(transformNameStr);
    if (formName.empty()) return;

    for (auto& pair : g_Fighters) {
        if (pair.second.gameObject == characterGO) {
            ConfigurarPersonajePorNombre(pair.second, formName);
            break;
        }
    }
}

void (*orig_SetStats)(void* instance, void* method);
void hook_SetStats(void* instance, void* method) {
    orig_SetStats(instance, method);
    if (!instance || !fn_resolve_icall) return;

    auto setColor = reinterpret_cast<void(*)(void*, UnityColor)>(fn_resolve_icall("UnityEngine.UI.Graphic::set_color_Injected"));
    if (!setColor) return;

    for (auto& pair : g_Fighters) {
        bool isHuman = Read<bool>(pair.first, Offsets::humanPlayer);
        void* barImg = Read<void*>(instance, isHuman ? Offsets::playerHealthBarImage : Offsets::enemyHealthBarImage);
        if (!barImg) continue;

        FighterState& st = pair.second;
        if (st.esGohan && st.voluntadSupervivencia) setColor(barImg, {0.835f, 0.0f, 0.976f, 1.0f}); // #D500F9
        else if (st.esGohan && (st.iraEquipoActiva || st.iraPermanente)) setColor(barImg, {1.0f, 0.118f, 0.153f, 1.0f}); // #FF1E27
        else if (st.frenesiHakai) setColor(barImg, {0.482f, 0.122f, 0.635f, 1.0f}); // #7B1FA2
        else if (st.meditacionActiva) setColor(barImg, {0.698f, 0.922f, 0.949f, 1.0f}); // #B2EBF2
    }
}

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
    void* handle = dlopen("libil2cpp.so", RTLD_LAZY);
    if (handle) {
        fn_resolve_icall = reinterpret_cast<il2cpp_resolve_icall_t>(dlsym(handle, "il2cpp_resolve_icall"));
    }

    InlineHookARM32((void*)(g_Il2CppBase + RVA::Player_Start), (void*)hook_PlayerStart, (void**)&orig_PlayerStart);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Player_Update), (void*)hook_Update, (void**)&orig_Update);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Player_PlayerHit), (void*)hook_PlayerHit, (void**)&orig_PlayerHit);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Player_ModifyHealth), (void*)hook_ModifyHealth, (void**)&orig_ModifyHealth);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Player_ReduceKi), (void*)hook_ReduceKi, (void**)&orig_ReduceKi);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Player_StartDash), (void*)hook_StartDash, (void**)&orig_StartDash);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Battle_TransformCharacter), (void*)hook_TransformCharacter, (void**)&orig_TransformCharacter);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Battle_SetStats), (void*)hook_SetStats, (void**)&orig_SetStats);

    return nullptr;
}

extern "C" __attribute__((constructor)) __attribute__((used))
void InitMod() {
    pthread_t t;
    pthread_create(&t, nullptr, MainThread, nullptr);
}
