#pragma once
#include <string>
#include <cstring>

namespace psgi {
inline bool isRomanian(const std::string& lang) {
    return lang == "ro";
}
inline std::string tr(const std::string& lang, const char* key, const char* fallback) {
    if (!isRomanian(lang)) return fallback;
    struct Pair { const char* k; const char* v; };
    static constexpr Pair ro[] = {
        {"Dashboard", "Acasa"},
        {"Installed", "Instalate"},
        {"Available", "Disponibile"},
        {"Server favorites", "Favorite server"},
        {"Settings", "Setari"},
        {"Installed games", "Jocuri instalate"},
        {"Available games", "Jocuri disponibile"},
        {"Updates / DLC", "Updates / DLC"},
        {"Featured & Top Genres", "Recomandate & Top Genuri"},
        {"TOP GENRES", "TOP GENURI"},
        {"FEATURED", "RECOMANDAT"},
        {"Language: English", "Limba: Romana"},
        {"Screenshots", "Capturi ecran"},
        {"Videos", "Videoclipuri"},
        {"Details", "Detalii"},
        {"Tech. details", "Detalii tehnice"},
        {"Filter genre", "Filtreaza gen"},
        {"Loading catalog...", "Se incarca catalogul..."},
        {"No available games loaded yet", "Nu sunt jocuri incarcate inca"},
        {"Open Settings to configure your Playarr server URL.", "Deschide Setari pentru a configura URL-ul serverului Playarr."}
    };
    for (const auto& p : ro) {
        if (std::strcmp(p.k, key) == 0) return p.v;
    }
    return fallback;
}
inline std::string trTaxonomy(const std::string& lang, const std::string& raw) {
    if (!isRomanian(lang)) return raw;
    struct Pair { const char* en; const char* ro; };
    static constexpr Pair ro[] = {
        {"Action", "Actiune"},
        {"Adventure", "Aventura"},
        {"Role-playing (RPG)", "Joc de rol (RPG)"},
        {"Shooter", "Shooter"},
        {"Stealth", "Stealth"},
        {"Open world", "Lume Deschisa"},
        {"Open World", "Lume Deschisa"},
        {"Historical", "Istoric"},
        {"Indie", "Indie"},
        {"Puzzle", "Puzzle"},
        {"Platform", "Platformer"},
        {"Racing", "Curse"},
        {"Sport", "Sport"},
        {"Fighting", "Lupte"},
        {"Horror", "Horror"},
        {"Survival", "Supravietuire"},
        {"Strategy", "Strategie"},
        {"Simulation", "Simulare"},
        {"Single player", "Un Jucator"},
        {"Single Player", "Un Jucator"},
        {"Multiplayer", "Multiplayer"},
        {"Co-operative", "Cooperativ"}
    };
    for (const auto& p : ro) {
        if (raw == p.en) return p.ro;
    }
    return raw;
}
}
