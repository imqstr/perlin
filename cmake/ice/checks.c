#include "checks.h"

#include "networks.h"

#include <string.h>

#define FAST_CHECKS 3
#define CONVERGED_ANSWERS 5
#define CONNECTED_PACING_TIME 480    // msecs, for the other routes once one works
#define CHECK_TIMEOUT 15000          // msecs without an answer
#define CONVERGING_CHECK_PERIOD 1000 // msecs
#define STABLE_CHECK_PERIOD 2500     // msecs

static bool write_attr(uint8_t **pos, const uint8_t *end, uint16_t type, const void *value,
                       size_t size) {
	int len = stun_write_attr(*pos, (size_t)(end - *pos), type, value, size);
	if (len <= 0)
		return false;
	*pos += len;
	return true;
}

static void to_network_order(uint64_t value, uint8_t out[8]) {
	for (int i = 0; i < 8; ++i)
		out[i] = (uint8_t)(value >> (56 - 8 * i));
}

size_t stun_write_check_attributes(uint8_t *pos, const uint8_t *end, const stun_message_t *msg) {
	const uint8_t *begin = pos;
	const bool controlling = msg->ice_controlling != 0;
	uint8_t tiebreaker[8];
	to_network_order(controlling ? msg->ice_controlling : msg->ice_controlled, tiebreaker);
	const uint32_t network = htonl(msg->network_info);
	const uint32_t priority = htonl(msg->priority);
	const bool written =
	    write_attr(&pos, end, STUN_ATTR_USERNAME, msg->credentials.username,
	               strlen(msg->credentials.username)) &&
	    write_attr(&pos, end, STUN_ATTR_NETWORK_INFO, &network, sizeof(network)) &&
	    write_attr(&pos, end, controlling ? STUN_ATTR_ICE_CONTROLLING : STUN_ATTR_ICE_CONTROLLED,
	               tiebreaker, sizeof(tiebreaker)) &&
	    (!msg->use_candidate || write_attr(&pos, end, STUN_ATTR_USE_CANDIDATE, NULL, 0)) &&
	    write_attr(&pos, end, STUN_ATTR_PRIORITY, &priority, sizeof(priority));
	return written ? (size_t)(pos - begin) : 0;
}

static bool nominates(const juice_agent_t *agent, const agent_stun_entry_t *entry) {
	if (agent->mode != AGENT_MODE_CONTROLLING || !entry->pair)
		return false;
	if (entry->pair == agent->selected_pair)
		return true;
	return !agent->remote.ice_lite &&
	       (!agent->selected_pair || entry->pair->priority > agent->selected_pair->priority);
}

void agent_prepare_check(juice_agent_t *agent, agent_stun_entry_t *entry, stun_message_t *msg) {
	if (!entry->base)
		entry->base = entry->pair && entry->pair->local && entry->relay_entry
		                  ? entry->pair->local
		                  : agent_find_base(agent, &entry->record);
	if (entry->base) {
		msg->network_info =
		    ((uint32_t)entry->base->network_id << 16) | entry->base->network_cost;
		msg->priority = ((uint32_t)ICE_CANDIDATE_PREF_PEER_REFLEXIVE << 24) |
		                (entry->base->priority & 0x00FFFFFF);
	}
	msg->use_candidate = nominates(agent, entry);

	agent_sent_check_t *sent = entry->sent_checks + entry->checks_sent % CHECK_HISTORY_COUNT;
	memcpy(sent->transaction_id, msg->transaction_id, STUN_TRANSACTION_ID_SIZE);
	sent->waiting = true;
	sent->nominates = msg->use_candidate;
	++entry->checks_sent;
	++entry->checks_unanswered;
	entry->last_check = current_timestamp();
	agent->last_check = entry->last_check;
}

bool agent_wait_for_turn(juice_agent_t *agent, agent_stun_entry_t *entry, timestamp_t now) {
	if (entry->type != AGENT_STUN_ENTRY_TYPE_CHECK || entry->next_transmission > now ||
	    now - agent->last_check >= STUN_PACING_TIME)
		return false;
	entry->next_transmission = agent->last_check + STUN_PACING_TIME;
	return true;
}

bool agent_may_repeat_check(const agent_stun_entry_t *entry, timestamp_t now) {
	return now - entry->checks_started < CHECK_TIMEOUT;
}

timediff_t agent_repeat_delay(const juice_agent_t *agent) {
	int pending = 0;
	for (int i = 0; i < agent->entries_count; ++i)
		if (agent->entries[i].type == AGENT_STUN_ENTRY_TYPE_CHECK &&
		    agent->entries[i].state == AGENT_STUN_ENTRY_STATE_PENDING)
			++pending;
	return (agent->selected_pair ? CONNECTED_PACING_TIME : STUN_PACING_TIME) *
	       (pending > 1 ? pending : 1);
}

timediff_t agent_keepalive_delay(const agent_stun_entry_t *entry, timestamp_t now) {
	timediff_t period = STABLE_CHECK_PERIOD;
	if (entry->checks_sent < FAST_CHECKS)
		period = STUN_PACING_TIME;
	else if (entry->checks_answered < CONVERGED_ANSWERS || entry->checks_unanswered > 1)
		period = CONVERGING_CHECK_PERIOD;
	const timediff_t delay = entry->last_check + period - now;
	return delay > 0 ? delay : 0;
}

void agent_trigger_check(juice_agent_t *agent, agent_stun_entry_t *entry) {
	if (entry->state != AGENT_STUN_ENTRY_STATE_PENDING ||
	    entry->pair->state != ICE_CANDIDATE_PAIR_STATE_PENDING) {
		entry->pair->state = ICE_CANDIDATE_PAIR_STATE_PENDING;
		entry->state = AGENT_STUN_ENTRY_STATE_PENDING;
		agent_arm_transmission(agent, entry, 0);
		return;
	}
	const timestamp_t now = current_timestamp();
	if (entry->next_transmission > now)
		entry->next_transmission = now;
}

void agent_set_remote(juice_agent_t *agent, const ice_description_t *remote) {
	const ice_description_t before = agent->remote;
	agent->remote = *remote;
	for (int i = 0; i < agent->candidate_pairs_count; ++i) {
		ice_candidate_pair_t *pair = agent->candidate_pairs + i;
		ice_candidate_t known = before.candidates[pair->remote - agent->remote.candidates];
		ice_candidate_t *same = ice_find_candidate_from_addr(&agent->remote, &known.resolved,
		                                                     ICE_CANDIDATE_TYPE_UNKNOWN);
		if (!same && ice_add_candidate(&known, &agent->remote) == 0)
			same = agent->remote.candidates + agent->remote.candidates_count - 1;
		if (same)
			pair->remote = same;
	}
}

bool agent_adopt_candidate(juice_agent_t *agent, const ice_candidate_t *local, ice_candidate_t *remote) {
	for (int i = 0; i < agent->entries_count; ++i) {
		agent_stun_entry_t *entry = agent->entries + i;
		if (entry->type != AGENT_STUN_ENTRY_TYPE_CHECK || !entry->pair ||
		    (local ? !entry->relay_entry || entry->pair->local != local : entry->relay_entry != NULL) ||
		    !addr_record_is_equal(&entry->record, &remote->resolved, true))
			continue;
		entry->pair->remote = remote;
		ice_update_candidate_pair(entry->pair, agent->mode == AGENT_MODE_CONTROLLING);
		agent_update_ordered_pairs(agent);
		return true;
	}
	return false;
}

static const agent_sent_check_t *find_check(const agent_stun_entry_t *entry,
                                            const uint8_t *transaction_id) {
	for (int i = 0; i < CHECK_HISTORY_COUNT; ++i) {
		const agent_sent_check_t *sent = entry->sent_checks + i;
		if (sent->waiting &&
		    memcmp(sent->transaction_id, transaction_id, STUN_TRANSACTION_ID_SIZE) == 0)
			return sent;
	}
	return NULL;
}

bool agent_is_check_of_entry(const agent_stun_entry_t *entry, const uint8_t *transaction_id) {
	return find_check(entry, transaction_id) != NULL;
}

void agent_count_answer(agent_stun_entry_t *entry, const uint8_t *transaction_id) {
	const agent_sent_check_t *sent = find_check(entry, transaction_id);
	if (!sent)
		return;
	entry->sent_checks[sent - entry->sent_checks].waiting = false;
	entry->nomination_answered |= sent->nominates;
	entry->checks_unanswered = 0;
	++entry->checks_answered;
}

bool agent_hold_early_datagram(juice_agent_t *agent, const char *data, size_t size) {
	if (agent->state != JUICE_STATE_CONNECTING)
		return false;
	if (agent->early_count < EARLY_DATAGRAM_COUNT && size <= EARLY_DATAGRAM_SIZE) {
		memcpy(agent->early[agent->early_count].data, data, size);
		agent->early[agent->early_count].size = size;
		++agent->early_count;
	}
	return true;
}

void agent_deliver_early_datagrams(juice_agent_t *agent) {
	const int count = agent->early_count;
	agent->early_count = 0;
	for (int i = 0; agent->config.cb_recv && i < count; ++i)
		agent->config.cb_recv(agent, agent->early[i].data, agent->early[i].size,
		                      agent->config.user_ptr);
}
