#include "networks.h"

#include "crc32.h"
#include "udp.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_OSX
#include <net/if_media.h>
#endif
#endif

#define HIGHEST_NETWORK_PREFERENCE 127

// In order of preference.
typedef enum adapter_type {
	ADAPTER_UNKNOWN,
	ADAPTER_ETHERNET,
	ADAPTER_WIFI,
	ADAPTER_CELLULAR,
	ADAPTER_VPN
} adapter_type_t;

typedef struct adapter {
	unsigned int index;
	adapter_type_t type;
} adapter_t;

static uint16_t adapter_cost(adapter_type_t type) {
	switch (type) {
	case ADAPTER_ETHERNET:
		return 0;
	case ADAPTER_WIFI:
		return 10;
	case ADAPTER_CELLULAR:
		return 900;
	default:
		return 50;
	}
}

#ifdef _WIN32

static adapter_t find_adapter(socket_t sock, const addr_record_t *address) {
	(void)sock;
	adapter_t found = {0, ADAPTER_UNKNOWN};
	ULONG size = 16384;
	IP_ADAPTER_ADDRESSES *adapters = NULL;
	ULONG ret = ERROR_BUFFER_OVERFLOW;
	for (int attempt = 0; attempt < 3 && ret == ERROR_BUFFER_OVERFLOW; ++attempt) {
		free(adapters);
		adapters = malloc(size);
		if (!adapters)
			return found;
		ret = GetAdaptersAddresses(AF_UNSPEC,
		                           GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
		                               GAA_FLAG_SKIP_DNS_SERVER | GAA_FLAG_SKIP_FRIENDLY_NAME,
		                           NULL, adapters, &size);
	}
	if (ret == NO_ERROR) {
		for (IP_ADAPTER_ADDRESSES *it = adapters; it; it = it->Next) {
			for (IP_ADAPTER_UNICAST_ADDRESS *unicast = it->FirstUnicastAddress; unicast;
			     unicast = unicast->Next) {
				if (!addr_is_equal(unicast->Address.lpSockaddr,
				                   (const struct sockaddr *)&address->addr, false))
					continue;
				found.index = it->IfIndex ? it->IfIndex : it->Ipv6IfIndex;
				if (it->IfType == IF_TYPE_ETHERNET_CSMACD)
					found.type = ADAPTER_ETHERNET;
				else if (it->IfType == IF_TYPE_IEEE80211)
					found.type = ADAPTER_WIFI;
				else if (it->IfType == IF_TYPE_WWANPP || it->IfType == IF_TYPE_WWANPP2)
					found.type = ADAPTER_CELLULAR;
				free(adapters);
				return found;
			}
		}
	}
	free(adapters);
	return found;
}

#else

static bool has_prefix(const char *name, const char *prefix) {
	return strncmp(name, prefix, strlen(prefix)) == 0;
}

static adapter_type_t adapter_type(socket_t sock, const char *name) {
	(void)sock;
	static const char *const vpn[] = {"tun", "tap", "utun", "ipsec", "ppp", "wg"};
	for (size_t i = 0; i < sizeof(vpn) / sizeof(*vpn); ++i)
		if (has_prefix(name, vpn[i]))
			return ADAPTER_VPN;

#if defined(__APPLE__) && TARGET_OS_OSX
	struct ifmediareq media;
	memset(&media, 0, sizeof(media));
	snprintf(media.ifm_name, sizeof(media.ifm_name), "%s", name);
	if (ioctl(sock, SIOCGIFMEDIA, &media) == 0) {
		if (IFM_TYPE(media.ifm_current) == IFM_IEEE80211)
			return ADAPTER_WIFI;
		if (IFM_TYPE(media.ifm_current) == IFM_ETHER)
			return ADAPTER_ETHERNET;
	}
	return ADAPTER_UNKNOWN;
#elif defined(__APPLE__)
	if (has_prefix(name, "pdp_ip"))
		return ADAPTER_CELLULAR;
	return has_prefix(name, "en") ? ADAPTER_WIFI : ADAPTER_UNKNOWN;
#else
	static const char *const cellular[] = {"rmnet", "v4-rmnet", "ccmni", "v4-ccmni", "wwan", "wwp"};
	for (size_t i = 0; i < sizeof(cellular) / sizeof(*cellular); ++i)
		if (has_prefix(name, cellular[i]))
			return ADAPTER_CELLULAR;
	if (has_prefix(name, "wl"))
		return ADAPTER_WIFI;
#ifdef __linux__
	char path[64 + IF_NAMESIZE];
	snprintf(path, sizeof(path), "/sys/class/net/%s/wireless", name);
	if (access(path, F_OK) == 0)
		return ADAPTER_WIFI;
#endif
	return has_prefix(name, "e") ? ADAPTER_ETHERNET : ADAPTER_UNKNOWN;
#endif
}

static adapter_t find_adapter(socket_t sock, const addr_record_t *address) {
	adapter_t found = {0, ADAPTER_UNKNOWN};
#ifndef NO_IFADDRS
	struct ifaddrs *ifas;
	if (getifaddrs(&ifas))
		return found;
	for (struct ifaddrs *ifa = ifas; ifa; ifa = ifa->ifa_next) {
		if (ifa->ifa_addr &&
		    addr_is_equal(ifa->ifa_addr, (const struct sockaddr *)&address->addr, false)) {
			found.index = if_nametoindex(ifa->ifa_name);
			found.type = adapter_type(sock, ifa->ifa_name);
			break;
		}
	}
	freeifaddrs(ifas);
#else
	char buf[4096];
	struct ifconf ifc;
	memset(&ifc, 0, sizeof(ifc));
	ifc.ifc_len = sizeof(buf);
	ifc.ifc_buf = buf;
	if (ioctlsocket(sock, SIOCGIFCONF, &ifc))
		return found;
	int count = (int)(ifc.ifc_len / sizeof(struct ifreq));
	for (int i = 0; i < count; ++i) {
		struct ifreq *ifr = ifc.ifc_req + i;
		if (addr_is_equal(&ifr->ifr_addr, (const struct sockaddr *)&address->addr, false)) {
			found.index = if_nametoindex(ifr->ifr_name);
			found.type = adapter_type(sock, ifr->ifr_name);
			break;
		}
	}
#endif
	return found;
}

#endif

static uint32_t address_precedence(const addr_record_t *record) {
	if (record->addr.ss_family != AF_INET6)
		return 30;
	const uint8_t *b = (const uint8_t *)&((const struct sockaddr_in6 *)&record->addr)->sin6_addr;
	if (IN6_IS_ADDR_LOOPBACK((const struct in6_addr *)b))
		return 60;
	if ((b[0] & 0xfe) == 0xfc) // unique local
		return 50;
	if (b[0] == 0x20 && b[1] == 0x02) // 6to4
		return 20;
	if (b[0] == 0x20 && b[1] == 0x01 && b[2] == 0 && b[3] == 0) // Teredo
		return 10;
	return 40;
}

static uint32_t type_preference(ice_candidate_type_t type) {
	switch (type) {
	case ICE_CANDIDATE_TYPE_HOST:
		return ICE_CANDIDATE_PREF_HOST;
	case ICE_CANDIDATE_TYPE_PEER_REFLEXIVE:
		return ICE_CANDIDATE_PREF_PEER_REFLEXIVE;
	case ICE_CANDIDATE_TYPE_SERVER_REFLEXIVE:
		return ICE_CANDIDATE_PREF_SERVER_REFLEXIVE;
	default:
		return ICE_CANDIDATE_PREF_RELAYED;
	}
}

static void describe_candidate(const juice_agent_t *agent, ice_candidate_t *candidate,
                               const char *base) {
	candidate->priority = (type_preference(candidate->type) << 24) |
	                      ((uint32_t)candidate->network_preference << 16) |
	                      (address_precedence(&candidate->resolved) << 8) |
	                      (uint32_t)(256 - candidate->component);

	const char *type = candidate->type == ICE_CANDIDATE_TYPE_HOST      ? "host"
	                   : candidate->type == ICE_CANDIDATE_TYPE_RELAYED ? "relay"
	                                                                   : "srflx";
	const char *relay_protocol = candidate->type == ICE_CANDIDATE_TYPE_RELAYED ? "udp" : "";
	char text[512];
	int len = snprintf(text, sizeof(text), "%s%sudp%s%" PRIu64, type, base, relay_protocol,
	                   agent->ice_tiebreaker);
	snprintf(candidate->foundation, sizeof(candidate->foundation), "%" PRIu32,
	         CRC32(text, (size_t)len));
}

void agent_describe_host_candidates(juice_agent_t *agent) {
	adapter_t adapters[ICE_MAX_CANDIDATES_COUNT];
	const int count = agent->local.candidates_count;
	ice_candidate_t *const candidates = agent->local.candidates;

	socket_t sock = socket(AF_INET, SOCK_DGRAM, 0);
	for (int i = 0; i < count; ++i)
		adapters[i] = find_adapter(sock, &candidates[i].resolved);
	if (sock != INVALID_SOCKET)
		closesocket(sock);

	for (int i = 0; i < count; ++i) {
		const uint32_t precedence = address_precedence(&candidates[i].resolved);
		const bool v6 = candidates[i].resolved.addr.ss_family == AF_INET6;
		int id = 1, rank = 0;
		for (int j = 0; j < count; ++j) {
			if (j == i)
				continue;
			const bool other_v6 = candidates[j].resolved.addr.ss_family == AF_INET6;
			if (adapters[j].index != adapters[i].index ? adapters[j].index < adapters[i].index
			    : other_v6 != v6                       ? v6
			                                           : j < i)
				++id;
			const uint32_t other = address_precedence(&candidates[j].resolved);
			if (adapters[j].type != adapters[i].type ? adapters[j].type < adapters[i].type
			    : other != precedence                ? other > precedence
			                                         : j < i)
				++rank;
		}
		candidates[i].network_id = (uint16_t)id;
		candidates[i].network_cost = adapter_cost(adapters[i].type);
		candidates[i].network_preference = (uint8_t)(HIGHEST_NETWORK_PREFERENCE - rank);
	}
	for (int i = 0; i < count; ++i)
		describe_candidate(agent, candidates + i, candidates[i].hostname);
}

void agent_describe_mapped_candidate(juice_agent_t *agent, ice_candidate_t *candidate) {
	const ice_candidate_t *base = agent_find_base(agent, &candidate->resolved);
	if (!base)
		return;
	const ice_candidate_t *related = base;
	if (candidate->type == ICE_CANDIDATE_TYPE_RELAYED) {
		for (int i = 0; i < agent->local.candidates_count; ++i)
			if (agent->local.candidates[i].type == ICE_CANDIDATE_TYPE_SERVER_REFLEXIVE)
				related = agent->local.candidates + i;
	}
	candidate->network_id = base->network_id;
	candidate->network_cost = base->network_cost;
	candidate->network_preference = base->network_preference;
	snprintf(candidate->related_hostname, sizeof(candidate->related_hostname), "%s",
	         related->hostname);
	snprintf(candidate->related_service, sizeof(candidate->related_service), "%s",
	         related->service);
	describe_candidate(agent, candidate,
	                   candidate->type == ICE_CANDIDATE_TYPE_RELAYED ? candidate->hostname
	                                                                 : base->hostname);
}

static bool find_source(const addr_record_t *remote, addr_record_t *source) {
	socket_t sock = socket(remote->addr.ss_family, SOCK_DGRAM, 0);
	if (sock == INVALID_SOCKET)
		return false;
	bool found = connect(sock, (const struct sockaddr *)&remote->addr, remote->len) == 0 &&
	             udp_get_bound_addr(sock, source) == 0;
	closesocket(sock);
	return found;
}

static bool is_same_network(const addr_record_t *a, const addr_record_t *b) {
	if (a->addr.ss_family != b->addr.ss_family)
		return false;
	if (a->addr.ss_family == AF_INET6) // the source may be another address of the same prefix
		return memcmp(&((const struct sockaddr_in6 *)&a->addr)->sin6_addr,
		              &((const struct sockaddr_in6 *)&b->addr)->sin6_addr, 8) == 0;
	return addr_record_is_equal(a, b, false);
}

ice_candidate_t *agent_find_base(juice_agent_t *agent, const addr_record_t *remote) {
	addr_record_t source;
	const bool routed = find_source(remote, &source);
	ice_candidate_t *same_family = NULL;
	ice_candidate_t *any = NULL;
	for (int i = 0; i < agent->local.candidates_count; ++i) {
		ice_candidate_t *candidate = agent->local.candidates + i;
		if (candidate->type != ICE_CANDIDATE_TYPE_HOST)
			continue;
		if (routed && is_same_network(&candidate->resolved, &source))
			return candidate;
		if (!same_family && candidate->resolved.addr.ss_family == remote->addr.ss_family)
			same_family = candidate;
		if (!any)
			any = candidate;
	}
	return same_family ? same_family : any;
}
