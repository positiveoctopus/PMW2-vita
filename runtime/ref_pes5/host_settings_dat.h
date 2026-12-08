/* settings.dat de PES5 : déclare les manettes virtuelles (host_pad.h) au jeu. Partagé par
 * la version PC (runtime/pc/host_pes5_settings.c) et la couche portable
 * (runtime/port/host_port_settings.c), qui ne diffèrent que par l'accès aux fichiers.
 *
 * PES5 lit « Documents\KONAMI\Pro Evolution Soccer 5\settings.dat » (728 octets, écrit
 * d'ordinaire par settings.exe) dans 0xDB03D0 (sub_004063E0) :
 *   +0x00 version (2)        +0x02 somme de contrôle (somme 16 bits des octets 4..727)
 *   +0x04 largeur, hauteur…  +0x0C 16 entrées de 0x2C octets :
 *         +0x00 port (joueur 0..7, 0xFF = aucun)   +0x04 GUID d'instance DirectInput
 *         +0x14 24 commandes PS2 -> n° de commande du périphérique (0xFF = aucune)
 *   +0x2CC.. trois valeurs (1, 1, 0x166B).
 * Les 24 commandes PS2 : Select L3 R3 Start, haut droite bas gauche, L2 R2 L1 R1,
 * triangle rond croix carré, stick gauche haut/bas/gauche/droite, stick droit idem.
 * Un périphérique n'est utilisé que s'il a un port (sub_00408060, ports 0 à 7) : sans ce
 * fichier, seul le clavier joue et la manette est ignorée. */
#ifndef HOST_SETTINGS_DAT_H
#define HOST_SETTINGS_DAT_H

#include "host.h"
#include "host_pad.h"

#define SETTINGS_SIZE 0x2D8
#define SETTINGS_ENTRIES 0x0C
#define SETTINGS_ENTRY_SIZE 0x2C
#define SETTINGS_NENTRIES 16

static const uint8_t SETTINGS_GUID_KEYBOARD[16] = {0x61,0x2B,0x1D,0x6F,0xA0,0xD5,0xCF,0x11,0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00};
/* Clavier par défaut du jeu (0x00B0E1BC) : F1 - - Espace, flèches, Z C Q E W D X A. */
static const uint8_t SETTINGS_KEYBOARD_MAP[24] = {0x3B,0xFF,0xFF,0x39,0xC8,0xCD,0xD0,0xCB,0x2C,0x2E,0x10,0x12,0x11,0x20,0x2D,0x1E,
                                                  0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
/* Manette virtuelle, numérotation du jeu (sub_00408970) : 0/1 axe Y -/+, 2/3 axe X -/+,
 * 4..13 boutons A B X Y LB RB Back Start LS RS, 14/15 axe Z -/+ (gâchette droite/gauche),
 * 16/17 Rx -/+, 18/19 Ry -/+, 20..23 croix haut droite bas gauche. */
static const uint8_t SETTINGS_PAD_MAP[24] = {
    0x0A, 0x0C, 0x0D, 0x0B,       /* Select = Back, L3 = LS, R3 = RS, Start = Start */
    0x14, 0x15, 0x16, 0x17,       /* croix */
    0x0F, 0x0E, 0x08, 0x09,       /* L2 = LT, R2 = RT, L1 = LB, R1 = RB */
    0x07, 0x05, 0x04, 0x06,       /* triangle = Y, rond = B, croix = A, carré = X */
    0x00, 0x01, 0x02, 0x03,       /* stick gauche */
    0x12, 0x13, 0x10, 0x11,       /* stick droit */
};

static uint16_t settings_checksum(const uint8_t *d) {
    uint16_t s = 0;
    for (int i = 4; i < SETTINGS_SIZE; i++) s = (uint16_t)(s + d[i]);
    return s;
}

static int settings_valid(const uint8_t *d) {
    return d[0] == 2 && d[1] == 0 && (d[2] | d[3] << 8) == settings_checksum(d);
}

/* Réglages par défaut, comme sub_00405BE0. */
static void settings_defaults(uint8_t *d) {
    memset(d, 0, SETTINGS_SIZE);
    d[0] = 2;
    d[4] = 0x20; d[5] = 0x03;     /* 800 */
    d[6] = 0x58; d[7] = 0x02;     /* 600 */
    d[8] = 1; d[9] = 8; d[10] = 1;
    for (int e = 0; e < SETTINGS_NENTRIES; e++) {
        uint8_t *en = d + SETTINGS_ENTRIES + e * SETTINGS_ENTRY_SIZE;
        en[0] = 0xFF;
        memset(en + 0x14, 0xFF, 24);
    }
    uint8_t *kb = d + SETTINGS_ENTRIES;
    kb[0] = 0;
    memcpy(kb + 4, SETTINGS_GUID_KEYBOARD, 16);
    memcpy(kb + 0x14, SETTINGS_KEYBOARD_MAP, 24);
    d[0x2CC] = 1; d[0x2D0] = 1; d[0x2D4] = 0x6B; d[0x2D5] = 0x16;
}

static uint8_t *settings_find(uint8_t *d, const uint8_t *guid) {
    for (int e = 0; e < SETTINGS_NENTRIES; e++)
        if (memcmp(d + SETTINGS_ENTRIES + e * SETTINGS_ENTRY_SIZE + 4, guid, 16) == 0)
            return d + SETTINGS_ENTRIES + e * SETTINGS_ENTRY_SIZE;
    return NULL;
}

/* Une entrée par manette virtuelle, et les ports : manettes branchées d'abord (joueur 1 =
 * première manette), puis le clavier, puis les manettes absentes (elles prendront leur
 * port si on les branche). Aucun autre périphérique ne garde de port. Met à jour la somme
 * de contrôle. Renvoie le nombre de manettes branchées ; *kb_port : port du clavier ou -1. */
static int settings_assign_ports(uint8_t *d, int *kb_port) {
    static const uint8_t zero[16];
    uint8_t *kb = settings_find(d, SETTINGS_GUID_KEYBOARD);
    if (!kb && (kb = settings_find(d, zero)) != NULL) {
        memcpy(kb + 4, SETTINGS_GUID_KEYBOARD, 16);
        memcpy(kb + 0x14, SETTINGS_KEYBOARD_MAP, 24);
    }
    int connected[HOST_PAD_MAX], nconn = 0;
    for (int i = 0; i < HOST_PAD_MAX; i++) if ((connected[i] = host_pad_connected(i)) != 0) nconn++;
    for (int k = 0; k < SETTINGS_NENTRIES; k++) d[SETTINGS_ENTRIES + k * SETTINGS_ENTRY_SIZE] = 0xFF;
    int port = 0;
    *kb_port = -1;
    for (int pass = 0; pass < 3; pass++) {
        if (pass == 1) { if (kb) { kb[0] = (uint8_t)port; *kb_port = port++; } continue; }
        for (int i = 0; i < HOST_PAD_MAX; i++) {
            if ((pass == 0) != (connected[i] != 0)) continue;
            uint8_t g[16];
            host_pad_guid(i, g);
            uint8_t *en = settings_find(d, g);
            if (!en) {
                en = settings_find(d, zero);
                if (!en) { host_log("  settings.dat : plus de place pour la manette %d", i); continue; }
                memcpy(en + 4, g, 16);
                memcpy(en + 0x14, SETTINGS_PAD_MAP, 24);
            }
            if (port < 8) en[0] = (uint8_t)port++;
        }
    }
    uint16_t c = settings_checksum(d);
    d[2] = (uint8_t)c;
    d[3] = (uint8_t)(c >> 8);
    return nconn;
}

#endif
