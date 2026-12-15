#pragma once

#include <cstdint>
#include <string_view>

namespace aura {

enum class Locale : uint8_t {
    En = 0,
    Es = 1,
    Ja = 2,
    Fr = 3,
    De = 4,
};

enum class UiStr : uint16_t {
    Launch = 0,
    Options,
    Installer,
    System,
    Library,
    Studio,
    Notes,
    Activity,
    OpenReceive,
    CloseReceive,
    HighContrast,
    ReducedMotion,
    Language,
    Back,
    Done,
};

inline Locale LocaleFromCode(std::string_view code) {
    if (code == "es") return Locale::Es;
    if (code == "ja") return Locale::Ja;
    if (code == "fr") return Locale::Fr;
    if (code == "de") return Locale::De;
    return Locale::En;
}

inline const char* LocaleCode(Locale loc) {
    switch (loc) {
        case Locale::Es: return "es";
        case Locale::Ja: return "ja";
        case Locale::Fr: return "fr";
        case Locale::De: return "de";
        case Locale::En:
        default:         return "en";
    }
}

inline const char* LocaleDisplayName(Locale loc) {
    switch (loc) {
        case Locale::Es: return "Espanol";
        case Locale::Ja: return "Nihongo";
        case Locale::Fr: return "Francais";
        case Locale::De: return "Deutsch";
        case Locale::En:
        default:         return "English";
    }
}

inline Locale NextLocale(Locale loc) {
    return static_cast<Locale>((static_cast<uint8_t>(loc) + 1) % 5);
}

inline const char* Tr(Locale loc, UiStr id) {
    const size_t r = static_cast<size_t>(loc);
    const size_t c = static_cast<size_t>(id);
    if (r >= 5 || c >= 15) return "";

    static constexpr const char* kTable[5][15] = {
        // En
        {"Launch", "Options", "Installer", "System", "Library", "Studio", "Notes", "Activity",
         "Open Receive Sheet", "Close Receiver", "High Contrast", "Reduced Motion", "Language", "Back", "Done"},
        // Es
        {"Iniciar", "Opciones", "Instalador", "Sistema", "Biblioteca", "Estudio", "Notas", "Actividad",
         "Abrir Recepcion", "Cerrar Receptor", "Alto Contraste", "Movimiento Reducido", "Idioma", "Atras", "Listo"},
        // Ja
        {"Start", "Options", "Installer", "System", "Library", "Studio", "Notes", "Activity",
         "Receive Open", "Receive Close", "High Contrast", "Reduced Motion", "Gengo (JA)", "Modoru", "Kanryo"},
        // Fr
        {"Lancer", "Options", "Installateur", "Systeme", "Bibliotheque", "Studio", "Notes", "Activite",
         "Ouvrir Reception", "Fermer Recepteur", "Contraste Eleve", "Mouvement Reduit", "Langue", "Retour", "Termine"},
        // De
        {"Starten", "Optionen", "Installer", "System", "Bibliothek", "Studio", "Notizen", "Aktivitat",
         "Empfang Offnen", "Empfanger Schliessen", "Hoher Kontrast", "Reduzierte Bewegung", "Sprache", "Zuruck", "Fertig"},
    };
    return kTable[r][c];
}

}  // namespace aura
