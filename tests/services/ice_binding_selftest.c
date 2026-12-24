#include "agent.h"
#include <stdio.h>

int main(void) {
    static juice_agent_t agent;
    agent.entries_count = 1;
    agent_stun_entry_t* entry = &agent.entries[0];
    entry->type = AGENT_STUN_ENTRY_TYPE_CHECK;
    entry->state = AGENT_STUN_ENTRY_STATE_SUCCEEDED_KEEPALIVE;
    entry->pair = &agent.candidate_pairs[0];
    agent.selected_pair = entry->pair;
    entry->pair->state = ICE_CANDIDATE_PAIR_STATE_SUCCEEDED;
    entry->pair->nominated = true;
    entry->pair->consent_expiry = 12345;
    // The answers below have the transaction of this check, which is all zeros.
    entry->sent_checks[0].waiting = true;
    entry->checks_sent = 1;
    stun_message_t msg = {0};
    msg.msg_method = STUN_METHOD_BINDING;
    msg.msg_class = STUN_CLASS_RESP_ERROR;
    msg.error_code = 401;
    addr_record_t src = {0};
    // A burst of unprotected 401s may precede or follow the legitimate reply.
    // None of them should refresh consent or tear down the nominated route.
    for (int i = 0; i < 8; ++i)
        if (agent_dispatch_stun(&agent, NULL, 0, &msg, &src, NULL) >= 0)
            return 1;
    if (entry->pair->state != ICE_CANDIDATE_PAIR_STATE_SUCCEEDED ||
        entry->state != AGENT_STUN_ENTRY_STATE_SUCCEEDED_KEEPALIVE || entry->pair->consent_expiry != 12345)
        return 1;
    // A different terminal error still reaches the normal failure path.
    msg.error_code = 500;
    agent_dispatch_stun(&agent, NULL, 0, &msg, &src, NULL);
    if (entry->pair->state != ICE_CANDIDATE_PAIR_STATE_FAILED)
        return 2;
    puts("ICE binding response checks passed");
    return 0;
}
