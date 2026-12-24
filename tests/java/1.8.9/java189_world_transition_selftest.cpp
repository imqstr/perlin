#include "client/systems/multiplayer/SessionPolicy.hpp"
#include "network/java/JavaMovement.hpp"

#include <gtest/gtest.h>

using namespace perlin;
TEST(JavaWorldTransition, LoadingScreenFollowsTheWorld) {
    for (unsigned flags = 0; flags < 8; ++flags)
        EXPECT_EQ(session::JavaWorldReady(flags & 1, flags & 2, flags & 4), (flags == 7))
            << "Java loading gate";
    EXPECT_FALSE(session::WorldTransitionObserved(-1, 0, true, 0, 1))
        << "first world does not restart loading";
    EXPECT_FALSE(session::WorldTransitionObserved(0, 0, true, 1, 1))
        << "steady world does not restart loading";
    EXPECT_TRUE(session::WorldTransitionObserved(0, 0, true, 1, 3))
        << "proxy round trip in one poll changes world serial";
    EXPECT_TRUE(session::WorldTransitionObserved(0, 1, true, 1, 2)) << "different Java dimension";
    EXPECT_FALSE(session::WorldTransitionObserved(0, 0, false, 1, 2))
        << "Bedrock same dimension behaviour unchanged";
    EXPECT_TRUE(session::WorldTransitionObserved(0, 1, false, 1, 1)) << "Bedrock dimension change";
}

TEST(JavaWorldTransition, WorldIsReadyAfterTheAcknowledgement) {
    // A sparse world can supply the initial position before a single terrain column.
    java::Writer packet;
    packet.F64(0.5);
    packet.F64(64);
    packet.F64(-0.5);
    packet.F32(90);
    packet.F32(0);
    packet.U8(0);
    java::Reader reader{packet.bytes};
    java::PositionLook previous{}, position{};
    bool ack = false, known = false;
    EXPECT_FALSE(session::JavaWorldReady(true, ack, known)) << "wait before S08";
    EXPECT_TRUE(java::ReadPositionLook(reader, previous, position)) << "S08 decoded";
    EXPECT_EQ(reader.Remaining(), 0);
    known = true;
    EXPECT_FALSE(session::JavaWorldReady(true, ack, known)) << "wait for outgoing acknowledgement";
    ack = true;
    EXPECT_TRUE(session::JavaWorldReady(true, ack, known)) << "no terrain quota after S08 ACK";
    ack = known = false;
    EXPECT_FALSE(session::JavaWorldReady(true, ack, known)) << "respawn resets readiness";
}
