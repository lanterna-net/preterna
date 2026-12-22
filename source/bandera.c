#include "bandera.h"

#include <string.h>

const Country COUNTRIES[] = {
    {"AL", "Albania"},
    {"DE", "Alemania"},
    {"AO", "Angola"},
    {"AR", "Argentina"},
    {"AW", "Aruba"},
    {"AU", "Australia"},
    {"AT", "Austria"},
    {"AZ", "Azerbaiyán"},
    {"BS", "Bahamas"},
    {"BB", "Barbados"},
    {"BE", "Bélgica"},
    {"BZ", "Belice"},
    {"BY", "Bielorrusia"},
    {"BO", "Bolivia"},
    {"BA", "Bosnia y Herzegovina"},
    {"BW", "Botsuana"},
    {"BR", "Brasil"},
    {"BN", "Brunéi"},
    {"BG", "Bulgaria"},
    {"CA", "Canadá"},
    {"QA", "Catar"},
    {"TD", "Chad"},
    {"CZ", "Chequia"},
    {"CL", "Chile"},
    {"CY", "Chipre"},
    {"CO", "Colombia"},
    {"KR", "Corea del Sur"},
    {"HR", "Croacia"},
    {"DK", "Dinamarca"},
    {"EC", "Ecuador"},
    {"EG", "Egipto"},
    {"SV", "El Salvador"},
    {"AE", "Emiratos Árabes Unidos"},
    {"SK", "Eslovaquia"},
    {"SI", "Eslovenia"},
    {"ES", "España"},
    {"US", "Estados Unidos"},
    {"EE", "Estonia"},
    {"SZ", "Esuatini"},
    {"PH", "Filipinas"},
    {"FI", "Finlandia"},
    {"FR", "Francia"},
    {"GH", "Ghana"},
    {"GR", "Grecia"},
    {"GT", "Guatemala"},
    {"HN", "Honduras"},
    {"HU", "Hungría"},
    {"IN", "India"},
    {"ID", "Indonesia"},
    {"IE", "Irlanda"},
    {"IS", "Islandia"},
    {"IL", "Israel"},
    {"IT", "Italia"},
    {"JM", "Jamaica"},
    {"JP", "Japón"},
    {"JO", "Jordania"},
    {"KZ", "Kazajistán"},
    {"KW", "Kuwait"},
    {"LV", "Letonia"},
    {"LB", "Líbano"},
    {"LT", "Lituania"},
    {"LU", "Luxemburgo"},
    {"MK", "Macedonia del Norte"},
    {"MG", "Madagascar"},
    {"MY", "Malasia"},
    {"ML", "Mali"},
    {"MT", "Malta"},
    {"MA", "Marruecos"},
    {"MU", "Mauricio"},
    {"MR", "Mauritania"},
    {"MX", "México"},
    {"MD", "Moldavia"},
    {"MN", "Mongolia"},
    {"MZ", "Mozambique"},
    {"NA", "Namibia"},
    {"NI", "Nicaragua"},
    {"NG", "Nigeria"},
    {"NO", "Noruega"},
    {"NZ", "Nueva Zelanda"},
    {"OM", "Omán"},
    {"NL", "Países Bajos"},
    {"PK", "Pakistán"},
    {"PA", "Panamá"},
    {"PG", "Papúa Nueva Guinea"},
    {"PY", "Paraguay"},
    {"PE", "Perú"},
    {"PL", "Polonia"},
    {"PT", "Portugal"},
    {"GB", "Reino Unido"},
    {"DO", "República Dominicana"},
    {"RW", "Ruanda"},
    {"RO", "Rumanía"},
    {"RU", "Rusia"},
    {"RS", "Serbia"},
    {"SC", "Seychelles"},
    {"SG", "Singapur"},
    {"SE", "Suecia"},
    {"CH", "Suiza"},
    {"SR", "Surinam"},
    {"TH", "Tailandia"},
    {"TZ", "Tanzania"},
    {"TT", "Trinidad y Tobago"},
    {"TN", "Túnez"},
    {"TR", "Turquía"},
    {"UA", "Ucrania"},
    {"UG", "Uganda"},
    {"VE", "Venezuela"},
    {"VN", "Vietnam"},
    {"ZM", "Zambia"},
    {"ZW", "Zimbabue"},
};
const int N_COUNTRIES = sizeof COUNTRIES / sizeof *COUNTRIES;

// Addresses in the game's main, which IPS files count from the NSO header (0x100 bytes earlier).
// The idea of patching these places is alyeri's (github.com/alyeri/mk8d-country-flags, MIT, for
// 3.0.5 and 4.0.0); the 4.0.1 addresses were found in the game by the same instructions.
static const unsigned STORE[] = {0x860860, 0x8608F0}; // the account's letters are kept in x19+0x80
static const unsigned PACKED[] = {0x48333C, 0x83C3D0, 0x868590, 0x8685F0, 0x868884}; // and used

static unsigned char *record(unsigned char *p, unsigned address, const unsigned *code, int n) {
    address += 0x100;
    *p++ = address >> 16;
    *p++ = address >> 8;
    *p++ = address;
    *p++ = 0;
    *p++ = n * 4;
    for (int i = 0; i < n; i++)
        for (int byte = 0; byte < 4; byte++)
            *p++ = code[i] >> (8 * byte);
    return p;
}

void flag_ips(const char *code, unsigned char out[FLAG_IPS_SIZE]) {
    unsigned a = (unsigned char)code[0], z = (unsigned char)code[1];
    const unsigned store[] = {
        0x52800008 | a << 5, 0x39020268, // mov w8, #a;  strb w8, [x19, #128]
        0x52800008 | z << 5, 0x39020668, // mov w8, #z;  strb w8, [x19, #129]
        0x320003E8,          0x39020E68, // mov w8, #1;  strb w8, [x19, #131]: they are valid
        0x1400000E,                      // b to the end, past reading them from the account
    };
    const unsigned packed = 0x52800000 | (a << 8 | z) << 5; // mov w0, #(a << 8 | z)
    unsigned char *p = out;
    memcpy(p, "PATCH", 5);
    p += 5;
    for (size_t i = 0; i < sizeof STORE / sizeof *STORE; i++)
        p = record(p, STORE[i], store, 7);
    for (size_t i = 0; i < sizeof PACKED / sizeof *PACKED; i++)
        p = record(p, PACKED[i], &packed, 1);
    memcpy(p, "EOF", 3);
}

int flag_country(const unsigned char *ips, size_t len) {
    unsigned char same[FLAG_IPS_SIZE];
    for (int i = 0; len == sizeof same && i < N_COUNTRIES; i++) {
        flag_ips(COUNTRIES[i].code, same);
        if (memcmp(ips, same, len) == 0)
            return i;
    }
    return -1;
}
