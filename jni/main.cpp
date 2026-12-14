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

#define LOG_TAG "PW20_MOD_V6"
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

struct Vector3 {
    float x, y, z;
};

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

bool Exact(const std::string& a, const char* b) {
    return a == b;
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
    void* transform = nullptr;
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
    float timerAnularEmpuje = 0.0f;
    Vector3 posAncladaSA = {0.0f, 0.0f, 0.0f};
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

    st.esGoku = Has(n, "goku") && !Has(n, "black") && !Has(n, "gogeta") && !Has(n, "vegito") && !Has(n, "zombie");
    st.esVegeta = Has(n, "vegeta") && !Has(n, "gogeta") && !Has(n, "vegito") && !Has(n, "zombie");
    st.esGohan = Has(n, "gohan") && !Has(n, "buusupergohan");
    st.esPiccolo = Has(n, "piccolo") && !Has(n, "buusuperpiccolo");
    st.esBills = Has(n, "bills") || Has(n, "beerus") || Has(n, "monaka");
    st.esAngel = Has(n, "whis") || Has(n, "merus") || Has(n, "daishinkan") || Has(n, "vados") || Has(n, "marcarita") || Has(n, "cus") || Has(n, "korn");
    st.esKrilinMusculoso = Has(n, "krillinbroly");
    st.esKrilin = Has(n, "krillin") && !st.esKrilinMusculoso;
    st.esRoshi = Has(n, "roshi");
    st.esBrolyZ = Has(n, "brolyz");
    st.esBrolySuper = Has(n, "brolysuper");
    st.esMajin = Has(n, "buu") || Has(n, "uub");
    st.esZombie = Has(n, "zombie");
    st.esHit = Exact(n, "hit");
    st.esAndroide = (Has(n, "c18") || Has(n, "c17") || Has(n, "c16") || Has(n, "gamma") || Has(n, "super17"));
    st.tieneEspadaCortante = Has(n, "trunks") || Has(n, "yajirobe") || Has(n, "janemba") || Has(n, "zamasu") ||
                             Has(n, "tapion") || Has(n, "salza") || Has(n, "kogu") || Has(n, "vegitoblack");

    // 1. FUSIONES EXACTAS DEL ROSTER (Gogeta*, Vegito*)
    if (Has(n, "gogeta")) {
        if (Exact(n, "gogeta5") || Exact(n, "gogetasw15") || Exact(n, "gogetagt4") || Exact(n, "gogetasw1gt4")) {
            st.multBase = 1500.0f;
            st.timerEstado = 180.0f;
            st.etiquetaReloj = "FUSION";
        } else if (Exact(n, "gogeta1") || Exact(n, "gogetasw11")) {
            st.multBase = 450.0f;
            st.timerEstado = 240.0f;
            st.etiquetaReloj = "FUSION";
        } else {
            st.multBase = 90.0f;
            st.timerEstado = 240.0f;
            st.etiquetaReloj = "FUSION";
        }
    } else if (Has(n, "vegito")) {
        if (Exact(n, "vegitoblack5")) {
            st.multBase = 1350.0f;
            st.timerEstado = 180.0f;
            st.etiquetaReloj = "FUSION";
        } else if (Exact(n, "vegito5") || Exact(n, "vegitosw15")) {
            st.multBase = 1500.0f;
            st.timerEstado = 180.0f;
            st.etiquetaReloj = "FUSION";
        } else if (Exact(n, "vegito1") || Exact(n, "vegitosw11")) {
            st.multBase = 450.0f;
            st.timerEstado = 240.0f;
            st.etiquetaReloj = "FUSION";
        } else {
            st.multBase = 90.0f;
            st.timerEstado = 240.0f;
            st.etiquetaReloj = "FUSION";
        }
    }
    // 2. DIOSES Y ÁNGELES
    else if (Exact(n, "whis")) {
        st.multBase = 1000.0f;
        st.esquivesMax = 4; st.esquivesRestantes = 4; st.cooldownEsquive = 21.0f;
    } else if (Has(n, "merus")) {
        st.multBase = 450.0f;
        st.esquivesMax = 4; st.esquivesRestantes = 4; st.cooldownEsquive = 21.0f;
    } else if (st.esBills) {
        st.multBase = 900.0f;
        st.esquivesMax = 3; st.esquivesRestantes = 3; st.cooldownEsquive = 29.0f;
    } else if (Exact(n, "toppo1")) {
        st.multBase = 240.0f;
    } else if (Exact(n, "toppo")) {
        st.multBase = 155.0f;
    }
    // 3. GOKU (Omni, Universal, Super/Sw1, UI/MUI, Xeno, Daima, GT, Z)
    else if (st.esGoku) {
        if (Has(n, "omni")) {
            st.multBase = 1500.0f;
        } else if (Has(n, "universal")) {
            st.multBase = 1050.0f;
        } else if (Exact(n, "gokusw17") || Exact(n, "gokusuper5")) {
            st.multBase = 820.0f; // MUI + Kaio-ken x2 (1 min límite mortal)
            st.esMUI = true; st.esMUI_KKx2 = true;
            st.esquivesMax = 3; st.esquivesRestantes = 3; st.cooldownEsquive = 20.0f;
            st.timerEstado = 60.0f; st.etiquetaReloj = "LIMITE KKx2";
        } else if (Exact(n, "gokusw15") || Exact(n, "gokusuper4") || Exact(n, "gokunoshirt7")) {
            st.multBase = 400.0f; // MUI
            st.esMUI = true;
            st.esquivesMax = 3; st.esquivesRestantes = 3; st.cooldownEsquive = 20.0f;
        } else if (Exact(n, "gokusw14") || Exact(n, "gokusuper3") || Exact(n, "gokunoshirt6")) {
            st.multBase = 290.0f; // UI Señal
            st.esUI = true;
            st.esquivesMax = 3; st.esquivesRestantes = 3; st.cooldownEsquive = 20.0f;
        } else if (Exact(n, "gokunoshirt5")) {
            st.multBase = 300.0f; // SSB + Kaio-ken
        } else if (Exact(n, "gokusw13") || Exact(n, "gokusuper2")) {
            st.multBase = 200.0f; // SSB
        } else if (Exact(n, "gokusw12") || Exact(n, "gokusuper1")) {
            st.multBase = 110.0f; // SSG
        } else if (Exact(n, "gokuxeno5")) {
            st.multBase = 210.0f; // Xeno SSJ4
        } else if (Exact(n, "gokuxeno")) {
            st.multBase = 6.0f;
        } else if (Exact(n, "gokudaimaadult4")) {
            st.multBase = 180.0f; // Daima SSJ4
        } else if (Exact(n, "gokugtss4")) {
            st.multBase = 140.0f; // GT SSJ4 FP
        } else if (Exact(n, "gokugt4")) {
            st.multBase = 100.0f; // GT SSJ4
        } else if (Exact(n, "gokugt3")) {
            st.multBase = 60.0f;  // GT SSJ3
        } else if (Exact(n, "gokugt1")) {
            st.multBase = 15.0f;  // GT SSJ1
        } else if (Exact(n, "gokuss2") || Exact(n, "gokudamaged2")) {
            st.multBase = 45.0f;  // SSJ2
        } else if (Exact(n, "gokuss") || Exact(n, "gokudamaged")) {
            st.multBase = 15.0f;  // SSJ1
        } else if (Has(n, "gokusuper") || Has(n, "gokusw1") || Has(n, "gokunoshirt") || Has(n, "gokudamaged6")) {
            st.multBase = 6.0f;   // Base Super / Granola
            st.doctrinaBase = true;
            st.esquivesMax = 1; st.esquivesRestantes = 1; st.cooldownEsquive = 20.0f;
        } else {
            st.multBase = 3.0f;   // Base Z / GT / Kid
        }
    }
    // 4. VEGETA (Ultra Ego, Sw1, UISw, Manga, GT, Xeno, Daima, Z)
    else if (st.esVegeta) {
        if (Exact(n, "vegetauisw6") || Exact(n, "vegetauisw5") || Exact(n, "vegetamanga6") || Exact(n, "vegetamanga7")) {
            st.multBase = 380.0f; // Ultra Ego
            st.esUltraEgo = true;
        } else if (Exact(n, "vegetauisw4") || Exact(n, "vegetasw15") || Exact(n, "vegetanoshirt7") || Exact(n, "vegetadamaged7")) {
            st.multBase = 300.0f; // SSBE
        } else if (Exact(n, "vegetauisw3") || Exact(n, "vegetasw14") || Exact(n, "vegetanoshirt6") || Exact(n, "vegetadamaged6") || Exact(n, "vegetassgb")) {
            st.multBase = 200.0f; // SSB
        } else if (Exact(n, "vegetauisw2") || Exact(n, "vegetasw13")) {
            st.multBase = 110.0f; // SSG
        } else if (Exact(n, "vegetaxeno4")) {
            st.multBase = 210.0f; // Xeno SSJ4
        } else if (Exact(n, "vegetadaima4")) {
            st.multBase = 180.0f; // Daima SSJ4
        } else if (Exact(n, "vegetagtss4")) {
            st.multBase = 140.0f; // GT SSJ4 FP
        } else if (Exact(n, "vegetagt4")) {
            st.multBase = 100.0f; // GT SSJ4
        } else if (Exact(n, "vegetamajinsw13") || Exact(n, "vegetauiswmajin2")) {
            st.multBase = 48.0f;  // Majin Vegeta
        } else if (Exact(n, "vegetass2")) {
            st.multBase = 45.0f;  // SSJ2
        } else if (Exact(n, "vegetass") || Exact(n, "vegetagt1") || Exact(n, "vegetauisw1") || Exact(n, "vegetasw12")) {
            st.multBase = 15.0f;  // SSJ1
        } else if (Has(n, "vegetasw1") || Has(n, "vegetauisw") || Has(n, "vegetamanga") || Has(n, "vegetanoshirt") || Has(n, "vegetaking")) {
            st.multBase = 6.0f;   // Base Super / Granola (Hakai morado x1.00)
            st.doctrinaBase = true;
        } else {
            st.multBase = 3.0f;   // Base Z / GT / Scout
        }
    }
    // 5. GOHAN (GohanHero1..4 Bestia, GohanAdult, GohanTeen2, GohanFuture, GohanKid)
    else if (st.esGohan) {
        if (Exact(n, "gohanhero4") || Exact(n, "gohanhero4alt") || Exact(n, "gohanherosw14")) {
            st.multBase = 300.0f; // Gohan Bestia (escala hasta x460)
            st.esGohanBestia = true;
            st.esquivesMax = 1; st.esquivesRestantes = 1; st.cooldownEsquive = 20.0f;
        } else if (Exact(n, "gohanhero3") || Exact(n, "gohanadult3") || Exact(n, "gohanadult5") || Exact(n, "gohanadultultimate")) {
            st.multBase = 100.0f; // Gohan Definitivo / Místico
        } else if (Exact(n, "gohanteen2")) {
            st.multBase = 32.0f;  // Gohan Joven SSJ2 (escala +0.25/s hasta x45)
            st.esGohanJovenSSJ2 = true;
        } else if (Exact(n, "gohanchildss2")) {
            st.multBase = 45.0f;
        } else if (Exact(n, "gohanhero1") || Exact(n, "gohanteen1") || Exact(n, "gohanfuturess") || Exact(n, "gohanchildss")) {
            st.multBase = 15.0f;  // SSJ1
        } else if (Exact(n, "gohanhero")) {
            st.multBase = 6.0f;   // Gohan Super Hero Base
        } else {
            st.multBase = 3.0f;   // Base Z / Kid / Teen / Adult / Future
        }
    }
    // 6. KRILIN Y KRILIN MUSCULOSO OCULTO (Krillin, KrillinArmor, KrillinBroly)
    else if (st.esKrilinMusculoso) {
        st.multBase = 9.0f; // Krilin Musculoso Base x9 (escala a x900 y x2,250 en Sobrecarga)
    } else if (st.esKrilin) {
        st.multBase = 1.2f; // Krilin Base x1.2
    }
    // 7. MAESTRO ROSHI (Roshi, Roshi1, RoshiClassic)
    else if (st.esRoshi) {
        if (Exact(n, "roshi1")) {
            st.multBase = 10.0f; // Roshi Musculoso
            st.esRoshiMusculoso = true;
            st.esquivesMax = 2; st.esquivesRestantes = 2; st.cooldownEsquive = 30.0f;
        } else {
            st.multBase = 1.0f;  // Roshi Delgado
        }
    }
    // 8. PICCOLO (PiccoloHero, PiccoloHero1, PiccoloHero2, Piccolo, Piccolo1)
    else if (st.esPiccolo) {
        if (Exact(n, "piccolohero2")) st.multBase = 260.0f; // Orange Piccolo
        else if (Exact(n, "piccolohero1")) st.multBase = 95.0f; // Potencial Desbloqueado
        else if (Exact(n, "piccolo1")) st.multBase = 23.0f; // Fusión Kami
        else st.multBase = 2.5f; // Namekiano Base
    }
    // 9. BROLY (BrolyZ, BrolyZ2, BrolySuper, BrolySuper1, BrolySuper2, BrolyXeno4, BrolyGod)
    else if (Has(n, "broly")) {
        if (Exact(n, "brolygod")) st.multBase = 1150.0f;
        else if (Exact(n, "brolyxeno4")) st.multBase = 120.0f;
        else if (Exact(n, "brolysuper2") || Exact(n, "brolysuperalt2")) {
            st.multBase = 380.0f; st.esBrolySuper = false; // Broly Super SSJ FP fijo
        } else {
            st.multBase = 40.0f; // Broly Z / Broly Super inicio dinámico
        }
}
    // 10. TRUNKS / GOTENKS / GOTEN / PAN
    else if (Has(n, "gotenks")) {
        if (Exact(n, "gotenks3")) { st.multBase = 960.0f; st.timerEstado = 360.0f; st.etiquetaReloj = "FUSION"; }
        else if (Exact(n, "gotenks1")) { st.multBase = 120.0f; st.timerEstado = 720.0f; st.etiquetaReloj = "FUSION"; }
        else { st.multBase = 24.0f; st.timerEstado = 720.0f; st.etiquetaReloj = "FUSION"; }
    } else if (Has(n, "goten")) {
        st.multBase = Exact(n, "gotenchild1") ? 15.0f : 3.0f;
    } else if (Has(n, "trunks")) {
        if (Exact(n, "trunkssuper3")) st.multBase = 240.0f; // SSJ Rage
        else if (Exact(n, "trunksarmor1")) { st.multBase = 70.0f; st.esSuperTrunks = true; } // Super Trunks
        else if (Exact(n, "trunkssuper1")) st.multBase = 15.0f;
        else if (Exact(n, "trunkssuper")) st.multBase = 6.0f;
        else if (Exact(n, "trunksss") || Exact(n, "trunkschild1")) st.multBase = 15.0f;
        else st.multBase = 3.0f;
    } else if (Has(n, "pan")) {
        st.multBase = 8.0f;
    }
    // 11. GOKU BLACK / ZAMASU / ZAIKO
    else if (Has(n, "gokublack")) {
        if (Exact(n, "gokublack5") || Exact(n, "gokublackxeno3")) st.multBase = 580.0f;
        else if (Exact(n, "gokublack1") || Exact(n, "gokublackxeno1")) st.multBase = 80.0f;
        else st.multBase = 6.0f;
    } else if (Has(n, "zamasu")) {
        if (Exact(n, "zamasufusion1")) st.multBase = 520.0f;
        else if (Exact(n, "zamasufusion")) st.multBase = 450.0f;
        else st.multBase = 100.0f;
    } else if (Has(n, "zaiko")) {
        st.multBase = 780.0f;
    }
    // 12. FREEZER / COOLER / CELL / MAJIN BUU
    else if (Has(n, "frieza")) {
        if (Exact(n, "friezablack")) st.multBase = 880.0f;
        else if (Exact(n, "friezagolden") || Exact(n, "frieza6") || Exact(n, "friezanew6")) st.multBase = 300.0f;
        else if (Exact(n, "frieza5") || Exact(n, "friezanew5")) st.multBase = 13.5f;
        else st.multBase = 10.0f;
    } else if (Has(n, "cooler")) {
        if (Exact(n, "coolersw12")) st.multBase = 310.0f; // Golden Cooler
        else if (Exact(n, "coolermetal") || Exact(n, "coolercore")) st.multBase = 16.0f;
        else st.multBase = 15.0f;
    } else if (Has(n, "cell")) {
        if (Exact(n, "cellmax")) st.multBase = 340.0f;
        else if (Exact(n, "cell4")) st.multBase = 29.0f; // Super Perfecto
        else if (Exact(n, "cell3") || Exact(n, "cell3extra")) st.multBase = 26.0f; // Perfecto
        else st.multBase = 20.0f;
    } else if (st.esMajin) {
        if (Exact(n, "buusupergotenks")) {
            st.multBase = 1010.0f; st.timerEstado = 45.0f; st.etiquetaReloj = "ABSORCION";
        } else if (Exact(n, "buusupergohan")) {
            st.multBase = 150.0f;
        } else if (Exact(n, "buusuperpiccolo") || Exact(n, "buusuper") || Exact(n, "buukid") || Exact(n, "buuevil")) {
            st.multBase = 52.0f;
        } else {
            st.multBase = 40.0f;
        }
    }
    // 13. JIREN / MORO / GRANOLA / UNIVERSO 6 / GAMMA / HEARTS / BABY / OTROS
    else if (Has(n, "jiren")) {
        st.multBase = Exact(n, "jiren1") ? 380.0f : 240.0f;
    } else if (Has(n, "moro")) {
        if (Exact(n, "moro4")) st.multBase = 390.0f;
        else if (Exact(n, "moro1")) st.multBase = 260.0f;
        else st.multBase = 180.0f;
    } else if (Has(n, "granola")) {
        st.multBase = Exact(n, "granola1") ? 370.0f : 310.0f;
    } else if (Exact(n, "hearts4")) {
        st.multBase = 680.0f;
    } else if (Exact(n, "kefla4")) {
        st.multBase = 108.0f;
    } else if (Has(n, "kale")) {
        st.multBase = (Exact(n, "kale1") || Exact(n, "kalenew3")) ? 130.0f : 6.0f;
    } else if (Has(n, "caulifla") || Has(n, "cabba")) {
        st.multBase = (Has(n, "2") || Has(n, "1")) ? 95.0f : 6.0f;
    } else if (Exact(n, "dyspo")) {
        st.multBase = 120.0f;
    } else if (Has(n, "gamma")) {
        st.multBase = 115.0f;
    } else if (Has(n, "janemba")) {
        st.multBase = 55.0f;
    } else if (Has(n, "babyvegeta")) {
        if (Exact(n, "babyvegeta4")) st.multBase = 60.0f;
        else if (Exact(n, "babyvegeta2")) st.multBase = 45.0f;
        else st.multBase = 15.0f;
    } else if (Has(n, "tien")) {
        st.multBase = Exact(n, "tiencell") ? 40.0f : 1.2f;
    } else if (Has(n, "bardock")) {
        if (Exact(n, "bardockxeno3")) st.multBase = 60.0f;
        else if (Exact(n, "bardock1") || Exact(n, "bardocksuper1")) st.multBase = 15.0f;
        else if (Exact(n, "bardocksuper")) st.multBase = 6.0f;
        else st.multBase = 3.0f;
    } else if (st.esZombie) {
        st.multBase = 3.0f;
    } else if (st.esAndroide) {
        st.multBase = 16.0f;
    } else if (Has(n, "yamcha") || Has(n, "nail") || Has(n, "ginyu") || Has(n, "zarbon") || Has(n, "dodoria")) {
        st.multBase = 3.5f;
    } else if (Has(n, "raditz") || Has(n, "nappa")) {
        st.multBase = 2.5f;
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
        auto getTr = reinterpret_cast<void*(*)(void*)>(fn_resolve_icall("UnityEngine.Component::get_transform"));
        if (getGO) st.gameObject = getGO(instance);
        if (getTr) st.transform = getTr(instance);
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
    bool atacanteCortante = false;
    float poderAtacante = 1.0f;

    if (attackerGO) {
        for (auto& pair : g_Fighters) {
            if (pair.second.gameObject == attackerGO) {
                g_LastAttackerPlayer = pair.first;
                atacanteCortante = pair.second.tieneEspadaCortante;
                poderAtacante = pair.second.multActual;
                break;
            }
        }
    }

    // Bloquear retroceso físico si el defensor tiene Super Armor (> x2) y el ataque no es cortante
    if (instance && g_Fighters.count(instance)) {
        FighterState& def = g_Fighters[instance];
        bool sa = Read<bool>(instance, Offsets::superArmor);
        if (sa && !atacanteCortante && def.multActual > poderAtacante * 2.0f && def.transform && fn_resolve_icall) {
            auto getPos = reinterpret_cast<void(*)(void*, Vector3*)>(fn_resolve_icall("UnityEngine.Transform::get_position_Injected"));
            if (getPos) {
                getPos(def.transform, &def.posAncladaSA);
                def.timerAnularEmpuje = 0.22f; // Congela el empuje durante 13 frames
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

    if (Has(n, "base") || Has(n, "ultimate") || Exact(n, "gohanhero3") || Exact(n, "gohanadult3") || Exact(n, "gohanadult5")) multCosto = 0.5f;
    else if (Exact(n, "gokusw12") || Exact(n, "gokusuper1") || Exact(n, "vegetasw13") || Exact(n, "vegetauisw2")) multCosto = 0.666f;
    else if (Exact(n, "gokugt3") || Exact(n, "gotenks3") || Exact(n, "gokublack5") || Exact(n, "gokublackxeno3") || Exact(n, "bardockxeno3")) multCosto = 1.2f;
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

    // Anular retroceso físico mientras dure el impacto con Super Armor activa
    if (st.timerAnularEmpuje > 0.0f) {
        st.timerAnularEmpuje -= dt;
        if (st.transform && fn_resolve_icall) {
            auto setPos = reinterpret_cast<void(*)(void*, Vector3*)>(fn_resolve_icall("UnityEngine.Transform::set_position_Injected"));
            if (setPos) setPos(st.transform, &st.posAncladaSA);
        }
    }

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
            } else if (st.etiquetaReloj == "LIMITE KKx2" || st.etiquetaReloj == "LIMITE 35s") {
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
            def.timerAnularEmpuje = 0.0f;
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

            if (Exact(st.nombreLower, "gokusw12") || Exact(st.nombreLower, "gokusuper1") ||
                Exact(st.nombreLower, "vegetasw13") || Exact(st.nombreLower, "vegetauisw2")) {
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

struct UnityColor {
    float r, g, b, a;
};

using t_GUI_DoLabel = void (*)(UnityRect, void*, void*);
using t_GUI_SetColor = void (*)(UnityColor*);
using t_GUIContent_Temp = void* (*)(void*);
using t_Screen_GetWidth = int (*)();
using t_Screen_GetHeight = int (*)();

static t_GUI_DoLabel fn_GUI_DoLabel = nullptr;
static t_GUI_SetColor fn_GUI_SetColor = nullptr;
static t_GUIContent_Temp fn_GUIContent_Temp = nullptr;
static t_Screen_GetWidth fn_Screen_Width = nullptr;
static t_Screen_GetHeight fn_Screen_Height = nullptr;
static bool g_GuiResolved = false;

void ResolveUnityGUI() {
    if (g_GuiResolved || !fn_resolve_icall) return;
    g_GuiResolved = true;
    fn_Screen_Width = reinterpret_cast<t_Screen_GetWidth>(fn_resolve_icall("UnityEngine.Screen::get_width"));
    fn_Screen_Height = reinterpret_cast<t_Screen_GetHeight>(fn_resolve_icall("UnityEngine.Screen::get_height"));
    fn_GUI_DoLabel = reinterpret_cast<t_GUI_DoLabel>(fn_resolve_icall("UnityEngine.GUI::DoLabel"));
    fn_GUI_SetColor = reinterpret_cast<t_GUI_SetColor>(fn_resolve_icall("UnityEngine.GUI::set_color_Injected"));
    fn_GUIContent_Temp = reinterpret_cast<t_GUIContent_Temp>(fn_resolve_icall("UnityEngine.GUIContent::Temp"));
}

void DibujarTextoHUD(float x, float y, float w, float h, const char* texto, UnityColor color) {
    if (!fn_GUI_DoLabel || !fn_string_new) return;
    void* il2cppStr = fn_string_new(texto);
    if (!il2cppStr) return;

    void* content = fn_GUIContent_Temp ? fn_GUIContent_Temp(il2cppStr) : il2cppStr;

    UnityColor negro = {0.0f, 0.0f, 0.0f, 0.9f};
    if (fn_GUI_SetColor) fn_GUI_SetColor(&negro);
    fn_GUI_DoLabel({x + 2.0f, y + 2.0f, w, h}, content, nullptr);

    if (fn_GUI_SetColor) fn_GUI_SetColor(&color);
    fn_GUI_DoLabel({x, y, w, h}, content, nullptr);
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
    if (!fn_GUI_DoLabel || !fn_string_new) return;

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

        float posX = st.esJugadorHumano ? (scrW * 0.03f) : (scrW * 0.68f);
        float posY = scrH * 0.17f;

        UnityColor colPoder = {0.85f, 0.97f, 1.0f, 1.0f};
        if (ultimaBarra) colPoder = {1.0f, 0.22f, 0.22f, 1.0f};
        else if (sa) colPoder = {1.0f, 0.80f, 0.15f, 1.0f};

        char bufPoder[64];
        if (st.multActual >= 100.0f) {
            snprintf(bufPoder, sizeof(bufPoder), "PODER: x%.0f%s%s",
                     st.multActual, sa ? " [SA]" : "", ultimaBarra ? " [!]" : "");
        } else {
            snprintf(bufPoder, sizeof(bufPoder), "PODER: x%.1f%s%s",
                     st.multActual, sa ? " [SA]" : "", ultimaBarra ? " [!]" : "");
        }

        DibujarTextoHUD(posX, posY, 360.0f, 32.0f, bufPoder, colPoder);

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
            snprintf(bufReloj, sizeof(bufReloj), "%s: %s", etiqueta.c_str(), mmss.c_str());
            UnityColor colReloj = (tiempoMostrar < 15.0f) ? UnityColor{1.0f, 0.2f, 0.2f, 1.0f} : UnityColor{1.0f, 1.0f, 1.0f, 1.0f};
            DibujarTextoHUD(posX, posY + 22.0f, 360.0f, 32.0f, bufReloj, colReloj);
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

    LOGI("PW20 Mod v6 inicializado sobre base 0x%x", g_Il2CppBase);
    return nullptr;
}

extern "C" __attribute__((constructor)) __attribute__((used))
void InitMod() {
    pthread_t t;
    pthread_create(&t, nullptr, MainThread, nullptr);
}
