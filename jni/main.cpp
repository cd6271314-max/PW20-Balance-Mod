#include <jni.h>
#include <android/log.h>
#include <pthread.h>
#include <unistd.h>
#include <dlfcn.h>
#include <sys/mman.h>
#include <cstring>
#include <cstdint>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <algorithm>
#include <cstdio>

#define LOG_TAG "PW20_MOD_V5"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

static uintptr_t g_Il2CppBase = 0;

bool InlineHookARM32(void* target, void* detour, void** original) {
    if (!target || !detour) return false;
    uintptr_t addr = reinterpret_cast<uintptr_t>(target);
    if (addr & 1) return false;

    size_t pageSize = sysconf(_SC_PAGESIZE);
    uintptr_t pageStart = addr & ~(pageSize - 1);

    uint8_t* trampoline = (uint8_t*)mmap(nullptr, pageSize, PROT_READ | PROT_WRITE | PROT_EXEC,
                                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (trampoline == MAP_FAILED) return false;

    memcpy(trampoline, (void*)addr, 8);
    uint32_t* trampCode = (uint32_t*)(trampoline + 8);
    trampCode[0] = 0xE51FF004;
    trampCode[1] = (uint32_t)(addr + 8);
    __builtin___clear_cache((char*)trampoline, (char*)(trampoline + 16));

    if (original) *original = (void*)trampoline;

    if (mprotect((void*)pageStart, pageSize * 2, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) {
        return false;
    }

    uint32_t* targetCode = (uint32_t*)addr;
    targetCode[0] = 0xE51FF004;
    targetCode[1] = (uint32_t)detour;
    __builtin___clear_cache((char*)addr, (char*)(addr + 8));

    return true;
}

namespace RVA {
    constexpr uintptr_t Player_Start              = 0x59FD74;
    constexpr uintptr_t Player_Update             = 0x5A099C;
    constexpr uintptr_t Player_ReduceKi           = 0x5A5014;
    constexpr uintptr_t Player_StartDash          = 0x5A5114;
    constexpr uintptr_t Player_Detransform        = 0x5A5C3C;
    constexpr uintptr_t Player_GuardHit           = 0x5AD4D0;
    constexpr uintptr_t Player_PlayerHit          = 0x5AE64C;
    constexpr uintptr_t Player_ModifyHealth       = 0x5B17F8;

    constexpr uintptr_t Stats_GetByName           = 0x605CEC;

    constexpr uintptr_t Battle_SetStats           = 0xB2E770;
    constexpr uintptr_t Battle_OnGUI              = 0xB328A0;
    constexpr uintptr_t Battle_CharacterDied      = 0xB37788;
    constexpr uintptr_t Battle_TransformCharacter = 0xB39EFC;
}

namespace Offsets {
    constexpr uintptr_t fullSpecialDamage      = 0x4C;
    constexpr uintptr_t usesKi                 = 0x6D;
    constexpr uintptr_t energyCost             = 0x78;
    constexpr uintptr_t speed                  = 0x7C;
    constexpr uintptr_t totalHealth            = 0x90;
    constexpr uintptr_t totalKi                = 0x94;
    constexpr uintptr_t health                 = 0x98;
    constexpr uintptr_t ki                     = 0x9C;
    constexpr uintptr_t attackDamage           = 0xA0;
    constexpr uintptr_t energyDamage           = 0xA4;
    constexpr uintptr_t specialDamage          = 0xA8;
    constexpr uintptr_t humanPlayer            = 0xC4;
    constexpr uintptr_t dead                   = 0x181;
    constexpr uintptr_t superArmor             = 0x194;
    constexpr uintptr_t giant                  = 0x1CD;
    constexpr uintptr_t guardAbsorbAll         = 0x1DC;
    constexpr uintptr_t defenseIncreasePercent = 0x1E4;
    constexpr uintptr_t defending              = 0x2AE;
    constexpr uintptr_t dashing                = 0x2B0;
    constexpr uintptr_t invincible             = 0x2B3;
    constexpr uintptr_t originalSpeed          = 0x2D4;

    constexpr uintptr_t playerHealthBarImage   = 0x110;
    constexpr uintptr_t playerKiBarSlider      = 0x11C;
    constexpr uintptr_t enemyHealthBarImage    = 0x120;
    constexpr uintptr_t enemyKiBarSlider       = 0x12C;
}
template<typename T>
inline T Read(void* obj, uintptr_t offset) {
    if (!obj) return T();
    return *reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(obj) + offset);
}

template<typename T>
inline void Write(void* obj, uintptr_t offset, T val) {
    if (!obj) return;
    *reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(obj) + offset) = val;
}

using t_il2cpp_resolve_icall = void* (*)(const char*);
using t_il2cpp_string_new = void* (*)(const char*);

static t_il2cpp_resolve_icall fn_resolve_icall = nullptr;
static t_il2cpp_string_new fn_string_new = nullptr;

std::string ReadIl2CppString(void* strObj) {
    if (!strObj) return "";
    int32_t len = *reinterpret_cast<int32_t*>(reinterpret_cast<uintptr_t>(strObj) + 0x8);
    if (len <= 0 || len > 128) return "";
    const uint16_t* chars = reinterpret_cast<const uint16_t*>(reinterpret_cast<uintptr_t>(strObj) + 0xC);
    std::string out;
    out.reserve(len);
    for (int i = 0; i < len; ++i) {
        if (chars[i] < 0x80) out.push_back(static_cast<char>(chars[i]));
        else out.push_back('?');
    }
    return out;
}

std::string ToLower(const std::string& s) {
    std::string r = s;
    for (auto& c : r) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return r;
}

bool Has(const std::string& haystack, const char* needle) {
    return haystack.find(needle) != std::string::npos;
}

static std::set<std::string> g_LoggedNames;
void RegistrarNombreDetectado(const std::string& rawName, float mult) {
    if (rawName.empty() || g_LoggedNames.count(rawName)) return;
    g_LoggedNames.insert(rawName);
    FILE* f = fopen("/sdcard/Download/pw20_personajes_detectados.txt", "a");
    if (f) {
        fprintf(f, "%s -> x%.2f\n", rawName.c_str(), mult);
        fclose(f);
    }
}

constexpr float RESISTENCIA_GLOBAL = 1.5f;

struct FighterState {
    void* player = nullptr;
    void* gameObject = nullptr;
    bool esJugadorHumano = false;

    std::string nombreOriginal = "Desconocido";
    std::string nombreLower = "";

    float multBase = 3.0f;
    float multActual = 3.0f;

    bool esGoku = false;
    bool esVegeta = false;
    bool esGohan = false;
    bool esPiccolo = false;
    bool esBills = false;
    bool esAngel = false;
    bool esKrilin = false;
    bool esKrilinMusculoso = false;
    bool esRoshi = false;
    bool esRoshiMusculoso = false;
    bool esBrolyZ = false;
    bool esBrolySuper = false;
    bool esMajin = false;
    bool esAndroide = false;
    bool esZombie = false;
    bool esHit = false;
    bool esSuperTrunks = false;
    bool tieneEspadaCortante = false;

    bool doctrinaBase = false;
    bool esUI = false;
    bool esMUI = false;
    bool esMUI_KKx2 = false;
    bool esUltraEgo = false;
    bool frenesiHakai = false;
    bool esGohanBestia = false;
    bool esGohanJovenSSJ2 = false;
    bool bloqueadoBasePorKKx2 = false;

    int esquivesMax = 0;
    int esquivesRestantes = 0;
    float cooldownEsquive = 20.0f;
    float timerEsquive = 0.0f;
    float timerUIActivo = 0.0f;

    float timerMeditacionQuieto = 0.0f;
    bool meditacionActiva = false;
    float timerMeditacionBuff = 0.0f;

    int golpesSeguidos = 0;
    int superAtaquesRecibidos = 0;
    bool endurecimientoActivo = false;
    float timerDefensaUltimaBarra = 0.0f;
    bool voluntadSupervivencia = false;
    bool iraEquipoActiva = false;
    float timerIraEquipo = 0.0f;
    bool iraPermanente = false;

    bool krilinSobrecarga = false;
    float timerKrilinSeguro = 0.0f;
    int multiplicadorDesgasteKrilin = 1;
    bool sobrecargaFinal35s = false;
    float timerSobrecarga35s = 0.0f;

    bool caminoMaestriaActivo = false;
    bool caminoMaestriaPerdido = false;
    float timerVulnerableRoshi = 0.0f;

    float timerEstado = 0.0f;
    std::string etiquetaReloj = "";
    float timerDash = 0.0f;
    float timerSinGolpes = 0.0f;
    float ultimoHP = -1.0f;
    int killsZombie = 0;
};

static std::map<void*, FighterState> g_Fighters;
static std::vector<std::string> g_PendingStatsQueue;
static void* g_LastAttackerPlayer = nullptr;
void ReiniciarFlagsFase(FighterState& st) {
    st.doctrinaBase = false;
    st.esUI = false;
    st.esMUI = false;
    st.esMUI_KKx2 = false;
    st.esUltraEgo = false;
    st.frenesiHakai = false;
    st.esGohanBestia = false;
    st.esGohanJovenSSJ2 = false;
    st.esSuperTrunks = false;
    st.krilinSobrecarga = false;
    st.sobrecargaFinal35s = false;
    st.esRoshiMusculoso = false;
    st.esquivesMax = 0;
    st.esquivesRestantes = 0;
    st.timerEstado = 0.0f;
    st.etiquetaReloj = "";
}

void ConfigurarPersonajePorNombre(FighterState& st, const std::string& rawName) {
    if (rawName.empty()) return;

    st.nombreOriginal = rawName;
    std::string n = ToLower(rawName);
    st.nombreLower = n;

    ReiniciarFlagsFase(st);

    st.esGoku = Has(n, "goku") && !Has(n, "black") && !Has(n, "gogeta") && !Has(n, "vegito") && !Has(n, "vegetto") && !Has(n, "zombie");
    st.esVegeta = Has(n, "vegeta") && !Has(n, "gogeta") && !Has(n, "vegito") && !Has(n, "vegetto") && !Has(n, "zombie");
    st.esGohan = Has(n, "gohan") && !Has(n, "boogohan") && !Has(n, "buuhan");
    st.esPiccolo = Has(n, "piccolo");
    st.esBills = Has(n, "beerus") || Has(n, "bills") || Has(n, "monaka");
    st.esAngel = Has(n, "whis") || Has(n, "daishinkan") || Has(n, "grandpriest") || Has(n, "vados") ||
                 Has(n, "marcarita") || Has(n, "cus") || Has(n, "korn") || Has(n, "merus");
    st.esKrilinMusculoso = (Has(n, "krillin") || Has(n, "krilin")) && (Has(n, "buff") || Has(n, "musc") || Has(n, "full") || Has(n, "max") || Has(n, "hidden") || Has(n, "2"));
    st.esKrilin = (Has(n, "krillin") || Has(n, "krilin")) && !st.esKrilinMusculoso;
    st.esRoshi = Has(n, "roshi") || Has(n, "muten");
    st.esBrolyZ = Has(n, "broly") && !Has(n, "super") && !Has(n, "dbs") && !Has(n, "ssj3") && !Has(n, "ssj4");
    st.esBrolySuper = Has(n, "broly") && (Has(n, "super") || Has(n, "dbs"));
    st.esMajin = Has(n, "buu") || Has(n, "boo") || Has(n, "uub") || Has(n, "majuub");
    st.esZombie = Has(n, "zombie");
    st.esHit = Has(n, "hit");
    st.esAndroide = (Has(n, "android") || Has(n, "c16") || Has(n, "c17") || Has(n, "c18") || Has(n, "c19") || Has(n, "c20") ||
                     Has(n, "16") || Has(n, "17") || Has(n, "18") || Has(n, "19") || Has(n, "gero") || Has(n, "gamma") || Has(n, "super17")) &&
                    !Has(n, "cell") && !Has(n, "21");

    st.tieneEspadaCortante = Has(n, "trunks") || Has(n, "yajirobe") || Has(n, "janemba") || Has(n, "zamasu") ||
                             Has(n, "tapion") || Has(n, "salza") || Has(n, "kogu") || (Has(n, "vegito") && Has(n, "rose"));

    if ((Has(n, "gogeta") && (Has(n, "kk") || Has(n, "kaioken")))) {
        st.multBase = 2100.0f;
        st.timerEstado = 120.0f;
        st.etiquetaReloj = "FUSION KK";
    } else if (Has(n, "gogeta") || Has(n, "vegito") || Has(n, "vegetto")) {
        if (Has(n, "black") || Has(n, "rose")) {
            st.multBase = 1350.0f;
            st.timerEstado = 180.0f;
            st.etiquetaReloj = "FUSION";
        } else if (Has(n, "ssj") && !Has(n, "ssb") && !Has(n, "blue") && !Has(n, "ssj4")) {
            st.multBase = 450.0f;
            st.timerEstado = 240.0f;
            st.etiquetaReloj = "FUSION";
        } else if (Has(n, "base")) {
            st.multBase = 90.0f;
            st.timerEstado = 240.0f;
            st.etiquetaReloj = "FUSION";
        } else {
            st.multBase = 1500.0f;
            st.timerEstado = 180.0f;
            st.etiquetaReloj = "FUSION";
        }
    } else if (Has(n, "omni")) {
        st.multBase = 1500.0f;
    } else if (Has(n, "broly") && Has(n, "limit")) {
        st.multBase = 1150.0f;
    } else if (Has(n, "universal") || Has(n, "multiversal")) {
        st.multBase = 1050.0f;
    } else if (Has(n, "whis") || Has(n, "daishinkan") || Has(n, "grandpriest")) {
        st.multBase = 1000.0f;
        st.esquivesMax = 4; st.esquivesRestantes = 4; st.cooldownEsquive = 21.0f;
    } else if (Has(n, "vados") || Has(n, "marcarita") || Has(n, "cus") || Has(n, "korn")) {
        st.multBase = 900.0f;
        st.esquivesMax = 4; st.esquivesRestantes = 4; st.cooldownEsquive = 21.0f;
    } else if (Has(n, "merus")) {
        st.multBase = 450.0f;
        st.esquivesMax = 4; st.esquivesRestantes = 4; st.cooldownEsquive = 21.0f;
    } else if (st.esBills) {
        st.multBase = 900.0f;
        st.esquivesMax = 3; st.esquivesRestantes = 3; st.cooldownEsquive = 29.0f;
    } else if (Has(n, "champa") || Has(n, "liquiir") || Has(n, "belmod")) {
        st.multBase = 840.0f;
    } else if (Has(n, "toppo") && (Has(n, "god") || Has(n, "hakai") || Has(n, "destructor"))) {
        st.multBase = 240.0f;
    } else if (Has(n, "toppo")) {
        st.multBase = 155.0f;
    } else if (st.esGoku) {
        if ((Has(n, "mui") || Has(n, "mastered")) && (Has(n, "kk") || Has(n, "kaioken"))) {
            st.multBase = 820.0f;
            st.esMUI = true; st.esMUI_KKx2 = true;
            st.esquivesMax = 3; st.esquivesRestantes = 3; st.cooldownEsquive = 20.0f;
            st.timerEstado = 60.0f; st.etiquetaReloj = "LIMITE KKx2";
        } else if (Has(n, "mui") || Has(n, "mastered") || (Has(n, "ui") && !Has(n, "sign") && !Has(n, "omen") && !Has(n, "senal"))) {
            st.multBase = 400.0f;
            st.esMUI = true;
            st.esquivesMax = 3; st.esquivesRestantes = 3; st.cooldownEsquive = 20.0f;
        } else if (Has(n, "ui") || Has(n, "sign") || Has(n, "omen") || Has(n, "senal")) {
            st.multBase = 290.0f;
            st.esUI = true;
            st.esquivesMax = 3; st.esquivesRestantes = 3; st.cooldownEsquive = 20.0f;
        } else if (Has(n, "ssj5")) {
            st.multBase = 880.0f;
        } else if ((Has(n, "ssb") || Has(n, "blue")) && (Has(n, "kk") || Has(n, "kaioken"))) {
            st.multBase = 300.0f;
        } else if (Has(n, "xeno") && Has(n, "ssj4")) {
            st.multBase = 210.0f;
        } else if (Has(n, "ssb") || Has(n, "blue")) {
            st.multBase = 200.0f;
        } else if (Has(n, "daima") && Has(n, "ssj4")) {
            st.multBase = 180.0f;
        } else if (Has(n, "ssj4") && (Has(n, "fp") || Has(n, "full"))) {
            st.multBase = 140.0f;
        } else if (Has(n, "ssj4")) {
            st.multBase = 100.0f;
        } else if (Has(n, "ssg") || Has(n, "god")) {
            st.multBase = 110.0f;
        } else if (Has(n, "ssj3")) {
            st.multBase = 60.0f;
        } else if (Has(n, "ssj2")) {
            st.multBase = 45.0f;
        } else if (Has(n, "ssj")) {
            st.multBase = 15.0f;
        } else if (Has(n, "super") || Has(n, "granola") || Has(n, "sh") || Has(n, "hero")) {
            st.multBase = 6.0f;
            st.doctrinaBase = true;
            st.esquivesMax = 1; st.esquivesRestantes = 1; st.cooldownEsquive = 20.0f;
        } else {
            st.multBase = 3.0f;
        }
    } else if (st.esVegeta) {
        if (Has(n, "ego") || Has(n, "ue")) {
            st.multBase = 380.0f;
            st.esUltraEgo = true;
        } else if (Has(n, "rose") || Has(n, "berserk")) {
            st.multBase = 320.0f;
        } else if (Has(n, "ssbe") || Has(n, "evolution") || Has(n, "royal")) {
            st.multBase = 300.0f;
        } else if (Has(n, "xeno") && Has(n, "ssj4")) {
            st.multBase = 210.0f;
        } else if (Has(n, "ssb") || Has(n, "blue")) {
            st.multBase = 200.0f;
        } else if (Has(n, "daima") && Has(n, "ssj4")) {
            st.multBase = 180.0f;
        } else if (Has(n, "ssj4") && (Has(n, "fp") || Has(n, "full"))) {
            st.multBase = 140.0f;
        } else if (Has(n, "ssj4")) {
            st.multBase = 100.0f;
        } else if (Has(n, "ssg") || Has(n, "god")) {
            st.multBase = 110.0f;
        } else if (Has(n, "ssj3")) {
            st.multBase = 60.0f;
        } else if (Has(n, "majin")) {
            st.multBase = 48.0f;
        } else if (Has(n, "ssj2")) {
            st.multBase = 45.0f;
        } else if (Has(n, "supervegeta") || Has(n, "grade2")) {
            st.multBase = 21.0f;
        } else if (Has(n, "ssj")) {
            st.multBase = 15.0f;
        } else if (Has(n, "super") || Has(n, "granola") || Has(n, "sh") || Has(n, "hero")) {
            st.multBase = 6.0f;
            st.doctrinaBase = true;
        } else {
            st.multBase = 3.0f;
        }
}
    else if (st.esGohan) {
        if (Has(n, "beast") || Has(n, "bestia")) {
            st.multBase = 300.0f;
            st.esGohanBestia = true;
            st.esquivesMax = 1; st.esquivesRestantes = 1; st.cooldownEsquive = 20.0f;
        } else if (Has(n, "ui") || Has(n, "sign")) {
            st.multBase = 290.0f;
            st.esquivesMax = 3; st.esquivesRestantes = 3; st.cooldownEsquive = 20.0f;
        } else if (Has(n, "ultimate") || Has(n, "mystic") || Has(n, "definitivo")) {
            st.multBase = 100.0f;
        } else if ((Has(n, "teen") || Has(n, "youth") || Has(n, "joven") || Has(n, "kid")) && Has(n, "ssj2")) {
            st.multBase = 32.0f;
            st.esGohanJovenSSJ2 = true;
        } else if (Has(n, "ssj2")) {
            st.multBase = 45.0f;
        } else if (Has(n, "ssj")) {
            st.multBase = 15.0f;
        } else if (Has(n, "sh") || Has(n, "super")) {
            st.multBase = 6.0f;
        } else {
            st.multBase = 3.0f;
        }
    } else if (st.esKrilinMusculoso) {
        if (Has(n, "final") || Has(n, "300") || Has(n, "max") || Has(n, "over")) {
            st.multBase = 2250.0f;
            st.sobrecargaFinal35s = true;
            st.timerSobrecarga35s = 35.0f;
            st.timerEstado = 35.0f;
            st.etiquetaReloj = "LIMITE 35s";
        } else if (Has(n, "kk") || Has(n, "kaioken")) {
            st.multBase = 900.0f;
            st.krilinSobrecarga = true;
            st.timerKrilinSeguro = 60.0f;
            st.timerEstado = 60.0f;
            st.etiquetaReloj = "SEGURO";
        } else {
            st.multBase = 9.0f;
        }
    } else if (st.esKrilin) {
        if (Has(n, "final") || Has(n, "300") || Has(n, "over")) {
            st.multBase = 300.0f;
            st.sobrecargaFinal35s = true;
            st.timerSobrecarga35s = 35.0f;
            st.timerEstado = 35.0f;
            st.etiquetaReloj = "LIMITE 35s";
        } else if (Has(n, "kk") || Has(n, "kaioken")) {
            st.multBase = 120.0f;
            st.krilinSobrecarga = true;
            st.timerKrilinSeguro = 60.0f;
            st.timerEstado = 60.0f;
            st.etiquetaReloj = "SEGURO";
        } else {
            st.multBase = 1.2f;
        }
    } else if (st.esRoshi) {
        if (Has(n, "buff") || Has(n, "max") || Has(n, "musc") || Has(n, "full")) {
            st.multBase = 10.0f;
            st.esRoshiMusculoso = true;
            st.esquivesMax = 2; st.esquivesRestantes = 2; st.cooldownEsquive = 30.0f;
        } else {
            st.multBase = 1.0f;
        }
    } else if (st.esPiccolo) {
        if (Has(n, "orange")) st.multBase = 260.0f;
        else if (Has(n, "potential") || Has(n, "yellow") || Has(n, "awakened")) st.multBase = 95.0f;
        else if (Has(n, "kami")) st.multBase = 23.0f;
        else if (Has(n, "nail")) st.multBase = 11.0f;
        else st.multBase = 2.5f;
    } else if (Has(n, "broly")) {
        if (Has(n, "ssj4")) st.multBase = 120.0f;
        else if (Has(n, "ssj3")) st.multBase = 60.0f;
        else if ((Has(n, "super") || Has(n, "dbs")) && (Has(n, "fp") || Has(n, "full"))) {
            st.multBase = 380.0f; st.esBrolySuper = false;
        } else {
            st.multBase = 40.0f;
        }
    } else if (Has(n, "gotenks")) {
        if (Has(n, "ssj3")) { st.multBase = 960.0f; st.timerEstado = 360.0f; st.etiquetaReloj = "FUSION"; }
        else if (Has(n, "ssj")) { st.multBase = 120.0f; st.timerEstado = 720.0f; st.etiquetaReloj = "FUSION"; }
        else { st.multBase = 24.0f; st.timerEstado = 720.0f; st.etiquetaReloj = "FUSION"; }
    } else if (Has(n, "trunks")) {
        if (Has(n, "rage")) st.multBase = 240.0f;
        else if (Has(n, "supertrunks") || Has(n, "ultra") || Has(n, "grade3")) { st.multBase = 70.0f; st.esSuperTrunks = true; }
        else if (Has(n, "ssj2")) st.multBase = 80.0f;
        else if (Has(n, "ssj")) st.multBase = 15.0f;
        else if (Has(n, "super") || Has(n, "future")) st.multBase = 6.0f;
        else st.multBase = 3.0f;
    } else if (Has(n, "pan")) {
        st.multBase = 8.0f;
    } else if (Has(n, "cumber")) {
        if (Has(n, "ssj3")) st.multBase = 990.0f;
        else if (Has(n, "ssj")) st.multBase = 616.0f;
        else st.multBase = 160.0f;
    } else if (Has(n, "black")) {
        if (Has(n, "ssj3")) st.multBase = 580.0f;
        else if (Has(n, "fp") || Has(n, "full")) st.multBase = 330.0f;
        else if (Has(n, "rose")) st.multBase = 80.0f;
        else st.multBase = 6.0f;
    } else if (Has(n, "zamasu")) {
        if (Has(n, "corrupt")) st.multBase = 520.0f;
        else if (Has(n, "fusion") || Has(n, "merged")) st.multBase = 450.0f;
        else st.multBase = 100.0f;
    } else if (Has(n, "frieza") || Has(n, "freezer")) {
        if (Has(n, "black")) st.multBase = 880.0f;
        else if (Has(n, "golden")) st.multBase = 300.0f;
        else if (Has(n, "100")) st.multBase = 13.5f;
        else st.multBase = 10.0f;
    } else if (Has(n, "cooler")) {
        if (Has(n, "golden")) st.multBase = 310.0f;
        else if (Has(n, "metal")) st.multBase = 16.0f;
        else st.multBase = 15.0f;
    } else if (Has(n, "cell")) {
        if (Has(n, "max")) st.multBase = 340.0f;
        else if (Has(n, "super")) st.multBase = 29.0f;
        else if (Has(n, "perfect")) st.multBase = 26.0f;
        else st.multBase = 20.0f;
    } else if (st.esMajin) {
        if (Has(n, "gotenks") || Has(n, "buutenks")) {
            st.multBase = 1010.0f; st.timerEstado = 45.0f; st.etiquetaReloj = "ABSORCION";
        } else if (Has(n, "gohan") || Has(n, "buuhan") || Has(n, "boogohan")) {
            st.multBase = 150.0f;
        } else if (Has(n, "piccolo") || Has(n, "buucolo")) {
            st.multBase = 52.0f;
        } else if (Has(n, "super") || Has(n, "kid")) {
            st.multBase = 52.0f;
        } else {
            st.multBase = 40.0f;
        }
    } else if (Has(n, "jiren")) {
        st.multBase = (Has(n, "full") || Has(n, "fp") || Has(n, "limit")) ? 380.0f : 240.0f;
    } else if (Has(n, "moro")) {
        if (Has(n, "73")) st.multBase = 390.0f;
        else if (Has(n, "young") || Has(n, "joven")) st.multBase = 260.0f;
        else st.multBase = 180.0f;
    } else if (Has(n, "granola") || Has(n, "granolah")) {
        st.multBase = Has(n, "2") ? 370.0f : 310.0f;
    } else if (Has(n, "hit")) {
        st.multBase = 160.0f;
        st.esquivesMax = 1; st.esquivesRestantes = 1; st.cooldownEsquive = 15.0f;
    } else if (Has(n, "kefla")) {
        st.multBase = 108.0f;
    } else if (Has(n, "omega") || Has(n, "kale")) {
        st.multBase = 130.0f;
    } else if (Has(n, "dyspo")) {
        st.multBase = 120.0f;
    } else if (Has(n, "gamma")) {
        st.multBase = 115.0f;
    } else if (Has(n, "super17")) {
        st.multBase = 110.0f;
    } else if (Has(n, "17") && Has(n, "super")) {
        st.multBase = 165.0f;
    } else if (Has(n, "caulifla") || Has(n, "cabba")) {
        st.multBase = 95.0f;
    } else if (Has(n, "janemba") || Has(n, "hatchiyack")) {
        st.multBase = 55.0f;
    } else if (Has(n, "dabura") || Has(n, "pikkon") || Has(n, "paikuhan")) {
        st.multBase = 46.0f;
    } else if (Has(n, "tien") || Has(n, "tenshinhan")) {
        st.multBase = Has(n, "kk") ? 160.0f : 40.0f;
    } else if (st.esZombie) {
        st.multBase = 3.0f;
    } else if (st.esAndroide) {
        st.multBase = 16.0f;
    } else if (Has(n, "yamcha") || Has(n, "chaoz") || Has(n, "yajirobe")) {
        st.multBase = 1.2f;
    } else if (Has(n, "satan") || Has(n, "videl")) {
        st.multBase = 1.0f;
    }

    st.multActual = st.multBase;
    RegistrarNombreDetectado(rawName, st.multBase);
}
void* (*orig_GetStatsByName)(void* instance, void* nameStr, void* method);
void* hook_GetStatsByName(void* instance, void* nameStr, void* method) {
    std::string name = ReadIl2CppString(nameStr);
    if (!name.empty()) {
        g_PendingStatsQueue.push_back(name);
    }
    return orig_GetStatsByName(instance, nameStr, method);
}

void (*orig_PlayerStart)(void* instance, void* method);
void hook_PlayerStart(void* instance, void* method) {
    orig_PlayerStart(instance, method);
    if (!instance) return;

    FighterState& st = g_Fighters[instance];
    st.player = instance;
    st.esJugadorHumano = Read<bool>(instance, Offsets::humanPlayer);

    if (fn_resolve_icall) {
        auto getGO = reinterpret_cast<void*(*)(void*)>(fn_resolve_icall("UnityEngine.Component::get_gameObject"));
        if (getGO) st.gameObject = getGO(instance);
    }

    if (!g_PendingStatsQueue.empty()) {
        std::string nombreAsignado = g_PendingStatsQueue.front();
        g_PendingStatsQueue.erase(g_PendingStatsQueue.begin());
        ConfigurarPersonajePorNombre(st, nombreAsignado);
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

void (*orig_GuardHit)(void* instance, void* attackerGO, void* method);
void hook_GuardHit(void* instance, void* attackerGO, void* method) {
    if (instance && g_Fighters.count(instance)) {
        FighterState& def = g_Fighters[instance];
        float ki = Read<float>(instance, Offsets::ki);
        float maxKi = Read<float>(instance, Offsets::totalKi);

        if (def.esAngel && maxKi > 0.0f && ki >= maxKi * 0.01f) {
            Write<float>(instance, Offsets::ki, ki - maxKi * 0.01f);
            return;
        }
        if (def.doctrinaBase && def.esGoku && maxKi > 0.0f && ki >= maxKi * 0.05f) {
            Write<float>(instance, Offsets::ki, ki - maxKi * 0.05f);
            return;
        }
    }
    orig_GuardHit(instance, attackerGO, method);
}

void (*orig_StartDash)(void* instance, void* method);
void hook_StartDash(void* instance, void* method) {
    orig_StartDash(instance, method);
    if (!instance) return;
    g_Fighters[instance].timerDash = 0.5f;
}

void (*orig_Detransform)(void* instance, bool force, void* method);
void hook_Detransform(void* instance, bool force, void* method) {
    if (instance && g_Fighters.count(instance)) {
        FighterState& st = g_Fighters[instance];
        if (st.sobrecargaFinal35s) return;
        if (st.esMUI_KKx2 && st.timerEstado > 0.0f) {
            st.bloqueadoBasePorKKx2 = true;
            Write<float>(instance, Offsets::ki, 0.0f);
        }
    }
    orig_Detransform(instance, force, method);
}

void (*orig_ReduceKi)(void* instance, float amount, void* method);
void hook_ReduceKi(void* instance, float amount, void* method) {
    if (!instance) return;
    FighterState& st = g_Fighters[instance];
    if (st.esAndroide || st.esZombie || st.sobrecargaFinal35s || st.bloqueadoBasePorKKx2) return;

    float multCosto = 1.0f;
    const std::string& n = st.nombreLower;

    if (Has(n, "base") || Has(n, "mystic") || Has(n, "ultimate") || Has(n, "definitivo")) multCosto = 0.5f;
    else if (Has(n, "ssg") || Has(n, "god")) multCosto = 0.666f;
    else if (Has(n, "ssj3")) multCosto = 1.2f;
    else if (st.esSuperTrunks) multCosto = 1.4f;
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

    if (st.timerEstado > 0.0f) {
        float velReloj = (st.etiquetaReloj == "FUSION KK") ? 2.0f : 1.0f;
        st.timerEstado = std::max(0.0f, st.timerEstado - dt * velReloj);

        if (st.timerEstado == 0.0f) {
            if (st.etiquetaReloj == "ABSORCION") {
                st.multBase = 52.0f;
                st.etiquetaReloj = "";
            } else if (st.etiquetaReloj == "LIMITE KKx2") {
                Write<float>(instance, Offsets::health, 0.0f);
            } else if (st.etiquetaReloj == "LIMITE 35s") {
                Write<float>(instance, Offsets::health, 0.0f);
            } else if (st.etiquetaReloj == "SEGURO") {
                st.etiquetaReloj = "DESGASTE";
            }
        }
    }

    if (st.krilinSobrecarga && st.etiquetaReloj == "DESGASTE" && hp > 1.0f) {
        float drenaje = (maxHp * 0.035f) * st.multiplicadorDesgasteKrilin * dt;
        Write<float>(instance, Offsets::health, std::max(1.0f, hp - drenaje));
    }

    st.timerSinGolpes += dt;
    if (st.esMajin && st.timerSinGolpes >= 3.0f && hp > 0.0f && hp < maxHp && ki > 0.0f) {
        Write<float>(instance, Offsets::health, std::min(maxHp, hp + (maxHp * 0.035f * dt)));
    }

    if (st.esUI || st.esMUI) {
        st.timerUIActivo += dt;
        if (st.timerUIActivo >= 60.0f) {
            if (st.esUI && st.multBase < 300.0f) st.multBase = 300.0f;
            if (st.esMUI && st.multBase < 410.0f) st.multBase = 410.0f;
            st.esquivesMax = 5;
        }
        if (!st.meditacionActiva) {
            st.timerMeditacionQuieto += dt;
            if (st.timerMeditacionQuieto >= 15.0f) {
                st.meditacionActiva = true;
                st.timerMeditacionBuff = 120.0f;
            }
        } else {
            st.timerMeditacionBuff -= dt;
            if (st.timerMeditacionBuff <= 0.0f) {
                st.meditacionActiva = false;
                st.timerMeditacionQuieto = 0.0f;
            }
        }
    }

    if (st.esGohanJovenSSJ2 && st.multBase < 45.0f) {
        st.multBase = std::min(45.0f, st.multBase + 0.25f * dt);
    }
    if (st.esGohanBestia && st.multBase < 460.0f) {
        st.multBase = std::min(460.0f, st.multBase + 1.5f * dt);
    }
    if (st.esGohanBestia && ultimaBarra && Read<bool>(instance, Offsets::defending) && !st.voluntadSupervivencia) {
        st.timerDefensaUltimaBarra += dt;
        if (st.timerDefensaUltimaBarra >= 5.0f) st.voluntadSupervivencia = true;
    }
    if (st.iraEquipoActiva && !st.iraPermanente) {
        st.timerIraEquipo -= dt;
        if (st.timerIraEquipo <= 0.0f) st.iraEquipoActiva = false;
    }

    if (st.esUltraEgo) {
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

    if (st.esRoshi && !st.esRoshiMusculoso && ultimaBarra && !st.caminoMaestriaPerdido) {
        st.caminoMaestriaActivo = true;
        if (st.timerVulnerableRoshi > 0.0f) {
            st.timerVulnerableRoshi = std::max(0.0f, st.timerVulnerableRoshi - dt);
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
        multSituacional *= st.esUltraEgo ? 2.2f : 1.5f;
    }

    float bonoMeditacion = st.meditacionActiva ? 200.0f : 0.0f;
    float multTotal = (st.multBase + bonoMeditacion) * multSituacional;
    if (st.esMUI_KKx2) multTotal *= 2.0f;
    st.multActual = multTotal;

    float origSpd = Read<float>(instance, Offsets::originalSpeed);
    if (origSpd > 0.0f) {
        float bonusVel = std::min(0.25f, std::floor(st.multActual / 100.0f) * 0.05f);
        if (st.esBills) bonusVel = 0.35f;
        if (st.sobrecargaFinal35s) bonusVel = 1.00f;
        if (st.esSuperTrunks) bonusVel = -0.20f;
        if (st.esPiccolo && Read<bool>(instance, Offsets::giant)) bonusVel = -0.10f;
        Write<float>(instance, Offsets::speed, origSpd * (1.0f + bonusVel));
    }

    float poderRival = 1.0f;
    for (const auto& pair : g_Fighters) {
        if (pair.first != instance && !Read<bool>(pair.first, Offsets::dead)) {
            poderRival = std::max(poderRival, pair.second.multActual);
        }
    }
    if (st.esBills) {
        st.multBase = std::min(900.0f, std::max(st.multBase, poderRival + 100.0f));
    }

    bool sa = false;
    if (st.esZombie) sa = true;
    else if (st.frenesiHakai || ultimaBarra) sa = false;
    else sa = (st.multActual > poderRival * 2.0f);

    Write<bool>(instance, Offsets::superArmor, sa);
    Write<bool>(instance, Offsets::guardAbsorbAll, sa);
}
void (*orig_ModifyHealth)(void* instance, float amount, void* method);
void hook_ModifyHealth(void* instance, float amount, void* method) {
    if (!instance) return;
    FighterState& def = g_Fighters[instance];

    if (amount < 0.0f) {
        def.timerSinGolpes = 0.0f;

        if (def.caminoMaestriaActivo && def.timerVulnerableRoshi <= 0.0f) {
            return;
        }

        if (def.esquivesRestantes > 0) {
            def.esquivesRestantes--;
            return;
        }

        float poderAtacante = def.multActual;
        bool atacanteCortante = false;
        if (g_LastAttackerPlayer && g_Fighters.count(g_LastAttackerPlayer)) {
            FighterState& atk = g_Fighters[g_LastAttackerPlayer];
            poderAtacante = atk.multActual;
            atacanteCortante = atk.tieneEspadaCortante;
            atk.timerMeditacionQuieto = 0.0f;
            if (atk.caminoMaestriaActivo) atk.timerVulnerableRoshi = 7.0f;
            if (atk.esZombie) {
                float curHp = Read<float>(g_LastAttackerPlayer, Offsets::health);
                float maxHp = Read<float>(g_LastAttackerPlayer, Offsets::totalHealth);
                Write<float>(g_LastAttackerPlayer, Offsets::health, std::min(maxHp, curHp + (-amount) * 0.15f));
            }
        }

        if (atacanteCortante) {
            Write<bool>(instance, Offsets::superArmor, false);
            Write<bool>(instance, Offsets::guardAbsorbAll, false);
        }

        if (def.sobrecargaFinal35s) {
            if (def.esKrilin && poderAtacante >= 900.0f) {
                orig_ModifyHealth(instance, -999999.0f, method);
                return;
            }
            if (def.esKrilinMusculoso && poderAtacante > 1000.0f && !Read<bool>(instance, Offsets::defending)) {
                orig_ModifyHealth(instance, -999999.0f, method);
                return;
            }
        }

        float defensaEfectiva = def.esZombie ? 190.0f : std::max(1.0f, def.multActual);
        if (def.timerDash > 0.0f) {
            defensaEfectiva *= def.esUltraEgo ? 2.2f : 1.5f;
        }
        if (def.esRoshiMusculoso) defensaEfectiva *= 2.0f;

        float danoBruto = -amount;
        float ratioReal = poderAtacante / defensaEfectiva;
        float danoNeto = (danoBruto * ratioReal) / RESISTENCIA_GLOBAL;

        if (danoNeto < 0.05f) danoNeto = 0.05f;

        if (def.esUltraEgo) {
            if (def.frenesiHakai) def.multBase += danoNeto;
            else if (def.multBase < 600.0f) def.multBase = std::min(600.0f, def.multBase + danoNeto * 0.20f);
        }

        if (def.esBrolyZ) def.multBase += danoNeto * 0.07f;
        if (def.esBrolySuper) def.multBase += danoNeto * 0.12f;

        if (def.esGohan) {
            def.golpesSeguidos++;
            if (danoBruto >= 12.0f) def.superAtaquesRecibidos++;
            if (def.golpesSeguidos > 8 || def.superAtaquesRecibidos >= 2) {
                def.endurecimientoActivo = true;
            }
        }

        float hp = Read<float>(instance, Offsets::health);
        float maxHp = Read<float>(instance, Offsets::totalHealth);
        bool ultimaBarra = (maxHp > 0.0f && hp <= maxHp * 0.33f);
        if (ultimaBarra && danoBruto >= 15.0f && !def.sobrecargaFinal35s && !def.esZombie) {
            auto fnDetransform = reinterpret_cast<void(*)(void*, bool, void*)>(g_Il2CppBase + RVA::Player_Detransform);
            if (fnDetransform) fnDetransform(instance, true, nullptr);
        }

        orig_ModifyHealth(instance, -danoNeto, method);
        return;
    }

    orig_ModifyHealth(instance, amount, method);
}

void (*orig_CharacterDied)(void* instance, void* deadGO, void* method);
void hook_CharacterDied(void* instance, void* deadGO, void* method) {
    if (deadGO) {
        std::string deadName = "";
        bool deadIsHuman = false;
        float deadPower = 1.0f;

        for (auto& pair : g_Fighters) {
            if (pair.second.gameObject == deadGO) {
                deadName = pair.second.nombreLower;
                deadIsHuman = pair.second.esJugadorHumano;
                deadPower = pair.second.multActual;
                break;
            }
        }

        if (g_LastAttackerPlayer && g_Fighters.count(g_LastAttackerPlayer)) {
            FighterState& killer = g_Fighters[g_LastAttackerPlayer];
            if (killer.esZombie) {
                killer.killsZombie++;
                killer.multBase += deadPower * 0.50f;
            }
        }

        for (auto& pair : g_Fighters) {
            FighterState& ally = pair.second;
            if (ally.esGohan && ally.gameObject != deadGO && ally.esJugadorHumano == deadIsHuman) {
                bool serQuerido = Has(deadName, "piccolo") || Has(deadName, "goku") || Has(deadName, "chichi") ||
                                  Has(deadName, "milk") || Has(deadName, "goten") || Has(deadName, "videl") ||
                                  Has(deadName, "vegeta") || Has(deadName, "trunks") || Has(deadName, "gotenks");
                if (serQuerido) {
                    ally.iraPermanente = true;
                } else {
                    ally.iraEquipoActiva = true;
                    ally.timerIraEquipo = 60.0f;
                }
            }
        }
    }
    orig_CharacterDied(instance, deadGO, method);
}

void (*orig_TransformCharacter)(void* instance, void* characterGO, void* transformNameStr, bool force, void* method);
void hook_TransformCharacter(void* instance, void* characterGO, void* transformNameStr, bool force, void* method) {
    orig_TransformCharacter(instance, characterGO, transformNameStr, force, method);
    std::string formName = ReadIl2CppString(transformNameStr);
    if (formName.empty()) return;

    for (auto& pair : g_Fighters) {
        if (pair.second.gameObject == characterGO) {
            FighterState& st = pair.second;
            if (st.bloqueadoBasePorKKx2) return;

            bool yaEraKrilinKK = st.krilinSobrecarga;
            int multDesgastePrevio = st.multiplicadorDesgasteKrilin;

            ConfigurarPersonajePorNombre(st, formName);

            if (Has(st.nombreLower, "ssg") || Has(st.nombreLower, "god")) {
                float hp = Read<float>(pair.first, Offsets::health);
                float maxHp = Read<float>(pair.first, Offsets::totalHealth);
                if (maxHp > 0.0f) Write<float>(pair.first, Offsets::health, std::min(maxHp, hp + maxHp * 0.15f));
            }
            if (st.krilinSobrecarga && yaEraKrilinKK) {
                st.multiplicadorDesgasteKrilin = multDesgastePrevio * 2;
            }
            break;
        }
    }
}
void (*orig_SetStats)(void* instance, void* method);
void hook_SetStats(void* instance, void* method) {
    orig_SetStats(instance, method);
}

struct UnityRect {
    float x, y, width, height;
};

using t_GUI_Label = void (*)(UnityRect, void*, void*);
using t_Screen_GetWidth = int (*)();
using t_Screen_GetHeight = int (*)();

static t_GUI_Label fn_GUI_Label = nullptr;
static t_Screen_GetWidth fn_Screen_Width = nullptr;
static t_Screen_GetHeight fn_Screen_Height = nullptr;
static bool g_GuiResolved = false;

void ResolveUnityGUI() {
    if (g_GuiResolved || !fn_resolve_icall) return;
    g_GuiResolved = true;
    fn_Screen_Width = reinterpret_cast<t_Screen_GetWidth>(fn_resolve_icall("UnityEngine.Screen::get_width"));
    fn_Screen_Height = reinterpret_cast<t_Screen_GetHeight>(fn_resolve_icall("UnityEngine.Screen::get_height"));
    fn_GUI_Label = reinterpret_cast<t_GUI_Label>(fn_resolve_icall("UnityEngine.GUI::DoLabel"));
}

std::string FormatearTiempoMMSS(float segundos) {
    int total = std::max(0, static_cast<int>(std::ceil(segundos)));
    int min = total / 60;
    int sec = total % 60;
    char buf[16];
    snprintf(buf, sizeof(buf), "%02d:%02d", min, sec);
    return std::string(buf);
}

void (*orig_BattleOnGUI)(void* instance, void* method);
void hook_BattleOnGUI(void* instance, void* method) {
    orig_BattleOnGUI(instance, method);
    ResolveUnityGUI();
    if (!fn_GUI_Label || !fn_string_new) return;

    int scrW = fn_Screen_Width ? fn_Screen_Width() : 1280;
    int scrH = fn_Screen_Height ? fn_Screen_Height() : 720;

    for (const auto& pair : g_Fighters) {
        void* p = pair.first;
        const FighterState& st = pair.second;
        if (!p || Read<bool>(p, Offsets::dead)) continue;

        float hp = Read<float>(p, Offsets::health);
        float maxHp = Read<float>(p, Offsets::totalHealth);
        bool ultimaBarra = (maxHp > 0.0f && hp <= maxHp * 0.33f);
        bool sa = Read<bool>(p, Offsets::superArmor);

        float posX = st.esJugadorHumano ? (scrW * 0.03f) : (scrW * 0.72f);
        float posY = scrH * 0.16f;

        char bufPoder[64];
        if (st.multActual >= 100.0f) {
            snprintf(bufPoder, sizeof(bufPoder), "PODER: x%.0f%s%s",
                     st.multActual, sa ? " [SA]" : "", ultimaBarra ? " [!]" : "");
        } else {
            snprintf(bufPoder, sizeof(bufPoder), "PODER: x%.1f%s%s",
                     st.multActual, sa ? " [SA]" : "", ultimaBarra ? " [!]" : "");
        }

        void* strPoder = fn_string_new(bufPoder);
        if (strPoder) {
            fn_GUI_Label({posX, posY, 340.0f, 32.0f}, strPoder, nullptr);
        }

        float tiempoMostrar = 0.0f;
        std::string etiqueta = "";
        if (st.timerEstado > 0.0f) {
            tiempoMostrar = st.timerEstado;
            etiqueta = st.etiquetaReloj;
        } else if (st.meditacionActiva && st.timerMeditacionBuff > 0.0f) {
            tiempoMostrar = st.timerMeditacionBuff;
            etiqueta = "MEDITACION";
        } else if (st.iraEquipoActiva && !st.iraPermanente && st.timerIraEquipo > 0.0f) {
            tiempoMostrar = st.timerIraEquipo;
            etiqueta = "IRA";
        } else if (st.caminoMaestriaActivo && st.timerVulnerableRoshi > 0.0f) {
            tiempoMostrar = st.timerVulnerableRoshi;
            etiqueta = "VULNERABLE";
        }

        if (tiempoMostrar > 0.0f) {
            std::string mmss = FormatearTiempoMMSS(tiempoMostrar);
            char bufReloj[64];
            snprintf(bufReloj, sizeof(bufReloj), "%s: %s%s",
                     etiqueta.c_str(), mmss.c_str(), (tiempoMostrar < 15.0f) ? " (!)" : "");
            void* strReloj = fn_string_new(bufReloj);
            if (strReloj) {
                fn_GUI_Label({posX, posY + 22.0f, 340.0f, 32.0f}, strReloj, nullptr);
            }
        }
    }
}

void* MainThread(void*) {
    while (g_Il2CppBase == 0) {
        FILE* fp = fopen("/proc/self/maps", "r");
        if (fp) {
            char line[512];
            while (fgets(line, sizeof(line), fp)) {
                if (strstr(line, "libil2cpp.so")) {
                    g_Il2CppBase = strtoul(line, nullptr, 16);
                    break;
                }
            }
            fclose(fp);
        }
        usleep(100000);
    }

    sleep(2);

    void* handle = dlopen("libil2cpp.so", RTLD_NOLOAD);
    if (handle) {
        fn_resolve_icall = reinterpret_cast<t_il2cpp_resolve_icall>(dlsym(handle, "il2cpp_resolve_icall"));
        fn_string_new = reinterpret_cast<t_il2cpp_string_new>(dlsym(handle, "il2cpp_string_new"));
    }

    InlineHookARM32((void*)(g_Il2CppBase + RVA::Stats_GetByName), (void*)hook_GetStatsByName, (void**)&orig_GetStatsByName);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Player_Start), (void*)hook_PlayerStart, (void**)&orig_PlayerStart);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Player_Update), (void*)hook_Update, (void**)&orig_Update);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Player_PlayerHit), (void*)hook_PlayerHit, (void**)&orig_PlayerHit);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Player_GuardHit), (void*)hook_GuardHit, (void**)&orig_GuardHit);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Player_ModifyHealth), (void*)hook_ModifyHealth, (void**)&orig_ModifyHealth);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Player_ReduceKi), (void*)hook_ReduceKi, (void**)&orig_ReduceKi);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Player_StartDash), (void*)hook_StartDash, (void**)&orig_StartDash);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Player_Detransform), (void*)hook_Detransform, (void**)&orig_Detransform);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Battle_CharacterDied), (void*)hook_CharacterDied, (void**)&orig_CharacterDied);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Battle_TransformCharacter), (void*)hook_TransformCharacter, (void**)&orig_TransformCharacter);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Battle_SetStats), (void*)hook_SetStats, (void**)&orig_SetStats);
    InlineHookARM32((void*)(g_Il2CppBase + RVA::Battle_OnGUI), (void*)hook_BattleOnGUI, (void**)&orig_BattleOnGUI);

    LOGI("PW20 Mod v5 inicializado sobre base 0x%x", g_Il2CppBase);
    return nullptr;
}

extern "C" __attribute__((constructor)) __attribute__((used))
void InitMod() {
    pthread_t t;
    pthread_create(&t, nullptr, MainThread, nullptr);
}
