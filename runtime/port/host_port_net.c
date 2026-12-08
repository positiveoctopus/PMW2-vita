/* Réseau de la couche portable : hors ligne. WSAStartup répond « système réseau non
 * prêt », les sockets ne s'ouvrent pas ; les petites fonctions de conversion d'octets
 * sont exactes. Le jeu traite cela comme une absence de réseau (mode en ligne indisponible). */
#include "host_port.h"

#define S(p) ((char *)G2H(p))
#define WSASYSNOTREADY_ 10091u
static uint32_t s_wsa_error = WSASYSNOTREADY_;

const char *host_ws2_ordinal_name(uint32_t ord) {
    switch (ord) {
    case 1: return "accept"; case 2: return "bind"; case 3: return "closesocket"; case 4: return "connect";
    case 5: return "getpeername"; case 6: return "getsockname"; case 7: return "getsockopt";
    case 8: return "htonl"; case 9: return "htons"; case 10: return "ioctlsocket"; case 11: return "inet_addr";
    case 12: return "inet_ntoa"; case 13: return "listen"; case 14: return "ntohl"; case 15: return "ntohs";
    case 16: return "recv"; case 17: return "recvfrom"; case 18: return "select"; case 19: return "send";
    case 20: return "sendto"; case 21: return "setsockopt"; case 22: return "shutdown"; case 23: return "socket";
    case 51: return "gethostbyaddr"; case 52: return "gethostbyname"; case 57: return "gethostname";
    case 101: return "WSAAsyncSelect"; case 103: return "WSAAsyncGetHostByName";
    case 108: return "WSACancelAsyncRequest"; case 111: return "WSAGetLastError"; case 112: return "WSASetLastError";
    case 115: return "WSAStartup"; case 116: return "WSACleanup"; case 151: return "__WSAFDIsSet";
    default: return NULL;
    }
}

static uint32_t bswap32(uint32_t v) { return v >> 24 | (v >> 8 & 0xFF00u) | (v << 8 & 0xFF0000u) | v << 24; }

static void w_WSAStartup(void) {
    host_log("  WSAStartup(version 0x%X) -> réseau indisponible (hors ligne)", ARG(0));
    STDCALL_RET(2, WSASYSNOTREADY_);
}
static void w_WSACleanup(void) { STDCALL_RET(0, 0); }
static void w_WSAGetLastError(void) { STDCALL_RET(0, s_wsa_error); }
static void w_WSASetLastError(void) { s_wsa_error = ARG(0); STDCALL_RET(1, 0); }
static void w_htonl(void) { STDCALL_RET(1, bswap32(ARG(0))); }
static void w_ntohl(void) { STDCALL_RET(1, bswap32(ARG(0))); }
static void w_htons(void) { uint32_t v = ARG(0) & 0xFFFFu; STDCALL_RET(1, (v >> 8 | v << 8) & 0xFFFFu); }
static void w_ntohs(void) { uint32_t v = ARG(0) & 0xFFFFu; STDCALL_RET(1, (v >> 8 | v << 8) & 0xFFFFu); }
static void w_inet_addr(void) {
    unsigned a, b, c, d;
    if (sscanf(S(ARG(0)), "%u.%u.%u.%u", &a, &b, &c, &d) != 4) { STDCALL_RET(1, 0xFFFFFFFFu); return; }
    STDCALL_RET(1, a | b << 8 | c << 16 | d << 24);
}
/* Tout ce qui ouvrirait une connexion échoue (SOCKET_ERROR / INVALID_SOCKET / NULL). */
#define FAIL(name, n, v) static void w_##name(void) { s_wsa_error = WSASYSNOTREADY_; STDCALL_RET(n, v); }
FAIL(socket, 3, 0xFFFFFFFFu) FAIL(gethostname, 2, 0xFFFFFFFFu) FAIL(gethostbyname, 1, 0) FAIL(gethostbyaddr, 3, 0)
FAIL(closesocket, 1, 0) FAIL(bind, 3, 0xFFFFFFFFu) FAIL(connect, 3, 0xFFFFFFFFu) FAIL(listen, 2, 0xFFFFFFFFu)
FAIL(accept, 3, 0xFFFFFFFFu) FAIL(select, 5, 0xFFFFFFFFu) FAIL(send, 4, 0xFFFFFFFFu) FAIL(recv, 4, 0xFFFFFFFFu)
FAIL(sendto, 6, 0xFFFFFFFFu) FAIL(recvfrom, 6, 0xFFFFFFFFu) FAIL(setsockopt, 5, 0xFFFFFFFFu)
FAIL(getsockopt, 5, 0xFFFFFFFFu) FAIL(ioctlsocket, 3, 0xFFFFFFFFu) FAIL(shutdown, 2, 0xFFFFFFFFu)
FAIL(getsockname, 3, 0xFFFFFFFFu) FAIL(getpeername, 3, 0xFFFFFFFFu) FAIL(WSAAsyncSelect, 4, 0xFFFFFFFFu)
FAIL(WSAAsyncGetHostByName, 5, 0) FAIL(WSACancelAsyncRequest, 1, 0xFFFFFFFFu)
static void w___WSAFDIsSet(void) { STDCALL_RET(2, 0); }
static void w_inet_ntoa(void) { STDCALL_RET(1, 0); }
/* iphlpapi */
static void w_GetIpAddrTable(void) { STDCALL_RET(3, 50u); }      /* ERROR_NOT_SUPPORTED */
static void w_GetAdaptersInfo(void) { STDCALL_RET(2, 50u); }

#define E(n) { #n, w_##n }
const HostShim host_port_net_shims[] = {
    E(WSAStartup), E(WSACleanup), E(WSAGetLastError), E(WSASetLastError), E(htonl), E(ntohl), E(htons), E(ntohs),
    E(inet_addr), E(inet_ntoa), E(socket), E(gethostname), E(gethostbyname), E(gethostbyaddr), E(closesocket),
    E(bind), E(connect), E(listen), E(accept), E(select), E(send), E(recv), E(sendto), E(recvfrom),
    E(setsockopt), E(getsockopt), E(ioctlsocket), E(shutdown), E(getsockname), E(getpeername),
    E(WSAAsyncSelect), E(WSAAsyncGetHostByName), E(WSACancelAsyncRequest), E(__WSAFDIsSet),
    E(GetIpAddrTable), E(GetAdaptersInfo),
};
#undef E
const size_t host_port_net_shim_count = sizeof host_port_net_shims / sizeof host_port_net_shims[0];
