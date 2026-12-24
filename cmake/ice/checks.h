#ifndef PERLIN_ICE_CHECKS_H
#define PERLIN_ICE_CHECKS_H

#include "agent.h"

// Appends the attributes of a connectivity check at `pos`. Returns their size, or 0 without room.
size_t stun_write_check_attributes(uint8_t *pos, const uint8_t *end, const stun_message_t *msg);

// Fills in what a check says about the route it leaves from and remembers the check for its answer.
void agent_prepare_check(juice_agent_t *agent, agent_stun_entry_t *entry, stun_message_t *msg);

// One check at a time leaves the machine. Moves the check to its turn and returns true if it must wait.
bool agent_wait_for_turn(juice_agent_t *agent, agent_stun_entry_t *entry, timestamp_t now);
bool agent_may_repeat_check(const agent_stun_entry_t *entry, timestamp_t now);
timediff_t agent_repeat_delay(const juice_agent_t *agent);

// Time from now to the next check of a route that works.
timediff_t agent_keepalive_delay(const agent_stun_entry_t *entry, timestamp_t now);

// Checks its route at once, because the peer just did.
void agent_trigger_check(juice_agent_t *agent, agent_stun_entry_t *entry);

// Takes over the description of the peer, whose checks may have arrived first.
void agent_set_remote(juice_agent_t *agent, const ice_description_t *remote);

// Uses the candidate for the route that is already checked, if there is one to its address.
bool agent_adopt_candidate(juice_agent_t *agent, const ice_candidate_t *local, ice_candidate_t *remote);

bool agent_is_check_of_entry(const agent_stun_entry_t *entry, const uint8_t *transaction_id);
void agent_count_answer(agent_stun_entry_t *entry, const uint8_t *transaction_id);

// Keeps datagrams that overtake the answer to our check until the connection is up.
bool agent_hold_early_datagram(juice_agent_t *agent, const char *data, size_t size);
void agent_deliver_early_datagrams(juice_agent_t *agent);

#endif
