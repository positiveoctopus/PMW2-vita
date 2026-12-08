/* Traduction des shaders de sommets Direct3D 8 (vs.1.1) et des étages de texture en
 * programmes pour le processeur graphique : GLSL 1.20 sur PC, Cg sur la Vita. */
#ifndef HOST_PORT_D3D8_SHADER_H
#define HOST_PORT_D3D8_SHADER_H

#include <stddef.h>
#include <stdint.h>

#define HVS_MAX_ATTR 16
#define HVS_NCONST 96
#define HFS_MAX_STAGES 4

enum { HVS_FLOAT1, HVS_FLOAT2, HVS_FLOAT3, HVS_FLOAT4, HVS_COLOR, HVS_UBYTE4, HVS_SHORT2, HVS_SHORT4 };

typedef struct {
    uint8_t present, stream, type, used;
    uint16_t offset;
} HvsAttr;

typedef struct {
    HvsAttr attr[HVS_MAX_ATTR];     /* par registre d'entrée v0..v15 */
    int nconst;                     /* taille du tableau c[] du programme */
    int writes_d1;                  /* le shader écrit oD1 (couleur spéculaire) */
    int ndecl;                      /* constantes données par la déclaration */
    struct { uint16_t reg; float v[4]; } decl[HVS_NCONST];
} HvsInfo;

/* Écrit le programme de sommets dans src. 0 si tout va bien, sinon -1 et un message dans err. */
int hvs_translate(const uint32_t *decl, const uint32_t *code, HvsInfo *info, char *src, size_t size,
                  char *err, size_t err_size);

/* État des étages de texture et du pixel : tout ce qui change le programme de pixels. */
typedef struct {
    uint8_t cop, c1, c2, c0, aop, a1, a2, a0, result, has_tex, tci, pad;
} HfsStage;
typedef struct {
    HfsStage s[HFS_MAX_STAGES];
    uint8_t nstages, atest /* fonction D3DCMP, 0 : aucun test */, fog, spec;
} HfsKey;

void hfs_generate(const HfsKey *key, char *src, size_t size);

#endif
