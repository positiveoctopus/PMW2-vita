/* Structures de DirectMusic et de DLS lues par le synthétiseur (host_dmsynth.c) dans la
 * mémoire du jeu, sans les en-têtes de Windows, pour servir aussi sur la Vita.
 *
 * Disposition de Windows 32 bits (pointeurs de 32 bits, entiers de 64 bits alignés sur
 * 8, comme sous #pragma pack(8)). Elle est vérifiée champ par champ contre les en-têtes
 * de MinGW par runtime/pc/check_dmusic_types.c (compilé à chaque construction PC).
 * HD(nom) donne le nom de chaque type ; la vérification le préfixe pour éviter les
 * collisions avec les en-têtes de Windows. */
#ifndef HOST_DMUSIC_TYPES_H
#define HOST_DMUSIC_TYPES_H

#include <stdint.h>

#ifndef HD
#define HD(n) n
#endif

typedef struct __attribute__((packed)) {           /* 18 octets, comme dans mmreg.h (pshpack1) */
    uint16_t wFormatTag, nChannels;
    uint32_t nSamplesPerSec, nAvgBytesPerSec;
    uint16_t nBlockAlign, wBitsPerSample, cbSize;
} HD(WAVEFORMATEX);

/* ---- téléchargements DLS (dmdls.h, dls1.h) ---- */
#define HD_DOWNLOADINFO_INSTRUMENT  1u
#define HD_DOWNLOADINFO_WAVE        2u
#define HD_DOWNLOADINFO_INSTRUMENT2 3u

typedef struct { uint32_t dwDLType, dwDLId, dwNumOffsetTableEntries, cbSize; } HD(DMUS_DOWNLOADINFO);
typedef struct { uint32_t ulOffsetTable[1]; } HD(DMUS_OFFSETTABLE);
typedef struct {
    uint32_t ulPatch, ulFirstRegionIdx, ulGlobalArtIdx, ulFirstExtCkIdx, ulCopyrightIdx, ulFlags;
} HD(DMUS_INSTRUMENT);
typedef struct { uint16_t usLow, usHigh; } HD(RGNRANGE);
typedef struct { uint16_t fusOptions, usPhaseGroup; uint32_t ulChannel, ulTableIndex; } HD(WAVELINK);
typedef struct {
    uint32_t cbSize;
    uint16_t usUnityNote;
    int16_t sFineTune;
    int32_t lAttenuation;
    uint32_t fulOptions, cSampleLoops;
} HD(WSMPL);
typedef struct { uint32_t cbSize, ulType, ulStart, ulLength; } HD(WLOOP);
typedef struct {
    HD(RGNRANGE) RangeKey, RangeVelocity;
    uint16_t fusOptions, usKeyGroup;
    uint32_t ulRegionArtIdx, ulNextRegionIdx, ulFirstExtCkIdx;
    HD(WAVELINK) WaveLink;
    HD(WSMPL) WSMP;
    HD(WLOOP) WLOOP[1];
} HD(DMUS_REGION);
typedef struct { int32_t pcFrequency, tcDelay, gcVolumeScale, pcPitchScale, gcMWToVolume, pcMWToPitch; } HD(DMUS_LFOPARAMS);
typedef struct { int32_t tcAttack, tcDecay, ptSustain, tcRelease, tcVel2Attack, tcKey2Decay; } HD(DMUS_VEGPARAMS);
typedef struct { int32_t tcAttack, tcDecay, ptSustain, tcRelease, tcVel2Attack, tcKey2Decay, pcRange; } HD(DMUS_PEGPARAMS);
typedef struct { int32_t ptDefaultPan; } HD(DMUS_MSCPARAMS);
typedef struct {
    HD(DMUS_LFOPARAMS) LFO;
    HD(DMUS_VEGPARAMS) VolEG;
    HD(DMUS_PEGPARAMS) PitchEG;
    HD(DMUS_MSCPARAMS) Misc;
} HD(DMUS_ARTICPARAMS);
typedef struct { uint32_t ulArt1Idx, ulFirstExtCkIdx; } HD(DMUS_ARTICULATION);
typedef struct { uint32_t ulArtIdx, ulFirstExtCkIdx, ulNextArtIdx; } HD(DMUS_ARTICULATION2);
typedef struct { uint32_t cbSize, cConnections; } HD(CONNECTIONLIST);
typedef struct { uint16_t usSource, usControl, usDestination, usTransform; int32_t lScale; } HD(CONNECTION);
typedef struct { uint32_t cbSize; uint8_t byData[4]; } HD(DMUS_WAVEDATA);
typedef struct { uint32_t ulFirstExtCkIdx, ulCopyrightIdx, ulWaveDataIdx; HD(WAVEFORMATEX) WaveformatEx; } HD(DMUS_WAVE);

/* ---- port (dmusicc.h) ---- */
#define HD_PC_DLS            0x00000001u
#define HD_PC_SOFTWARESYNTH  0x00000004u
#define HD_PC_DIRECTSOUND    0x00000080u
#define HD_PC_SHAREABLE      0x00000100u
#define HD_PC_DLS2           0x00000200u
#define HD_PC_AUDIOPATH      0x00000400u
#define HD_PC_WAVE           0x00000800u
#define HD_PC_SYSTEMMEMORY   0x7FFFFFFFu
#define HD_PC_OUTPUTCLASS    1u
#define HD_PORT_USER_MODE_SYNTH 1u

typedef struct {
    uint32_t dwSize, dwFlags;
    uint8_t guidPort[16];
    uint32_t dwClass, dwType, dwMemorySize, dwMaxChannelGroups, dwMaxVoices, dwMaxAudioChannels, dwEffectFlags;
    uint16_t wszDescription[128];
} HD(DMUS_PORTCAPS);

/* ---- messages de la Performance (dmusici.h) ---- */
#define HD_PMSGT_MIDI  0u
#define HD_PMSGT_NOTE  1u
#define HD_PMSGT_PATCH 7u

#define HD_PMSG_PART \
    uint32_t dwSize; \
    int64_t rtTime; \
    int32_t mtTime; \
    uint32_t dwFlags, dwPChannel, dwVirtualTrackID; \
    uint32_t pTool, pGraph;                 /* pointeurs du jeu */ \
    uint32_t dwType, dwVoiceID, dwGroupID; \
    uint32_t punkUser;

typedef struct { HD_PMSG_PART } HD(DMUS_PMSG);
typedef struct {
    HD_PMSG_PART
    int32_t mtDuration;
    uint16_t wMusicValue, wMeasure;
    int16_t nOffset;
    uint8_t bBeat, bGrid, bVelocity, bFlags, bTimeRange, bDurRange, bVelRange, bPlayModeFlags, bSubChordLevel, bMidiValue;
    int8_t cTranspose;
} HD(DMUS_NOTE_PMSG);
typedef struct { HD_PMSG_PART uint8_t bStatus, bByte1, bByte2, bPad[1]; } HD(DMUS_MIDI_PMSG);
typedef struct { HD_PMSG_PART uint8_t byInstrument, byMSB, byLSB, byPad[1]; } HD(DMUS_PATCH_PMSG);

#endif
