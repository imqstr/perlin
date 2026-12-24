#ifndef PERLIN_ICE_NETWORKS_H
#define PERLIN_ICE_NETWORKS_H

#include "agent.h"

// Numbers the networks of the host candidates and gives each one its cost, priority and foundation.
void agent_describe_host_candidates(juice_agent_t *agent);

// Same for a candidate that a server reported, which belongs to the network that reaches this server.
void agent_describe_mapped_candidate(juice_agent_t *agent, ice_candidate_t *candidate);

// The host candidate that datagrams to this address leave from. NULL without host candidates.
ice_candidate_t *agent_find_base(juice_agent_t *agent, const addr_record_t *remote);

#endif
