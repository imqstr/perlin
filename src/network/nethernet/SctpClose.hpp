#pragma once
#include <usrsctp.h>

namespace perlin::nethernet {
    // The game ends an association like this, without waiting for the peer.
    inline void AbortAssociation(struct socket* socket) {
        const char reason[] = "Close called";
        struct sctp_sndinfo info = {};
        info.snd_flags = SCTP_ABORT;
        usrsctp_sendv(socket, reason, sizeof(reason) - 1, nullptr, 0, &info, sizeof(info), SCTP_SENDV_SNDINFO,
                      0);
    }

    inline bool AllAcknowledged(struct socket* socket) {
        struct sctp_status status = {};
        socklen_t size = sizeof(status);
        return usrsctp_getsockopt(socket, IPPROTO_SCTP, SCTP_STATUS, &status, &size) != 0 ||
               status.sstat_unackdata == 0;
    }
}
