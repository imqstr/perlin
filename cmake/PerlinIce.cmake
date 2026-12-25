include_guard(GLOBAL)

# The real client negotiates with another ICE, DTLS and certificate code. These functions change the
# pinned libraries (libdatachannel 0.23.2 with libjuice 1.6.1) so that a server sees the same
# behaviour. Every change names the text that it replaces, and configuring fails when it is gone.

function(perlin_replace_once variable old new)
    string(FIND "${${variable}}" "${old}" first)
    string(FIND "${${variable}}" "${old}" last REVERSE)
    if(first EQUAL -1 OR NOT first EQUAL last)
        message(FATAL_ERROR "Review this change for the revision of the library, the text is not there exactly once:\n${old}")
    endif()
    string(REPLACE "${old}" "${new}" updated "${${variable}}")
    set(${variable} "${updated}" PARENT_SCOPE)
endfunction()

# Replaces the text from the first `begin` up to the next `end`, which stays.
function(perlin_replace_until variable begin end new)
    string(FIND "${${variable}}" "${begin}" from)
    if(from EQUAL -1)
        message(FATAL_ERROR "Review this change for the revision of the library, the text is not there:\n${begin}")
    endif()
    string(SUBSTRING "${${variable}}" 0 ${from} before)
    string(SUBSTRING "${${variable}}" ${from} -1 rest)
    string(FIND "${rest}" "${end}" length)
    if(length EQUAL -1)
        message(FATAL_ERROR "Review this change for the revision of the library, the text is not there:\n${end}")
    endif()
    string(SUBSTRING "${rest}" ${length} -1 after)
    set(${variable} "${before}${new}${after}" PARENT_SCOPE)
endfunction()

function(perlin_patch_stun_header variable)
    set(code "${${variable}}")
    perlin_replace_once(code "	STUN_ATTR_ICE_CONTROLLING = 0x802A,"
        "	STUN_ATTR_ICE_CONTROLLING = 0x802A,\n	STUN_ATTR_NETWORK_INFO = 0xC057,")
    perlin_replace_once(code "	bool use_candidate;\n" "	bool use_candidate;\n	uint32_t network_info;\n")
    set(${variable} "${code}" PARENT_SCOPE)
endfunction()

# Connectivity checks carry the network of the route, their attributes have a fixed order, and no
# message names the library.
function(perlin_patch_stun_source variable)
    set(code "${${variable}}")
    perlin_replace_once(code "#include \"stun.h\"" "#include \"stun.h\"\n#include \"checks.h\"")
    perlin_replace_until(code "	if (msg->priority) {" "	if (msg->channel_number) {" [=[
	const bool check = msg->ice_controlling || msg->ice_controlled;
	if (check) {
		len = stun_write_check_attributes(pos, end, msg);
		if (len <= 0)
			goto overflow;
		pos += len;
	}
]=])
    perlin_replace_until(code "	const char *software = " "	if (msg->msg_class == STUN_CLASS_REQUEST) {" "")
    perlin_replace_once(code "	if (msg->msg_class == STUN_CLASS_REQUEST) {\n		if (msg->credentials.enable_userhash) {"
        "	if (msg->msg_class == STUN_CLASS_REQUEST && !check) {\n		if (msg->credentials.enable_userhash) {")
    set(${variable} "${code}" PARENT_SCOPE)
endfunction()

function(perlin_patch_ice_header variable)
    set(code "${${variable}}")
    perlin_replace_once(code "#define ICE_CANDIDATE_PREF_RELAYED 0" "#define ICE_CANDIDATE_PREF_RELAYED 2")
    perlin_replace_once(code "	char service[32 + 1];\n" [=[
	char service[32 + 1];
	char related_hostname[256 + 1]; // empty for host candidates
	char related_service[32 + 1];
	uint16_t network_id; // from 1, 0 for candidates of the peer
	uint16_t network_cost;
	uint8_t network_preference;
]=])
    set(${variable} "${code}" PARENT_SCOPE)
endfunction()

function(perlin_patch_ice_source variable)
    set(code "${${variable}}")
    perlin_replace_once(code "juice_random_str64(description->ice_pwd, 22 + 1);"
        "juice_random_str64(description->ice_pwd, 24 + 1);")
    perlin_replace_once(code "	const char *suffix = NULL;\n" "")
    perlin_replace_once(code "		type = \"srflx\";\n		suffix = \"raddr 0.0.0.0 rport 0\"; // This is needed for compatibility with Firefox\n"
        "		type = \"srflx\";\n")
    perlin_replace_once(code "		type = \"relay\";\n		suffix = \"raddr 0.0.0.0 rport 0\"; // This is needed for compatibility with Firefox\n"
        "		type = \"relay\";\n")
    perlin_replace_until(code "	return snprintf(buffer, size, \"a=candidate:%s %u UDP" "}" [=[
	char related[320] = "";
	if (*candidate->related_hostname)
		snprintf(related, sizeof(related), " raddr %s rport %s", candidate->related_hostname,
		         candidate->related_service);
	else if (candidate->type != ICE_CANDIDATE_TYPE_HOST)
		snprintf(related, sizeof(related), " raddr 0.0.0.0 rport 0");
	char network[48] = "";
	if (candidate->network_id && candidate->network_cost)
		snprintf(network, sizeof(network), " network-id %u network-cost %u",
		         (unsigned int)candidate->network_id, (unsigned int)candidate->network_cost);
	else if (candidate->network_id)
		snprintf(network, sizeof(network), " network-id %u", (unsigned int)candidate->network_id);
	return snprintf(buffer, size, "a=candidate:%s %u udp %u %s %s typ %s%s generation 0%s",
	                candidate->foundation, candidate->component, candidate->priority,
	                candidate->hostname, candidate->service, type, related, network);
]=])
    set(${variable} "${code}" PARENT_SCOPE)
endfunction()

function(perlin_patch_agent_header variable)
    set(code "${${variable}}")
    perlin_replace_once(code "#define STUN_PACING_TIME 50 // msecs" "#define STUN_PACING_TIME 48 // msecs")
    perlin_replace_once(code "typedef struct agent_stun_entry {" [=[
#define CHECK_HISTORY_COUNT 64
#define EARLY_DATAGRAM_COUNT 4
#define EARLY_DATAGRAM_SIZE 1500

typedef struct agent_sent_check {
	uint8_t transaction_id[STUN_TRANSACTION_ID_SIZE];
	bool waiting;
	bool nominates;
} agent_sent_check_t;

typedef struct agent_stun_entry {]=])
    perlin_replace_once(code "	struct agent_stun_entry *relay_entry;\n" [=[
	struct agent_stun_entry *relay_entry;

	// Checks
	ice_candidate_t *base;
	agent_sent_check_t sent_checks[CHECK_HISTORY_COUNT];
	unsigned int checks_sent;
	unsigned int checks_answered;
	unsigned int checks_unanswered; // since the last answer
	timestamp_t checks_started;
	timestamp_t last_check;
	bool nomination_answered;
]=])
    perlin_replace_once(code "	bool gathering_done;\n" [=[
	bool gathering_done;
	timestamp_t last_check;

	struct {
		char data[EARLY_DATAGRAM_SIZE];
		size_t size;
	} early[EARLY_DATAGRAM_COUNT];
	int early_count;
]=])
    set(${variable} "${code}" PARENT_SCOPE)
endfunction()

function(perlin_patch_agent_source variable)
    set(code "${${variable}}")
    perlin_replace_once(code "#include \"agent.h\"" "#include \"agent.h\"\n#include \"checks.h\"\n#include \"networks.h\"")

    # A featured server can send both a successful check and unsigned 401 replies for the same
    # transaction. Require integrity on peer binding challenges before they can invalidate a
    # candidate. TURN authentication, signed errors and consent expiration stay as they are.
    set(check "msg->msg_class == STUN_CLASS_REQUEST || msg->msg_class == STUN_CLASS_RESP_SUCCESS")
    perlin_replace_once(code "${check}"
        "${check} || (msg->msg_class == STUN_CLASS_RESP_ERROR && msg->error_code == 401)")

    # Candidates
    perlin_replace_once(code "	ice_sort_candidates(&agent->local);\n"
        "	agent_describe_host_candidates(agent);\n	ice_sort_candidates(&agent->local);\n")
    perlin_replace_once(code "	                                 family == AF_INET6 ? ICE_CANDIDATE_TYPE_UNKNOWN : type)) {"
        "	                                 ICE_CANDIDATE_TYPE_UNKNOWN)) {")
    perlin_replace_once(code "	int family = record->addr.ss_family;\n	if (ice_find_candidate_from_addr(&agent->local"
        "	if (ice_find_candidate_from_addr(&agent->local")
    perlin_replace_once(code "		JLOG_ERROR(\"Failed to create relayed candidate\");\n		return -1;\n	}\n"
        "		JLOG_ERROR(\"Failed to create relayed candidate\");\n		return -1;\n	}\n	agent_describe_mapped_candidate(agent, &candidate);\n")
    perlin_replace_once(code "	if (candidate.type == ICE_CANDIDATE_TYPE_PEER_REFLEXIVE &&"
        "	agent_describe_mapped_candidate(agent, &candidate);\n	if (candidate.type == ICE_CANDIDATE_TYPE_PEER_REFLEXIVE &&")

    # The peer often checks our route before its answer arrives. Both name the same route.
    perlin_replace_once(code "	agent->remote = remote;\n" "	agent_set_remote(agent, &remote);\n")
    perlin_replace_once(code "	bool is_controlling = agent->mode == AGENT_MODE_CONTROLLING;\n	if (ice_create_candidate_pair("
        "	if (agent_adopt_candidate(agent, local, remote))\n		return 0;\n	bool is_controlling = agent->mode == AGENT_MODE_CONTROLLING;\n	if (ice_create_candidate_pair(")

    # A route is checked every 48 ms, always with a new transaction, until it answers or 15 s passed.
    perlin_replace_once(code "			if (entry->next_transmission > now)\n				continue;\n\n			if (entry->retransmissions >= 0) {" [=[
			const bool check = entry->type == AGENT_STUN_ENTRY_TYPE_CHECK;
			if (agent_wait_for_turn(agent, entry, now) || entry->next_transmission > now)
				continue;

			if (check ? agent_may_repeat_check(entry, now) : entry->retransmissions >= 0) {]=])
    perlin_replace_once(code "				if (ret >= 0) {\n					--entry->retransmissions;" [=[
				if (ret >= 0 && check) {
					entry->transaction_id_expired = true;
					entry->next_transmission = now + agent_repeat_delay(agent);
					continue;
				}
				if (ret >= 0) {
					--entry->retransmissions;]=])
    perlin_replace_once(code "		entry->retransmission_timeout = MIN_STUN_RETRANSMISSION_TIMEOUT;\n"
        "		entry->retransmission_timeout = MIN_STUN_RETRANSMISSION_TIMEOUT;\n		entry->checks_started = entry->next_transmission;\n")
    perlin_replace_once(code [=[
			pair->state = ICE_CANDIDATE_PAIR_STATE_PENDING;
			entry->state = AGENT_STUN_ENTRY_STATE_PENDING;
			agent_arm_transmission(agent, entry, STUN_PACING_TIME);
]=] "			agent_trigger_check(agent, entry);\n")
    perlin_replace_once(code "		if (memcmp(transaction_id, entry->transaction_id, STUN_TRANSACTION_ID_SIZE) == 0) {" [=[
		if (entry->type == AGENT_STUN_ENTRY_TYPE_CHECK
		        ? agent_is_check_of_entry(entry, transaction_id)
		        : memcmp(transaction_id, entry->transaction_id, STUN_TRANSACTION_ID_SIZE) == 0) {]=])

    # A working route is checked three times quickly, then every second, then every 2.5 seconds.
    perlin_replace_until(code "		period = MIN_CONSENT_CHECK_PERIOD +" "#endif"
        "		period = agent_keepalive_delay(entry, current_timestamp());\n")

    # Checks nominate their route from the first one on, unless the peer only answers (ICE lite).
    perlin_replace_until(code "			// RFC 8445 7.1.1. PRIORITY\n" "			entry->mode = agent->mode; // save current mode"
        "			agent_prepare_check(agent, entry, &msg);\n\n")
    perlin_replace_once(code "			if (pair->state != ICE_CANDIDATE_PAIR_STATE_SUCCEEDED) {\n				// 7.2.5.2.1. Non-Symmetric"
        "			agent_count_answer(entry, msg->transaction_id);\n\n			if (pair->state != ICE_CANDIDATE_PAIR_STATE_SUCCEEDED) {\n				// 7.2.5.2.1. Non-Symmetric")
    perlin_replace_once(code "			if (pair->nomination_requested) {\n"
        "			if (pair->nomination_requested &&\n			    (agent->mode != AGENT_MODE_CONTROLLING || entry->nomination_answered)) {\n")
    perlin_replace_once(code "						if (entry->pair && entry->pair == selected_pair) {\n							entry->state =\n" [=[
						if (entry->pair && entry->pair == selected_pair && entry->nomination_answered) {
							selected_pair->nominated = true;
							*next_timestamp = now;
							break;
						}
						if (entry->pair && entry->pair == selected_pair) {
							entry->state =
]=])

    # The peer may start DTLS as soon as it answered our first check.
    perlin_replace_once(code "		JLOG_DEBUG(\"Received application datagram\");\n"
        "		JLOG_DEBUG(\"Received application datagram\");\n		if (agent_hold_early_datagram(agent, buf, len))\n			return 0;\n")
    perlin_replace_once(code "			agent->config.cb_state_changed(agent, state, agent->config.user_ptr);\n"
        "			agent->config.cb_state_changed(agent, state, agent->config.user_ptr);\n		if (state == JUICE_STATE_CONNECTED)\n			agent_deliver_early_datagrams(agent);\n")
    set(${variable} "${code}" PARENT_SCOPE)
endfunction()

# Writes the changed sources of libjuice and the ones of cmake/ice next to each other.
function(perlin_write_ice_sources source_dir output_dir)
    file(GLOB files "${source_dir}/*.c" "${source_dir}/*.h" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/ice/*.[ch]")
    foreach(file IN LISTS files)
        get_filename_component(name "${file}" NAME)
        file(READ "${file}" code)
        string(REPLACE "\r\n" "\n" code "${code}")
        if(name STREQUAL "stun.h")
            perlin_patch_stun_header(code)
        elseif(name STREQUAL "stun.c")
            perlin_patch_stun_source(code)
        elseif(name STREQUAL "ice.h")
            perlin_patch_ice_header(code)
        elseif(name STREQUAL "ice.c")
            perlin_patch_ice_source(code)
        elseif(name STREQUAL "agent.h")
            perlin_patch_agent_header(code)
        elseif(name STREQUAL "agent.c")
            perlin_patch_agent_source(code)
        endif()
        file(CONFIGURE OUTPUT "${output_dir}/${name}" CONTENT "${code}" @ONLY)
        if(NOT CMAKE_SCRIPT_MODE_FILE)
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
        endif()
    endforeach()
endfunction()

function(perlin_configure_ice)
    if(NOT TARGET juice-static)
        return()
    endif()
    get_target_property(root juice-static SOURCE_DIR)
    get_target_property(sources juice-static SOURCES)
    set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated/ice")
    perlin_write_ice_sources("${root}/src" "${generated}")
    set(agent "${root}/src/agent.c")
    if(NOT agent IN_LIST sources)
        message(FATAL_ERROR "Review the sources of this libjuice revision")
    endif()
    string(REPLACE "${root}/src/" "${generated}/" sources "${sources}")
    set_property(TARGET juice-static PROPERTY SOURCES
        "${sources};${generated}/checks.c;${generated}/networks.c")
    if(WIN32)
        target_link_libraries(juice-static PRIVATE iphlpapi)
    endif()
endfunction()

# The hellos, the choice of the cipher and the key exchange of OpenSSL depend on these settings.
function(perlin_patch_dtls_source variable)
    set(code "${${variable}}")
    perlin_replace_once(code "SSL_CTX_set_min_proto_version(mCtx, DTLS1_VERSION);"
        "SSL_CTX_set_min_proto_version(mCtx, DTLS1_2_VERSION);\n		SSL_CTX_set_max_proto_version(mCtx, DTLS1_2_VERSION);")
    perlin_replace_once(code "SSL_OP_NO_RENEGOTIATION);" [=[SSL_OP_NO_RENEGOTIATION | SSL_OP_NO_TICKET);
#ifdef SSL_OP_LEGACY_EC_POINT_FORMATS // OpenSSL 3.6 dropped two of the three formats by default
		SSL_CTX_set_options(mCtx, SSL_OP_LEGACY_EC_POINT_FORMATS);
#endif]=])
    perlin_replace_once(code "\"ALL:!SHA256:!SHA384:!aPSK:!ECDSA+SHA1:!ADH:!LOW:!EXP:!MD5:!3DES:!SSLv3:!TLSv1\""
        "\"DEFAULT:!NULL:!aNULL:!SHA256:!SHA384:!aECDH:!AESGCM+AES256:!aPSK:!3DES\"")
    perlin_replace_once(code "SSL_CTX_set1_groups_list(mCtx, \"P-256\")"
        "SSL_CTX_set1_groups_list(mCtx, \"X25519:P-256:X448:P-384:P-521\")")
    perlin_replace_until(code "		if (SSL_set_tlsext_use_srtp(mSsl, \"SRTP_AES128_CM_SHA1_80\"))\n			throw" "\n			throw"
        "		if (SSL_set_tlsext_use_srtp(\n		        mSsl, \"SRTP_AES128_CM_SHA1_80:SRTP_AEAD_AES_256_GCM:SRTP_AEAD_AES_128_GCM\"))")

    # OpenSSL waits a full second before it repeats a lost handshake message, which a server switch
    # then spends on the loading screen. Start at 250 ms, longer than a usual round trip.
    perlin_replace_once(code "// Initiate the handshake"
        "DTLS_set_timer_cb(mSsl, [](SSL *, unsigned int us) { return us ? us + us / 2 : 250000u; });\n		// Initiate the handshake")
    set(${variable} "${code}" PARENT_SCOPE)
endfunction()

# The certificate goes over the network in clear.
function(perlin_patch_certificate_source variable)
    set(code "${${variable}}")
    perlin_replace_once(code "Certificate::Generate(type, \"libdatachannel\")" "Certificate::Generate(type, \"WebRTC\")")
    perlin_replace_until(code "	const size_t serialSize = 16;\n	auto *commonNameBytes =\n	    reinterpret_cast<unsigned char *>" "	auto *commonNameBytes ="
        "	const int serialBits = 64;\n	const int daySeconds = 24 * 60 * 60;\n	time_t now = std::time(nullptr);\n")
    perlin_replace_until(code "	if (!X509_gmtime_adj(X509_getm_notBefore(x509.get()), 3600 * -1) ||" "	    !X509_NAME_add_entry_by_NID(" [=[
	if (!X509_time_adj(X509_getm_notBefore(x509.get()), -daySeconds, &now) ||
	    !X509_time_adj(X509_getm_notAfter(x509.get()), 30L * daySeconds, &now) ||
	    !X509_set_version(x509.get(), 2) || // X.509 v3
	    !BN_rand(serial_number.get(), serialBits, 0, 0) ||
	    !BN_to_ASN1_INTEGER(serial_number.get(), X509_get_serialNumber(x509.get())) ||
]=])
    perlin_replace_once(code "#include \"certificate.hpp\"" "#include \"certificate.hpp\"\n\n#include <ctime>")
    set(${variable} "${code}" PARENT_SCOPE)
endfunction()

# Datagrams leave without a service class.
function(perlin_patch_ice_transport_source variable)
    set(code "${${variable}}")
    perlin_replace_once(code "#include \"utils.hpp\"" "#include \"impl/utils.hpp\"")
    perlin_replace_until(code "	// Explicit Congestion Notification takes the least-significant 2 bits of the DS field\n	int ds = int(message->dscp << 2);\n	return juice" "	return juice" "")
    perlin_replace_once(code "	                           message->size(), ds) >= 0;" "	                           message->size(), 0) >= 0;")
    set(${variable} "${code}" PARENT_SCOPE)
endfunction()

# A near server connects at once, and its certificate is compared with the description.
function(perlin_patch_peer_connection_source variable)
    set(code "${${variable}}")
    perlin_replace_once(code "#include \"peerconnection.hpp\"" "#include \"rtc/peerconnection.hpp\"")
    perlin_replace_once(code "	iceTransport->setRemoteDescription(description); // ICE transport might reject the description\n\n	impl()->processRemoteDescription(std::move(description));\n"
        "	impl()->processRemoteDescription(description);\n	iceTransport->setRemoteDescription(description);\n")
    set(${variable} "${code}" PARENT_SCOPE)
endfunction()

# `patch` is one of the functions above and gets the name of the variable that holds the source.
function(perlin_write_peer_source source output patch)
    file(READ "${source}" code)
    string(REPLACE "\r\n" "\n" code "${code}")
    cmake_language(CALL ${patch} code)
    file(CONFIGURE OUTPUT "${output}" CONTENT "${code}" @ONLY)
endfunction()

function(perlin_configure_peer)
    if(NOT TARGET datachannel-static)
        return()
    endif()
    get_target_property(root datachannel-static SOURCE_DIR)
    get_target_property(sources datachannel-static SOURCES)
    foreach(change impl/dtlstransport:perlin_patch_dtls_source impl/certificate:perlin_patch_certificate_source
                   impl/icetransport:perlin_patch_ice_transport_source
                   peerconnection:perlin_patch_peer_connection_source)
        string(REPLACE ":" ";" change "${change}")
        list(GET change 0 name)
        list(GET change 1 patch)
        set(original "${root}/src/${name}.cpp")
        set(patched "${CMAKE_CURRENT_BINARY_DIR}/generated/peer/${name}.cpp")
        if(NOT original IN_LIST sources)
            message(FATAL_ERROR "Review the sources of this libdatachannel revision")
        endif()
        perlin_write_peer_source("${original}" "${patched}" ${patch})
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
        list(REMOVE_ITEM sources "${original}")
        list(APPEND sources "${patched}")
    endforeach()
    set_property(TARGET datachannel-static PROPERTY SOURCES "${sources}")
    target_include_directories(datachannel-static PRIVATE "${root}/src/impl")
endfunction()

function(perlin_replace_in code from to)
    string(FIND "${${code}}" "${from}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "Review the SCTP changes for this libdatachannel revision: ${from}")
    endif()
    string(REPLACE "${from}" "${to}" updated "${${code}}")
    set(${code} "${updated}" PARENT_SCOPE)
endfunction()

# usrsctp and the game's SCTP stack offer different things in their first packet and open and
# close differently. The numbers that are settings are in PeerSctpSettings().
function(perlin_configure_sctp)
    if(NOT TARGET datachannel-static)
        return()
    endif()
    get_target_property(root datachannel-static SOURCE_DIR)
    get_target_property(sources datachannel-static SOURCES)
    foreach(name sctptransport datachannel)
        set(original "${root}/src/impl/${name}.cpp")
        if(NOT original IN_LIST sources)
            message(FATAL_ERROR "Review the SCTP sources for this libdatachannel revision")
        endif()
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
        file(READ "${original}" ${name})
        string(REPLACE "\r\n" "\n" ${name} "${${name}}")
        # The public headers use these names too.
        string(REGEX REPLACE "\"(datachannel|peerconnection|utils)\\.hpp\"" "\"impl/\\1.hpp\"" ${name} "${${name}}")
        list(REMOVE_ITEM sources "${original}")
        list(APPEND sources "${CMAKE_CURRENT_BINARY_DIR}/generated/sctp/${name}.cpp")
    endforeach()

    # Real checksums in both directions, and no offer to leave them out.
    perlin_replace_in(sctptransport "#include \"impl/utils.hpp\""
        "#include \"impl/utils.hpp\"\n#include \"SctpClose.hpp\"\n#include \"SctpHandshake.hpp\"\n#undef SCTP_ACCEPT_ZERO_CHECKSUM")
    perlin_replace_in(sctptransport "uint32_t *checksum = reinterpret_cast<uint32_t *>(data) + 2;"
        "perlin::nethernet::OrderHandshake(static_cast<uint8_t *>(data), len);\n\t\tuint32_t *checksum = reinterpret_cast<uint32_t *>(data) + 2;")
    perlin_replace_in(sctptransport "usrsctp_sysctl_set_sctp_ecn_enable(0);"
        "usrsctp_sysctl_set_sctp_ecn_enable(0);\n\tusrsctp_sysctl_set_sctp_auth_enable(0);\n\tusrsctp_sysctl_set_sctp_asconf_enable(0);\n\tusrsctp_sysctl_set_sctp_use_cwnd_based_maxburst(0);")
    perlin_replace_in(sctptransport "MAX_SCTP_STREAMS_COUNT" "uint16_t(65535)")
    # 1188 bytes with the SCTP header.
    perlin_replace_in(sctptransport "config.mtu.value_or(DEFAULT_MTU) - 12 - 48 - 8 - 40" "1188 - 12")
    # No mark in the IP header. Wi-Fi takes this one for background traffic, which waits for the rest.
    perlin_replace_in(sctptransport "message->dscp = 10;" "message->dscp = 0;")
    # The first window is ten packets. After that at most four leave at once.
    perlin_replace_in(sctptransport "throw std::runtime_error(\"Connection attempt failed, errno=\" + std::to_string(errno));"
        "throw std::runtime_error(\"Connection attempt failed, errno=\" + std::to_string(errno));\n\n\tstruct sctp_assoc_value burst = {};\n\tburst.assoc_value = 4;\n\tif (usrsctp_setsockopt(mSock, IPPROTO_SCTP, SCTP_MAX_BURST, &burst, sizeof(burst)))\n\t\tthrow std::runtime_error(\"Could not set socket option SCTP_MAX_BURST, errno=\" + std::to_string(errno));")
    # A close is an abort with a reason. It lets the last message, such as the reason of a kick,
    # arrive first unless the owner drops the connection at once, as the client does.
    perlin_replace_in(sctptransport "if (!mSendQueue.running() && !std::exchange(mSendShutdown, true)) {
		PLOG_DEBUG << \"SCTP shutdown\";
		if (usrsctp_shutdown(mSock, SHUT_WR)) {
			if (errno == ENOTCONN) {
				PLOG_VERBOSE << \"SCTP already shut down\";
			} else {
				PLOG_WARNING << \"SCTP shutdown failed, errno=\" << errno;
				changeState(State::Disconnected);
				recv(nullptr);
			}
		}
	}"
        "if (!mSendQueue.running() && !mSendShutdown && perlin::nethernet::AllAcknowledged(mSock)) {
		mSendShutdown = true;
		changeState(State::Disconnected);
		perlin::nethernet::AbortAssociation(mSock);
		recv(nullptr);
	}")
    perlin_replace_in(sctptransport "	unregisterIncoming();

	usrsctp_close(mSock);"
        "	unregisterIncoming();

	if (state() == State::Connected)
		perlin::nethernet::AbortAssociation(mSock);
	usrsctp_close(mSock);")
    perlin_replace_in(sctptransport "if (state() == State::Failed)\n\t\treturn;\n\n\tif (!message)"
        "if (state() == State::Failed || state() == State::Disconnected)\n\t\treturn;\n\n\tif (!message)")

    perlin_replace_in(datachannel "open.priority = htons(0);" "open.priority = htons(256);")
    # Ordered messages may follow the open message at once. The peer reads them after it.
    perlin_replace_in(datachannel "transport->send(make_message(buffer.begin(), buffer.end(), Message::Control, mStream.value()));\n}\n\nvoid OutgoingDataChannel::processOpenMessage"
        "transport->send(make_message(buffer.begin(), buffer.end(), Message::Control, mStream.value()));\n\tif (!mReliability->unordered && !mIsOpen.exchange(true))\n\t\ttriggerOpen();\n}\n\nvoid OutgoingDataChannel::processOpenMessage")

    foreach(name sctptransport datachannel)
        file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/sctp/${name}.cpp" CONTENT "${${name}}" @ONLY)
    endforeach()
    set_property(TARGET datachannel-static PROPERTY SOURCES "${sources}")
    target_include_directories(datachannel-static PRIVATE "${root}/src/impl" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../src/network/nethernet")
endfunction()

if(NOT CMAKE_SCRIPT_MODE_FILE)
    perlin_configure_ice()
    perlin_configure_peer()
    perlin_configure_sctp()
endif()
