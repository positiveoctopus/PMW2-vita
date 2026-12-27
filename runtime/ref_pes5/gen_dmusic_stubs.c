/* Généré par tools/pe2xrecomp/gen_com_stubs.py : ne pas modifier à la main. */
#include "host.h"

void host_com_stub_hit(const char *name, int nargs);

static void stub_IDirectMusicLoader8_QueryInterface(void) { host_com_stub_hit("IDirectMusicLoader8::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicLoader8_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirectMusicLoader8_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirectMusicLoader8_GetObject(void) { host_com_stub_hit("IDirectMusicLoader8::GetObject", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirectMusicLoader8_SetObject(void) { host_com_stub_hit("IDirectMusicLoader8::SetObject", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicLoader8_SetSearchDirectory(void) { host_com_stub_hit("IDirectMusicLoader8::SetSearchDirectory", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirectMusicLoader8_ScanDirectory(void) { host_com_stub_hit("IDirectMusicLoader8::ScanDirectory", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirectMusicLoader8_CacheObject(void) { host_com_stub_hit("IDirectMusicLoader8::CacheObject", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicLoader8_ReleaseObject(void) { host_com_stub_hit("IDirectMusicLoader8::ReleaseObject", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicLoader8_ClearCache(void) { host_com_stub_hit("IDirectMusicLoader8::ClearCache", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicLoader8_EnableCache(void) { host_com_stub_hit("IDirectMusicLoader8::EnableCache", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicLoader8_EnumObject(void) { host_com_stub_hit("IDirectMusicLoader8::EnumObject", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirectMusicLoader8_CollectGarbage(void) { host_com_stub_hit("IDirectMusicLoader8::CollectGarbage", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirectMusicLoader8_ReleaseObjectByUnknown(void) { host_com_stub_hit("IDirectMusicLoader8::ReleaseObjectByUnknown", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicLoader8_LoadObjectFromFile(void) { host_com_stub_hit("IDirectMusicLoader8::LoadObjectFromFile", 4); STDCALL_RET(5, 0x80004001u); }
const HostShim gen_stubs_IDirectMusicLoader8[] = {
    {"QueryInterface", stub_IDirectMusicLoader8_QueryInterface},
    {"AddRef", stub_IDirectMusicLoader8_AddRef},
    {"Release", stub_IDirectMusicLoader8_Release},
    {"GetObject", stub_IDirectMusicLoader8_GetObject},
    {"SetObject", stub_IDirectMusicLoader8_SetObject},
    {"SetSearchDirectory", stub_IDirectMusicLoader8_SetSearchDirectory},
    {"ScanDirectory", stub_IDirectMusicLoader8_ScanDirectory},
    {"CacheObject", stub_IDirectMusicLoader8_CacheObject},
    {"ReleaseObject", stub_IDirectMusicLoader8_ReleaseObject},
    {"ClearCache", stub_IDirectMusicLoader8_ClearCache},
    {"EnableCache", stub_IDirectMusicLoader8_EnableCache},
    {"EnumObject", stub_IDirectMusicLoader8_EnumObject},
    {"CollectGarbage", stub_IDirectMusicLoader8_CollectGarbage},
    {"ReleaseObjectByUnknown", stub_IDirectMusicLoader8_ReleaseObjectByUnknown},
    {"LoadObjectFromFile", stub_IDirectMusicLoader8_LoadObjectFromFile},
};
const int gen_stubs_IDirectMusicLoader8_count = 15;
const int gen_stubs_IDirectMusicLoader8_nargs[] = {2, 0, 0, 3, 1, 3, 3, 1, 1, 1, 2, 3, 0, 1, 4};

static void stub_IDirectMusicPerformance8_QueryInterface(void) { host_com_stub_hit("IDirectMusicPerformance8::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPerformance8_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirectMusicPerformance8_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirectMusicPerformance8_Init(void) { host_com_stub_hit("IDirectMusicPerformance8::Init", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirectMusicPerformance8_PlaySegment(void) { host_com_stub_hit("IDirectMusicPerformance8::PlaySegment", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirectMusicPerformance8_Stop(void) { host_com_stub_hit("IDirectMusicPerformance8::Stop", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirectMusicPerformance8_GetSegmentState(void) { host_com_stub_hit("IDirectMusicPerformance8::GetSegmentState", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPerformance8_SetPrepareTime(void) { host_com_stub_hit("IDirectMusicPerformance8::SetPrepareTime", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_GetPrepareTime(void) { host_com_stub_hit("IDirectMusicPerformance8::GetPrepareTime", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_SetBumperLength(void) { host_com_stub_hit("IDirectMusicPerformance8::SetBumperLength", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_GetBumperLength(void) { host_com_stub_hit("IDirectMusicPerformance8::GetBumperLength", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_SendPMsg(void) { host_com_stub_hit("IDirectMusicPerformance8::SendPMsg", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_MusicToReferenceTime(void) { host_com_stub_hit("IDirectMusicPerformance8::MusicToReferenceTime", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPerformance8_ReferenceToMusicTime(void) { host_com_stub_hit("IDirectMusicPerformance8::ReferenceToMusicTime", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPerformance8_IsPlaying(void) { host_com_stub_hit("IDirectMusicPerformance8::IsPlaying", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPerformance8_GetTime(void) { host_com_stub_hit("IDirectMusicPerformance8::GetTime", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPerformance8_AllocPMsg(void) { host_com_stub_hit("IDirectMusicPerformance8::AllocPMsg", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPerformance8_FreePMsg(void) { host_com_stub_hit("IDirectMusicPerformance8::FreePMsg", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_GetGraph(void) { host_com_stub_hit("IDirectMusicPerformance8::GetGraph", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_SetGraph(void) { host_com_stub_hit("IDirectMusicPerformance8::SetGraph", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_SetNotificationHandle(void) { host_com_stub_hit("IDirectMusicPerformance8::SetNotificationHandle", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPerformance8_GetNotificationPMsg(void) { host_com_stub_hit("IDirectMusicPerformance8::GetNotificationPMsg", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_AddNotificationType(void) { host_com_stub_hit("IDirectMusicPerformance8::AddNotificationType", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_RemoveNotificationType(void) { host_com_stub_hit("IDirectMusicPerformance8::RemoveNotificationType", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_AddPort(void) { host_com_stub_hit("IDirectMusicPerformance8::AddPort", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_RemovePort(void) { host_com_stub_hit("IDirectMusicPerformance8::RemovePort", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_AssignPChannelBlock(void) { host_com_stub_hit("IDirectMusicPerformance8::AssignPChannelBlock", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirectMusicPerformance8_AssignPChannel(void) { host_com_stub_hit("IDirectMusicPerformance8::AssignPChannel", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirectMusicPerformance8_PChannelInfo(void) { host_com_stub_hit("IDirectMusicPerformance8::PChannelInfo", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirectMusicPerformance8_DownloadInstrument(void) { host_com_stub_hit("IDirectMusicPerformance8::DownloadInstrument", 8); STDCALL_RET(9, 0x80004001u); }
static void stub_IDirectMusicPerformance8_Invalidate(void) { host_com_stub_hit("IDirectMusicPerformance8::Invalidate", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPerformance8_GetParam(void) { host_com_stub_hit("IDirectMusicPerformance8::GetParam", 6); STDCALL_RET(7, 0x80004001u); }
static void stub_IDirectMusicPerformance8_SetParam(void) { host_com_stub_hit("IDirectMusicPerformance8::SetParam", 5); STDCALL_RET(6, 0x80004001u); }
static void stub_IDirectMusicPerformance8_GetGlobalParam(void) { host_com_stub_hit("IDirectMusicPerformance8::GetGlobalParam", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirectMusicPerformance8_SetGlobalParam(void) { host_com_stub_hit("IDirectMusicPerformance8::SetGlobalParam", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirectMusicPerformance8_GetLatencyTime(void) { host_com_stub_hit("IDirectMusicPerformance8::GetLatencyTime", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_GetQueueTime(void) { host_com_stub_hit("IDirectMusicPerformance8::GetQueueTime", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_AdjustTime(void) { host_com_stub_hit("IDirectMusicPerformance8::AdjustTime", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_CloseDown(void) { host_com_stub_hit("IDirectMusicPerformance8::CloseDown", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirectMusicPerformance8_GetResolvedTime(void) { host_com_stub_hit("IDirectMusicPerformance8::GetResolvedTime", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirectMusicPerformance8_MIDIToMusic(void) { host_com_stub_hit("IDirectMusicPerformance8::MIDIToMusic", 5); STDCALL_RET(6, 0x80004001u); }
static void stub_IDirectMusicPerformance8_MusicToMIDI(void) { host_com_stub_hit("IDirectMusicPerformance8::MusicToMIDI", 5); STDCALL_RET(6, 0x80004001u); }
static void stub_IDirectMusicPerformance8_TimeToRhythm(void) { host_com_stub_hit("IDirectMusicPerformance8::TimeToRhythm", 6); STDCALL_RET(7, 0x80004001u); }
static void stub_IDirectMusicPerformance8_RhythmToTime(void) { host_com_stub_hit("IDirectMusicPerformance8::RhythmToTime", 6); STDCALL_RET(7, 0x80004001u); }
static void stub_IDirectMusicPerformance8_InitAudio(void) { host_com_stub_hit("IDirectMusicPerformance8::InitAudio", 7); STDCALL_RET(8, 0x80004001u); }
static void stub_IDirectMusicPerformance8_PlaySegmentEx(void) { host_com_stub_hit("IDirectMusicPerformance8::PlaySegmentEx", 8); STDCALL_RET(9, 0x80004001u); }
static void stub_IDirectMusicPerformance8_StopEx(void) { host_com_stub_hit("IDirectMusicPerformance8::StopEx", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirectMusicPerformance8_ClonePMsg(void) { host_com_stub_hit("IDirectMusicPerformance8::ClonePMsg", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPerformance8_CreateAudioPath(void) { host_com_stub_hit("IDirectMusicPerformance8::CreateAudioPath", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirectMusicPerformance8_CreateStandardAudioPath(void) { host_com_stub_hit("IDirectMusicPerformance8::CreateStandardAudioPath", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirectMusicPerformance8_SetDefaultAudioPath(void) { host_com_stub_hit("IDirectMusicPerformance8::SetDefaultAudioPath", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_GetDefaultAudioPath(void) { host_com_stub_hit("IDirectMusicPerformance8::GetDefaultAudioPath", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPerformance8_GetParamEx(void) { host_com_stub_hit("IDirectMusicPerformance8::GetParamEx", 7); STDCALL_RET(8, 0x80004001u); }
const HostShim gen_stubs_IDirectMusicPerformance8[] = {
    {"QueryInterface", stub_IDirectMusicPerformance8_QueryInterface},
    {"AddRef", stub_IDirectMusicPerformance8_AddRef},
    {"Release", stub_IDirectMusicPerformance8_Release},
    {"Init", stub_IDirectMusicPerformance8_Init},
    {"PlaySegment", stub_IDirectMusicPerformance8_PlaySegment},
    {"Stop", stub_IDirectMusicPerformance8_Stop},
    {"GetSegmentState", stub_IDirectMusicPerformance8_GetSegmentState},
    {"SetPrepareTime", stub_IDirectMusicPerformance8_SetPrepareTime},
    {"GetPrepareTime", stub_IDirectMusicPerformance8_GetPrepareTime},
    {"SetBumperLength", stub_IDirectMusicPerformance8_SetBumperLength},
    {"GetBumperLength", stub_IDirectMusicPerformance8_GetBumperLength},
    {"SendPMsg", stub_IDirectMusicPerformance8_SendPMsg},
    {"MusicToReferenceTime", stub_IDirectMusicPerformance8_MusicToReferenceTime},
    {"ReferenceToMusicTime", stub_IDirectMusicPerformance8_ReferenceToMusicTime},
    {"IsPlaying", stub_IDirectMusicPerformance8_IsPlaying},
    {"GetTime", stub_IDirectMusicPerformance8_GetTime},
    {"AllocPMsg", stub_IDirectMusicPerformance8_AllocPMsg},
    {"FreePMsg", stub_IDirectMusicPerformance8_FreePMsg},
    {"GetGraph", stub_IDirectMusicPerformance8_GetGraph},
    {"SetGraph", stub_IDirectMusicPerformance8_SetGraph},
    {"SetNotificationHandle", stub_IDirectMusicPerformance8_SetNotificationHandle},
    {"GetNotificationPMsg", stub_IDirectMusicPerformance8_GetNotificationPMsg},
    {"AddNotificationType", stub_IDirectMusicPerformance8_AddNotificationType},
    {"RemoveNotificationType", stub_IDirectMusicPerformance8_RemoveNotificationType},
    {"AddPort", stub_IDirectMusicPerformance8_AddPort},
    {"RemovePort", stub_IDirectMusicPerformance8_RemovePort},
    {"AssignPChannelBlock", stub_IDirectMusicPerformance8_AssignPChannelBlock},
    {"AssignPChannel", stub_IDirectMusicPerformance8_AssignPChannel},
    {"PChannelInfo", stub_IDirectMusicPerformance8_PChannelInfo},
    {"DownloadInstrument", stub_IDirectMusicPerformance8_DownloadInstrument},
    {"Invalidate", stub_IDirectMusicPerformance8_Invalidate},
    {"GetParam", stub_IDirectMusicPerformance8_GetParam},
    {"SetParam", stub_IDirectMusicPerformance8_SetParam},
    {"GetGlobalParam", stub_IDirectMusicPerformance8_GetGlobalParam},
    {"SetGlobalParam", stub_IDirectMusicPerformance8_SetGlobalParam},
    {"GetLatencyTime", stub_IDirectMusicPerformance8_GetLatencyTime},
    {"GetQueueTime", stub_IDirectMusicPerformance8_GetQueueTime},
    {"AdjustTime", stub_IDirectMusicPerformance8_AdjustTime},
    {"CloseDown", stub_IDirectMusicPerformance8_CloseDown},
    {"GetResolvedTime", stub_IDirectMusicPerformance8_GetResolvedTime},
    {"MIDIToMusic", stub_IDirectMusicPerformance8_MIDIToMusic},
    {"MusicToMIDI", stub_IDirectMusicPerformance8_MusicToMIDI},
    {"TimeToRhythm", stub_IDirectMusicPerformance8_TimeToRhythm},
    {"RhythmToTime", stub_IDirectMusicPerformance8_RhythmToTime},
    {"InitAudio", stub_IDirectMusicPerformance8_InitAudio},
    {"PlaySegmentEx", stub_IDirectMusicPerformance8_PlaySegmentEx},
    {"StopEx", stub_IDirectMusicPerformance8_StopEx},
    {"ClonePMsg", stub_IDirectMusicPerformance8_ClonePMsg},
    {"CreateAudioPath", stub_IDirectMusicPerformance8_CreateAudioPath},
    {"CreateStandardAudioPath", stub_IDirectMusicPerformance8_CreateStandardAudioPath},
    {"SetDefaultAudioPath", stub_IDirectMusicPerformance8_SetDefaultAudioPath},
    {"GetDefaultAudioPath", stub_IDirectMusicPerformance8_GetDefaultAudioPath},
    {"GetParamEx", stub_IDirectMusicPerformance8_GetParamEx},
};
const int gen_stubs_IDirectMusicPerformance8_count = 53;
const int gen_stubs_IDirectMusicPerformance8_nargs[] = {2, 0, 0, 3, 4, 4, 2, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 1, 1, 1, 2, 1, 1, 1, 1, 1, 3, 4, 4, 8, 2, 6, 5, 3, 3, 1, 1, 1, 0, 3, 5, 5, 6, 6, 7, 8, 3, 2, 3, 4, 1, 1, 7};

static void stub_IDirectMusicAudioPath_QueryInterface(void) { host_com_stub_hit("IDirectMusicAudioPath::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicAudioPath_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirectMusicAudioPath_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirectMusicAudioPath_GetObjectInPath(void) { host_com_stub_hit("IDirectMusicAudioPath::GetObjectInPath", 7); STDCALL_RET(8, 0x80004001u); }
static void stub_IDirectMusicAudioPath_Activate(void) { host_com_stub_hit("IDirectMusicAudioPath::Activate", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicAudioPath_SetVolume(void) { host_com_stub_hit("IDirectMusicAudioPath::SetVolume", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicAudioPath_ConvertPChannel(void) { host_com_stub_hit("IDirectMusicAudioPath::ConvertPChannel", 2); STDCALL_RET(3, 0x80004001u); }
const HostShim gen_stubs_IDirectMusicAudioPath[] = {
    {"QueryInterface", stub_IDirectMusicAudioPath_QueryInterface},
    {"AddRef", stub_IDirectMusicAudioPath_AddRef},
    {"Release", stub_IDirectMusicAudioPath_Release},
    {"GetObjectInPath", stub_IDirectMusicAudioPath_GetObjectInPath},
    {"Activate", stub_IDirectMusicAudioPath_Activate},
    {"SetVolume", stub_IDirectMusicAudioPath_SetVolume},
    {"ConvertPChannel", stub_IDirectMusicAudioPath_ConvertPChannel},
};
const int gen_stubs_IDirectMusicAudioPath_count = 7;
const int gen_stubs_IDirectMusicAudioPath_nargs[] = {2, 0, 0, 7, 1, 2, 2};

static void stub_IDirectMusicGraph_QueryInterface(void) { host_com_stub_hit("IDirectMusicGraph::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicGraph_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirectMusicGraph_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirectMusicGraph_StampPMsg(void) { host_com_stub_hit("IDirectMusicGraph::StampPMsg", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicGraph_InsertTool(void) { host_com_stub_hit("IDirectMusicGraph::InsertTool", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirectMusicGraph_GetTool(void) { host_com_stub_hit("IDirectMusicGraph::GetTool", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicGraph_RemoveTool(void) { host_com_stub_hit("IDirectMusicGraph::RemoveTool", 1); STDCALL_RET(2, 0x80004001u); }
const HostShim gen_stubs_IDirectMusicGraph[] = {
    {"QueryInterface", stub_IDirectMusicGraph_QueryInterface},
    {"AddRef", stub_IDirectMusicGraph_AddRef},
    {"Release", stub_IDirectMusicGraph_Release},
    {"StampPMsg", stub_IDirectMusicGraph_StampPMsg},
    {"InsertTool", stub_IDirectMusicGraph_InsertTool},
    {"GetTool", stub_IDirectMusicGraph_GetTool},
    {"RemoveTool", stub_IDirectMusicGraph_RemoveTool},
};
const int gen_stubs_IDirectMusicGraph_count = 7;
const int gen_stubs_IDirectMusicGraph_nargs[] = {2, 0, 0, 1, 4, 2, 1};

static void stub_IDirectMusicPort_QueryInterface(void) { host_com_stub_hit("IDirectMusicPort::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPort_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirectMusicPort_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirectMusicPort_PlayBuffer(void) { host_com_stub_hit("IDirectMusicPort::PlayBuffer", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPort_SetReadNotificationHandle(void) { host_com_stub_hit("IDirectMusicPort::SetReadNotificationHandle", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPort_Read(void) { host_com_stub_hit("IDirectMusicPort::Read", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPort_DownloadInstrument(void) { host_com_stub_hit("IDirectMusicPort::DownloadInstrument", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirectMusicPort_UnloadInstrument(void) { host_com_stub_hit("IDirectMusicPort::UnloadInstrument", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPort_GetLatencyClock(void) { host_com_stub_hit("IDirectMusicPort::GetLatencyClock", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPort_GetRunningStats(void) { host_com_stub_hit("IDirectMusicPort::GetRunningStats", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPort_Compact(void) { host_com_stub_hit("IDirectMusicPort::Compact", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirectMusicPort_GetCaps(void) { host_com_stub_hit("IDirectMusicPort::GetCaps", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPort_DeviceIoControl(void) { host_com_stub_hit("IDirectMusicPort::DeviceIoControl", 7); STDCALL_RET(8, 0x80004001u); }
static void stub_IDirectMusicPort_SetNumChannelGroups(void) { host_com_stub_hit("IDirectMusicPort::SetNumChannelGroups", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPort_GetNumChannelGroups(void) { host_com_stub_hit("IDirectMusicPort::GetNumChannelGroups", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPort_Activate(void) { host_com_stub_hit("IDirectMusicPort::Activate", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPort_SetChannelPriority(void) { host_com_stub_hit("IDirectMusicPort::SetChannelPriority", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirectMusicPort_GetChannelPriority(void) { host_com_stub_hit("IDirectMusicPort::GetChannelPriority", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirectMusicPort_SetDirectSound(void) { host_com_stub_hit("IDirectMusicPort::SetDirectSound", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPort_GetFormat(void) { host_com_stub_hit("IDirectMusicPort::GetFormat", 3); STDCALL_RET(4, 0x80004001u); }
const HostShim gen_stubs_IDirectMusicPort[] = {
    {"QueryInterface", stub_IDirectMusicPort_QueryInterface},
    {"AddRef", stub_IDirectMusicPort_AddRef},
    {"Release", stub_IDirectMusicPort_Release},
    {"PlayBuffer", stub_IDirectMusicPort_PlayBuffer},
    {"SetReadNotificationHandle", stub_IDirectMusicPort_SetReadNotificationHandle},
    {"Read", stub_IDirectMusicPort_Read},
    {"DownloadInstrument", stub_IDirectMusicPort_DownloadInstrument},
    {"UnloadInstrument", stub_IDirectMusicPort_UnloadInstrument},
    {"GetLatencyClock", stub_IDirectMusicPort_GetLatencyClock},
    {"GetRunningStats", stub_IDirectMusicPort_GetRunningStats},
    {"Compact", stub_IDirectMusicPort_Compact},
    {"GetCaps", stub_IDirectMusicPort_GetCaps},
    {"DeviceIoControl", stub_IDirectMusicPort_DeviceIoControl},
    {"SetNumChannelGroups", stub_IDirectMusicPort_SetNumChannelGroups},
    {"GetNumChannelGroups", stub_IDirectMusicPort_GetNumChannelGroups},
    {"Activate", stub_IDirectMusicPort_Activate},
    {"SetChannelPriority", stub_IDirectMusicPort_SetChannelPriority},
    {"GetChannelPriority", stub_IDirectMusicPort_GetChannelPriority},
    {"SetDirectSound", stub_IDirectMusicPort_SetDirectSound},
    {"GetFormat", stub_IDirectMusicPort_GetFormat},
};
const int gen_stubs_IDirectMusicPort_count = 20;
const int gen_stubs_IDirectMusicPort_nargs[] = {2, 0, 0, 1, 1, 1, 4, 1, 1, 1, 0, 1, 7, 1, 1, 1, 3, 3, 2, 3};

static void stub_IDirectMusicPortDownload_QueryInterface(void) { host_com_stub_hit("IDirectMusicPortDownload::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPortDownload_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirectMusicPortDownload_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirectMusicPortDownload_GetBuffer(void) { host_com_stub_hit("IDirectMusicPortDownload::GetBuffer", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPortDownload_AllocateBuffer(void) { host_com_stub_hit("IDirectMusicPortDownload::AllocateBuffer", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPortDownload_GetDLId(void) { host_com_stub_hit("IDirectMusicPortDownload::GetDLId", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicPortDownload_GetAppend(void) { host_com_stub_hit("IDirectMusicPortDownload::GetAppend", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPortDownload_Download(void) { host_com_stub_hit("IDirectMusicPortDownload::Download", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectMusicPortDownload_Unload(void) { host_com_stub_hit("IDirectMusicPortDownload::Unload", 1); STDCALL_RET(2, 0x80004001u); }
const HostShim gen_stubs_IDirectMusicPortDownload[] = {
    {"QueryInterface", stub_IDirectMusicPortDownload_QueryInterface},
    {"AddRef", stub_IDirectMusicPortDownload_AddRef},
    {"Release", stub_IDirectMusicPortDownload_Release},
    {"GetBuffer", stub_IDirectMusicPortDownload_GetBuffer},
    {"AllocateBuffer", stub_IDirectMusicPortDownload_AllocateBuffer},
    {"GetDLId", stub_IDirectMusicPortDownload_GetDLId},
    {"GetAppend", stub_IDirectMusicPortDownload_GetAppend},
    {"Download", stub_IDirectMusicPortDownload_Download},
    {"Unload", stub_IDirectMusicPortDownload_Unload},
};
const int gen_stubs_IDirectMusicPortDownload_count = 9;
const int gen_stubs_IDirectMusicPortDownload_nargs[] = {2, 0, 0, 2, 2, 2, 1, 1, 1};

static void stub_IDirectMusicDownload_QueryInterface(void) { host_com_stub_hit("IDirectMusicDownload::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectMusicDownload_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirectMusicDownload_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirectMusicDownload_GetBuffer(void) { host_com_stub_hit("IDirectMusicDownload::GetBuffer", 2); STDCALL_RET(3, 0x80004001u); }
const HostShim gen_stubs_IDirectMusicDownload[] = {
    {"QueryInterface", stub_IDirectMusicDownload_QueryInterface},
    {"AddRef", stub_IDirectMusicDownload_AddRef},
    {"Release", stub_IDirectMusicDownload_Release},
    {"GetBuffer", stub_IDirectMusicDownload_GetBuffer},
};
const int gen_stubs_IDirectMusicDownload_count = 4;
const int gen_stubs_IDirectMusicDownload_nargs[] = {2, 0, 0, 2};

static void stub_IDirectSound3DListener_QueryInterface(void) { host_com_stub_hit("IDirectSound3DListener::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectSound3DListener_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirectSound3DListener_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirectSound3DListener_GetAllParameters(void) { host_com_stub_hit("IDirectSound3DListener::GetAllParameters", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectSound3DListener_GetDistanceFactor(void) { host_com_stub_hit("IDirectSound3DListener::GetDistanceFactor", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectSound3DListener_GetDopplerFactor(void) { host_com_stub_hit("IDirectSound3DListener::GetDopplerFactor", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectSound3DListener_GetOrientation(void) { host_com_stub_hit("IDirectSound3DListener::GetOrientation", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectSound3DListener_GetPosition(void) { host_com_stub_hit("IDirectSound3DListener::GetPosition", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectSound3DListener_GetRolloffFactor(void) { host_com_stub_hit("IDirectSound3DListener::GetRolloffFactor", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectSound3DListener_GetVelocity(void) { host_com_stub_hit("IDirectSound3DListener::GetVelocity", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectSound3DListener_SetAllParameters(void) { host_com_stub_hit("IDirectSound3DListener::SetAllParameters", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectSound3DListener_SetDistanceFactor(void) { host_com_stub_hit("IDirectSound3DListener::SetDistanceFactor", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectSound3DListener_SetDopplerFactor(void) { host_com_stub_hit("IDirectSound3DListener::SetDopplerFactor", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectSound3DListener_SetOrientation(void) { host_com_stub_hit("IDirectSound3DListener::SetOrientation", 7); STDCALL_RET(8, 0x80004001u); }
static void stub_IDirectSound3DListener_SetPosition(void) { host_com_stub_hit("IDirectSound3DListener::SetPosition", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirectSound3DListener_SetRolloffFactor(void) { host_com_stub_hit("IDirectSound3DListener::SetRolloffFactor", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectSound3DListener_SetVelocity(void) { host_com_stub_hit("IDirectSound3DListener::SetVelocity", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirectSound3DListener_CommitDeferredSettings(void) { host_com_stub_hit("IDirectSound3DListener::CommitDeferredSettings", 0); STDCALL_RET(1, 0x80004001u); }
const HostShim gen_stubs_IDirectSound3DListener[] = {
    {"QueryInterface", stub_IDirectSound3DListener_QueryInterface},
    {"AddRef", stub_IDirectSound3DListener_AddRef},
    {"Release", stub_IDirectSound3DListener_Release},
    {"GetAllParameters", stub_IDirectSound3DListener_GetAllParameters},
    {"GetDistanceFactor", stub_IDirectSound3DListener_GetDistanceFactor},
    {"GetDopplerFactor", stub_IDirectSound3DListener_GetDopplerFactor},
    {"GetOrientation", stub_IDirectSound3DListener_GetOrientation},
    {"GetPosition", stub_IDirectSound3DListener_GetPosition},
    {"GetRolloffFactor", stub_IDirectSound3DListener_GetRolloffFactor},
    {"GetVelocity", stub_IDirectSound3DListener_GetVelocity},
    {"SetAllParameters", stub_IDirectSound3DListener_SetAllParameters},
    {"SetDistanceFactor", stub_IDirectSound3DListener_SetDistanceFactor},
    {"SetDopplerFactor", stub_IDirectSound3DListener_SetDopplerFactor},
    {"SetOrientation", stub_IDirectSound3DListener_SetOrientation},
    {"SetPosition", stub_IDirectSound3DListener_SetPosition},
    {"SetRolloffFactor", stub_IDirectSound3DListener_SetRolloffFactor},
    {"SetVelocity", stub_IDirectSound3DListener_SetVelocity},
    {"CommitDeferredSettings", stub_IDirectSound3DListener_CommitDeferredSettings},
};
const int gen_stubs_IDirectSound3DListener_count = 18;
const int gen_stubs_IDirectSound3DListener_nargs[] = {2, 0, 0, 1, 1, 1, 2, 1, 1, 1, 2, 2, 2, 7, 4, 2, 4, 0};

static void stub_IDirectSound3DBuffer_QueryInterface(void) { host_com_stub_hit("IDirectSound3DBuffer::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectSound3DBuffer_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirectSound3DBuffer_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirectSound3DBuffer_GetAllParameters(void) { host_com_stub_hit("IDirectSound3DBuffer::GetAllParameters", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectSound3DBuffer_GetConeAngles(void) { host_com_stub_hit("IDirectSound3DBuffer::GetConeAngles", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectSound3DBuffer_GetConeOrientation(void) { host_com_stub_hit("IDirectSound3DBuffer::GetConeOrientation", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectSound3DBuffer_GetConeOutsideVolume(void) { host_com_stub_hit("IDirectSound3DBuffer::GetConeOutsideVolume", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectSound3DBuffer_GetMaxDistance(void) { host_com_stub_hit("IDirectSound3DBuffer::GetMaxDistance", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectSound3DBuffer_GetMinDistance(void) { host_com_stub_hit("IDirectSound3DBuffer::GetMinDistance", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectSound3DBuffer_GetMode(void) { host_com_stub_hit("IDirectSound3DBuffer::GetMode", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectSound3DBuffer_GetPosition(void) { host_com_stub_hit("IDirectSound3DBuffer::GetPosition", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectSound3DBuffer_GetVelocity(void) { host_com_stub_hit("IDirectSound3DBuffer::GetVelocity", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirectSound3DBuffer_SetAllParameters(void) { host_com_stub_hit("IDirectSound3DBuffer::SetAllParameters", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectSound3DBuffer_SetConeAngles(void) { host_com_stub_hit("IDirectSound3DBuffer::SetConeAngles", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirectSound3DBuffer_SetConeOrientation(void) { host_com_stub_hit("IDirectSound3DBuffer::SetConeOrientation", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirectSound3DBuffer_SetConeOutsideVolume(void) { host_com_stub_hit("IDirectSound3DBuffer::SetConeOutsideVolume", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectSound3DBuffer_SetMaxDistance(void) { host_com_stub_hit("IDirectSound3DBuffer::SetMaxDistance", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectSound3DBuffer_SetMinDistance(void) { host_com_stub_hit("IDirectSound3DBuffer::SetMinDistance", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectSound3DBuffer_SetMode(void) { host_com_stub_hit("IDirectSound3DBuffer::SetMode", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirectSound3DBuffer_SetPosition(void) { host_com_stub_hit("IDirectSound3DBuffer::SetPosition", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirectSound3DBuffer_SetVelocity(void) { host_com_stub_hit("IDirectSound3DBuffer::SetVelocity", 4); STDCALL_RET(5, 0x80004001u); }
const HostShim gen_stubs_IDirectSound3DBuffer[] = {
    {"QueryInterface", stub_IDirectSound3DBuffer_QueryInterface},
    {"AddRef", stub_IDirectSound3DBuffer_AddRef},
    {"Release", stub_IDirectSound3DBuffer_Release},
    {"GetAllParameters", stub_IDirectSound3DBuffer_GetAllParameters},
    {"GetConeAngles", stub_IDirectSound3DBuffer_GetConeAngles},
    {"GetConeOrientation", stub_IDirectSound3DBuffer_GetConeOrientation},
    {"GetConeOutsideVolume", stub_IDirectSound3DBuffer_GetConeOutsideVolume},
    {"GetMaxDistance", stub_IDirectSound3DBuffer_GetMaxDistance},
    {"GetMinDistance", stub_IDirectSound3DBuffer_GetMinDistance},
    {"GetMode", stub_IDirectSound3DBuffer_GetMode},
    {"GetPosition", stub_IDirectSound3DBuffer_GetPosition},
    {"GetVelocity", stub_IDirectSound3DBuffer_GetVelocity},
    {"SetAllParameters", stub_IDirectSound3DBuffer_SetAllParameters},
    {"SetConeAngles", stub_IDirectSound3DBuffer_SetConeAngles},
    {"SetConeOrientation", stub_IDirectSound3DBuffer_SetConeOrientation},
    {"SetConeOutsideVolume", stub_IDirectSound3DBuffer_SetConeOutsideVolume},
    {"SetMaxDistance", stub_IDirectSound3DBuffer_SetMaxDistance},
    {"SetMinDistance", stub_IDirectSound3DBuffer_SetMinDistance},
    {"SetMode", stub_IDirectSound3DBuffer_SetMode},
    {"SetPosition", stub_IDirectSound3DBuffer_SetPosition},
    {"SetVelocity", stub_IDirectSound3DBuffer_SetVelocity},
};
const int gen_stubs_IDirectSound3DBuffer_count = 21;
const int gen_stubs_IDirectSound3DBuffer_nargs[] = {2, 0, 0, 1, 2, 1, 1, 1, 1, 1, 1, 1, 2, 3, 4, 2, 2, 2, 2, 4, 4};

