/* settings.dat pour la couche portable (format et règles : host_settings_dat.h).
 *
 * Écrit dans le « Documents » du jeu (ux0:data/pes5/sauvegarde sur la Vita, port_save sur
 * PC) avant le lancement du jeu : sans cela, la manette n'a pas de port et le jeu l'ignore.
 * Un fichier existant et valide est conservé, seuls les ports sont refaits.
 * PES5_PAD_PORTS=0 désactive tout cela (PC). */
#include "host_port.h"
#include "host_settings_dat.h"

/* Crée les dossiers situés entre le dossier de sauvegarde et le fichier. */
static void make_parents(char *path) {
    for (char *c = path + strlen(host_os_save_dir()) + 1; *c; c++) {
        if (*c != '/') continue;
        *c = 0;
        host_os_mkdir(path);
        *c = '/';
    }
}

void host_port_settings_prepare(void) {
    const char *e = getenv("PES5_PAD_PORTS");
    if (e && strcmp(e, "0") == 0) return;
    char path[600];
    host_port_map_path(PORT_DOCS_DIR "\\KONAMI\\Pro Evolution Soccer 5\\settings.dat", path, sizeof path);

    uint8_t d[SETTINGS_SIZE];
    const char *from = "fichier existant";
    intptr_t f = host_os_open(path, HOST_OPEN_READ);
    int ok = 0;
    if (f >= 0) {
        ok = host_os_read(f, d, SETTINGS_SIZE) == SETTINGS_SIZE && settings_valid(d);
        host_os_close(f);
    }
    if (!ok) { settings_defaults(d); from = "réglages par défaut"; }

    int kb_port, nconn = settings_assign_ports(d, &kb_port);
    make_parents(path);
    f = host_os_open(path, HOST_OPEN_WRITE | HOST_OPEN_CREATE | HOST_OPEN_TRUNC);
    if (f < 0 || host_os_write(f, d, SETTINGS_SIZE) != SETTINGS_SIZE) {
        host_log("  *** settings.dat : écriture impossible (%s)", path);
        if (f >= 0) host_os_close(f);
        return;
    }
    host_os_close(f);
    host_log("  settings.dat préparé (%s) : %d manette(s) branchée(s), clavier = joueur %d", from, nconn, kb_port + 1);
}
