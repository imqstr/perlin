#include "client/ui/ConnectionMessages.hpp"

#include <gtest/gtest.h>

TEST(ConnectionMessages, ExplainWhatToDo) {
    using perlin::friends::ListResult;
    using perlin::ui::ConnectionFailureMessage;
    using perlin::ui::FriendsFailureMessage;
    using perlin::ui::RealmsListFailureMessage;
    EXPECT_EQ(ConnectionFailureMessage(
                  "sign-in failed: cannot reach Microsoft sign-in (Could not establish connection)"),
              "Check your internet connection and try signing in again.")
        << "network sign-in recovery";
    EXPECT_EQ(ConnectionFailureMessage("online login failed: the sign-in code expired before it was entered"),
              "The sign-in code expired. Try again to get a new code.")
        << "expired sign-in code recovery";
    EXPECT_TRUE(
        ConnectionFailureMessage("handshake timed out in state 5").contains("The connection timed out."))
        << "connection timeout";
    EXPECT_EQ(FriendsFailureMessage(ListResult::SignInFailed,
                                    "cannot reach login.live.com (Could not establish connection)"),
              "Check your internet connection and try signing in again.")
        << "friends sign-in network recovery";
    EXPECT_EQ(FriendsFailureMessage(ListResult::SignInFailed, "no saved login"),
              "Try signing in again with your Microsoft account.")
        << "missing saved login recovery";
    EXPECT_TRUE(FriendsFailureMessage(ListResult::Unreachable, "").contains("Check your internet connection"))
        << "friends service unreachable";
    EXPECT_TRUE(FriendsFailureMessage(ListResult::AccessDenied, "HTTP 403")
                    .contains("Check your Xbox privacy settings"))
        << "friends service access denied";
    EXPECT_EQ(FriendsFailureMessage(ListResult::ServiceError, "HTTP 500"),
              "Couldn't load your Xbox friends. Try refreshing in a moment.");
    EXPECT_TRUE(RealmsListFailureMessage("could not reach Realms").contains("Check your internet connection"))
        << "Realms service unreachable";
    EXPECT_TRUE(
        RealmsListFailureMessage("Realms answered HTTP 401: Unauthorized").starts_with("Sign in again"))
        << "Realms asks for another sign-in when authorization expires";
    EXPECT_TRUE(
        RealmsListFailureMessage("Realms answered HTTP 403").contains("Check your Xbox multiplayer settings"))
        << "Realms explains access denied";
    EXPECT_EQ(RealmsListFailureMessage("Realms answered HTTP 500: internal detail"),
              "Couldn't load your Realms. Try refreshing in a moment.")
        << "Realms service error";
}
