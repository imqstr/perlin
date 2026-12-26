#include "network/java/1.20.1/Java1201.hpp"
#include "network/java/JavaActorFields.hpp"
#include "network/java/JavaAttackCooldown.hpp"
#include "util/java/1.20.1/Java1201Traits.hpp"
#include "util/java/MiningConditions.hpp"
#include "network/java/1.20.1/Java1201Chat.hpp"
#include "network/java/JavaChat.hpp"
#include "network/java/JavaEnchants.hpp"
#include "network/java/1.20.1/Java1201Pack.hpp"
#include "client/ui/JavaAdvancements.hpp"
#include "network/java/1.20.1/Java1201Play.hpp"
#include <gtest/gtest.h>
#include <miniz.h>
#include <openssl/evp.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>
#include "network/java/JavaConnection.hpp"
#include "network/java/JavaTarget.hpp"
#include "network/java/JavaInventory.hpp"
#include "network/java/JavaCreative.hpp"
#include "network/java/JavaWindows.hpp"
#include "network/java/JavaPlayState.hpp"

#include <chrono>
#include <cstdlib>
#include <thread>

namespace {
    using namespace perlin::java;

    std::string Base64(const Bytes& data) {
        std::string result(4 * ((data.size() + 2) / 3) + 1, '\0');
        const auto size = EVP_EncodeBlock(reinterpret_cast<unsigned char*>(result.data()), data.data(),
                                          static_cast<int>(data.size()));
        EXPECT_GT(size, 0) << "fixture key encoding";
        result.resize(size);
        return result;
    }

    std::string PackArchive(const char* entry, std::string_view metadata) {
        mz_zip_archive zip{};
        EXPECT_TRUE(mz_zip_writer_init_heap(&zip, 0, 0)) << "open synthetic pack";
        EXPECT_TRUE(mz_zip_writer_add_mem(&zip, entry, metadata.data(), metadata.size(), MZ_DEFAULT_LEVEL))
            << "write synthetic pack";

        void* data = nullptr;
        size_t length = 0;
        EXPECT_TRUE(mz_zip_writer_finalize_heap_archive(&zip, &data, &length)) << "finalize synthetic pack";
        mz_zip_writer_end(&zip);
        std::string archive(static_cast<const char*>(data), length);
        mz_free(data);
        return archive;
    }

    TEST(Java1201, AdvancementTree) {
        Writer packet;
        packet.Raw(Bytes{1, 1});
        packet.String("test:root");
        packet.Raw(Bytes{0, 1});
        packet.String(R"({"text":"Start"})");
        packet.String(R"({"text":"Get stone"})");
        EXPECT_TRUE(v763::WriteItem(packet, v763::ItemStack(v763::ItemId("minecraft:stone"), 1)))
            << "advancement icon";
        packet.Var(1);
        packet.U32(2);
        packet.F32(1.25f);
        packet.F32(-0.5f);
        packet.Var(1);
        packet.String("stone");
        packet.Raw(Bytes{1, 1});
        packet.String("stone");
        packet.Raw(Bytes{0, 0, 1});
        packet.String("test:root");
        packet.Var(1);
        packet.String("stone");
        packet.U8(1);
        packet.U64(123);

        v763::PlayState play;
        std::vector<v763::AdvancementNotice> notices;
        Reader reset{packet.bytes};
        EXPECT_TRUE(play.ReadAdvancements(reset, &notices)) << "initial progress stays silent";
        EXPECT_TRUE(notices.empty());
        packet.bytes[0] = 0;
        Reader update{packet.bytes};
        EXPECT_TRUE(play.ReadAdvancements(update, &notices)) << "challenge completion notification";
        ASSERT_EQ(notices.size(), 1);
        EXPECT_EQ(notices[0].frame, v763::AdvancementFrame::Challenge);
        EXPECT_EQ(notices[0].title, "Start");
        packet.bytes.pop_back();
        Reader partial{packet.bytes};
        EXPECT_FALSE(play.ReadAdvancements(partial, &notices)) << "truncated progress stays silent";
        EXPECT_EQ(notices.size(), 1);

        play.advancements["test:internal"].parent = "test:root";
        auto& child = play.advancements["test:child"];
        child.parent = "test:internal";
        child.title = "Next";
        child.icon = "minecraft:diamond";
        child.x = 63;
        child.y = 13;
        auto& hidden = play.advancements["test:hidden"];
        hidden.parent = "test:root";
        hidden.hidden = true;
        hidden.title = "Secret";
        play.advancements["test:second"].title = "Second";
        play.advancements["test:cycle"].parent = "test:cycle";
        auto tree = std::make_shared<v763::AdvancementTree>(play.BuildAdvancementTree());
        EXPECT_EQ(tree->tabs.size(), 2) << "display coordinates, hidden nodes and parent links";
        ASSERT_EQ(tree->nodes.size(), 2);
        EXPECT_EQ(tree->nodes[1].parent, 0);
        EXPECT_EQ(tree->nodes[0].icon, "minecraft:stone");
        EXPECT_EQ(tree->nodes[0].x, 35);
        EXPECT_EQ(tree->nodes[0].y, -14);

        perlin::ui::AdvancementPanel panel;
        EXPECT_TRUE(panel.Update(tree, 320, 240, 0, 0, false, false, 0)) << "initial advancement scene";
        const auto scene = panel.Draw("Advancements", "Empty", "Done");
        const auto& nodes = scene.scene.nodes;
        const auto stone = std::ranges::find(nodes, "minecraft:stone;0", &perlin::ui::SceneNode::key);
        const auto diamond = std::ranges::find(nodes, "minecraft:diamond;0", &perlin::ui::SceneNode::key);
        EXPECT_NE(stone, nodes.end()) << "draw a connected pair of item icons";
        EXPECT_NE(diamond, nodes.end());
        EXPECT_EQ(diamond->x - stone->x, 28);
        EXPECT_EQ(diamond->y - stone->y, 27);
        EXPECT_TRUE(panel.Update(tree, 320, 240, diamond->x + 8, diamond->y + 8, false, false, 0))
            << "hover changes the detail panel";
        play.advancementTab = "test:second";
        EXPECT_EQ(play.BuildAdvancementTree().selected, 1) << "switch to another root";
        EXPECT_EQ(play.BuildAdvancementTree().nodes.size(), 1);
    }

    TEST(Java1201, CreativeShield) {
        Inventory inventory;
        inventory.hasOffhand = true;
        const int id = v763::ItemId("minecraft:shield");
        inventory.shieldId = v763::ItemStack(id, 1).id;
        const auto search = BuildCreativeTab(5, inventory.shieldId);
        const auto combat = BuildCreativeTab(8, inventory.shieldId);
        EXPECT_EQ(search.back(), combat.back()) << "creative shield follows the 763 registry";
        EXPECT_EQ(v763::SlotName(combat.back()), "minecraft:shield");

        inventory.player[9] = combat.back();
        inventory.Transfer(9);
        Writer encoded;
        EXPECT_TRUE(Empty(inventory.player[9])) << "equip modern creative shield";
        EXPECT_TRUE(v763::WriteItem(encoded, inventory.player[45]));
        Reader input{encoded.bytes};
        EXPECT_TRUE(input.U8()) << "modern shield stack bytes";
        EXPECT_EQ(input.Var(), unsigned(id));
        EXPECT_EQ(input.U8(), 1);
        EXPECT_EQ(input.U8(), 0);
        EXPECT_TRUE(input.ok);
        EXPECT_FALSE(input.Remaining());
    }

    TEST(Java1201, PackOffer) {
        using v763::PackResponse;
        using v763::PackStatus;

        const std::string url = "https://example.test:8443/assets.zip?x=1#test";
        Writer body;
        body.String(url);
        body.String(std::string(40, 'B'));
        body.U8(1);
        body.U8(1);
        body.String(R"({"text":"Required"})");

        Reader in{body.bytes};
        v763::PackOffer offer;
        EXPECT_TRUE(v763::ReadPackOffer(in, offer)) << "required resource pack with prompt";
        EXPECT_EQ(offer.url, url);
        EXPECT_EQ(offer.hash, std::string(40, 'b'));
        EXPECT_TRUE(offer.required);
        EXPECT_EQ(ChatText(offer.prompt), "Required");

        body.bytes.pop_back();
        Reader partial{body.bytes};
        EXPECT_FALSE(v763::ReadPackOffer(partial, offer)) << "truncated pack prompt";
        body.bytes.clear();
        body.String(url);
        body.String("invalid");
        body.U8(0);
        body.U8(0);
        Reader optional{body.bytes};
        EXPECT_TRUE(v763::ReadPackOffer(optional, offer)) << "invalid digest treated as absent";
        EXPECT_TRUE(offer.hash.empty());
        EXPECT_TRUE(offer.prompt.empty());
        EXPECT_FALSE(offer.required);

        v763::PackUrl target;
        EXPECT_TRUE(v763::ParsePackUrl(url, target));
        EXPECT_TRUE(target.tls);
        EXPECT_EQ(target.host, "example.test");
        EXPECT_EQ(target.path, "/assets.zip?x=1");
        EXPECT_EQ(target.port, 8443);
        EXPECT_TRUE(v763::ParsePackUrl("http://[::1]?p", target)) << "IPv6 pack URL";
        EXPECT_FALSE(target.tls);
        EXPECT_EQ(target.host, "::1");
        EXPECT_EQ(target.path, "/?p");
        EXPECT_EQ(target.port, 80);
        EXPECT_FALSE(v763::ParsePackUrl("level://world/archive", target)) << "invalid pack targets";
        EXPECT_FALSE(v763::ParsePackUrl("https://", target));
        EXPECT_FALSE(v763::ParsePackUrl("http://example.test:65536/", target));
        EXPECT_FALSE(v763::ParsePackUrl("https://example.test/\r\n", target));

        EXPECT_EQ(PackResponse(PackStatus::Loaded).bytes, Bytes{0}) << "protocol 763 pack responses";
        EXPECT_EQ(PackResponse(PackStatus::Declined).bytes, Bytes{1});
        EXPECT_EQ(PackResponse(PackStatus::Failed).bytes, Bytes{2});
        EXPECT_EQ(PackResponse(PackStatus::Accepted).bytes, Bytes{3});

        const std::string metadata = R"({"pack":{"pack_format":15,"description":{"text":"Test"}}})";
        const auto valid = PackArchive("pack.mcmeta", metadata);
        EXPECT_TRUE(v763::ValidatePack(valid, v763::PackDigest(valid)))
            << "resource pack digest and metadata";
        EXPECT_TRUE(v763::ValidatePack(valid, {}));
        EXPECT_FALSE(v763::ValidatePack(valid, std::string(40, 'a'))) << "invalid pack archives";
        EXPECT_FALSE(v763::ValidatePack("bad", {}));
        EXPECT_FALSE(v763::ValidatePack(PackArchive("sub/pack.mcmeta", metadata), {}));
        EXPECT_FALSE(v763::ValidatePack(PackArchive("pack.mcmeta", "{}"), {}));
    }

    TEST(Java1201, ChatFilters) {
        using v763::ChatParameter;
        v763::ChatTypes types;
        types.emplace(9, v763::ChatType{"chat.type.text",
                                        {ChatParameter::Sender, ChatParameter::Content},
                                        perlin::json::Value::MakeObject()});
        types.emplace(10,
                      v763::ChatType{"chat.type.team.sent",
                                     {ChatParameter::Target, ChatParameter::Sender, ChatParameter::Content},
                                     perlin::json::Value::MakeObject()});

        struct Example {
            std::string text;
            Bytes mask;
            std::string output;
        };

        // Bit sets and masked text captured from the 1.20.1 filter implementation.
        const Example examples[] = {
            {"bonjour", {2, 1, 0, 0, 0, 0, 0, 0, 0, 0x16}, "b§8##§fj§8#§fur"},
            {"é🐟abc", {2, 1, 0, 0, 0, 0, 0, 0, 0, 0x16}, "é§8##§fa§8#§fc"},
            {std::string(63, 'x') + "abcdefgh",
             {0x2, 0x2, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x21},
             std::string(63, 'x') + "§8##§fcdef§8#§fh"},
            {"plain", {2, 0}, "plain"},
            {"mots", {2, 1, 0, 0, 0, 0, 0, 0, 0, 15}, "§8####"},
            {"hidden", {1}, ""},
            {"plain", {0}, "replacement"},
        };

        for (const auto& example : examples) {
            Writer packet;
            packet.U8(1);
            packet.String(R"({"text":"replacement"})");
            packet.Raw(example.mask);
            packet.Var(9);
            packet.String(R"({"text":"Alice"})");
            packet.U8(0);

            Reader in{packet.bytes};
            RichChat line;
            line.signature = Bytes(256, 42);
            bool visible = false;
            EXPECT_TRUE(v763::ReadChatLine(in, types, example.text, line, visible)) << "chat filter payload";
            EXPECT_EQ(visible, !example.output.empty()) << "visibility and signature preserved";
            EXPECT_EQ(line.signature, Bytes(256, 42));
            EXPECT_EQ(line.text, (visible ? "<Alice> " + example.output : ""))
                << "mask on original UTF-16 units";
        }

        Writer team;
        team.String(R"({"text":"hello","clickEvent":{"action":"suggest_command","value":"/hi"}})");
        team.Var(10);
        team.String(R"("Alice")");
        team.U8(1);
        team.String(R"("Blue")");
        Reader disguised{team.bytes};
        RichChat line;
        bool visible = false;
        EXPECT_TRUE(v763::ReadChatLine(disguised, types, std::nullopt, line, visible))
            << "team message preserves action offsets after decoration";
        EXPECT_TRUE(visible);
        EXPECT_EQ(line.text, "-> Blue <Alice> hello");
        ASSERT_EQ(line.actions.size(), 1);
        EXPECT_EQ(line.actions[0].begin, line.text.find("hello"));
        EXPECT_EQ(line.actions[0].end, line.text.size());

        const Bytes truncated{0, 2, 2, 0, 0};
        Reader broken{truncated};
        EXPECT_FALSE(v763::ReadChatLine(broken, types, "text", line, visible)) << "truncated filter mask";
    }

    TEST(Java1201, SignedChat) {
        EXPECT_EQ(OutgoingChat(std::string(257, 'x'), 256)->size(), 256) << "modern chat length";
        v763::ChatMessage message;
        for (size_t i = 0; i < 16; ++i) {
            message.sender[i] = i;
            message.session[i] = 16 + i;
        }

        message.session[6] = 0x46;
        message.session[8] = 0x98;
        message.index = 7;
        message.salt = 42;
        message.timestamp = 12345678;
        message.text = "H\xc3\xa9";

        // Captured at the SignatureUpdater boundary in the official 1.20.1 client.
        const Bytes expected{0x0,  0x0,  0x0,  0x1,  0x0,  0x1,  0x2,  0x3,  0x4,  0x5,  0x6,  0x7,
                             0x8,  0x9,  0xa,  0xb,  0xc,  0xd,  0xe,  0xf,  0x10, 0x11, 0x12, 0x13,
                             0x14, 0x15, 0x46, 0x17, 0x98, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f,
                             0x0,  0x0,  0x0,  0x7,  0x0,  0x0,  0x0,  0x0,  0x0,  0x0,  0x0,  0x2a,
                             0x0,  0x0,  0x0,  0x0,  0x0,  0x0,  0x30, 0x39, 0x0,  0x0,  0x0,  0x3,
                             0x48, 0xc3, 0xa9, 0x0,  0x0,  0x0,  0x0};
        EXPECT_EQ(v763::SignedContent(message), expected) << "signed UTF-8 chat content";

        std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)> generator(
            EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, nullptr), EVP_PKEY_CTX_free);
        EVP_PKEY* generated = nullptr;
        ASSERT_TRUE(generator) << "ephemeral chat key";
        EXPECT_GT(EVP_PKEY_keygen_init(generator.get()), 0);
        EXPECT_GT(EVP_PKEY_CTX_set_rsa_keygen_bits(generator.get(), 2048), 0);
        EXPECT_GT(EVP_PKEY_keygen(generator.get(), &generated), 0);

        std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(generated, EVP_PKEY_free);
        const auto publicSize = i2d_PUBKEY(key.get(), nullptr);
        const auto privateSize = i2d_PrivateKey(key.get(), nullptr);
        EXPECT_GT(publicSize, 0) << "key lengths";
        EXPECT_GT(privateSize, 0);

        Bytes publicKey(publicSize);
        Bytes privateKey(privateSize);
        auto* output = publicKey.data();
        EXPECT_EQ(i2d_PUBKEY(key.get(), &output), publicSize);
        output = privateKey.data();
        EXPECT_EQ(i2d_PrivateKey(key.get(), &output), privateSize);

        const std::string profile = "00010203-0405-0607-0809-0a0b0c0d0e0f";
        const std::string certificate =
            R"({"keyPair":{"publicKey":")" + Base64(publicKey) +
            R"(","privateKey":"-----BEGIN RSA PRIVATE KEY-----\n)" + Base64(privateKey) +
            R"(\n-----END RSA PRIVATE KEY-----"},"expiresAt":"2030-01-01T00:00:00.123Z","publicKeySignatureV2":"AQID"})";

        v763::ChatSigner signer;
        Writer session;
        constexpr int64_t expiry = 1893456000123;
        EXPECT_TRUE(signer.Load(profile, certificate)) << "read ephemeral chat certificate";
        EXPECT_FALSE(signer.Announce(profile, expiry, session)) << "reject expired key";
        EXPECT_FALSE(signer.Announce("10010203-0405-0607-0809-0a0b0c0d0e0f", 0, session))
            << "profile mismatch";
        EXPECT_TRUE(signer.Announce(profile, 0, session)) << "chat session announcement";

        Reader announcement{session.bytes};
        announcement.Raw(16);
        EXPECT_EQ(announcement.U64(), expiry) << "session key and expiry";
        EXPECT_TRUE(std::ranges::equal(announcement.Array(4096), publicKey));
        EXPECT_TRUE(std::ranges::equal(announcement.Array(4096), Bytes{1, 2, 3}));
        EXPECT_FALSE(announcement.Remaining());

        Bytes signature;
        EXPECT_TRUE(signer.Sign(message, signature)) << "first signed message";
        EXPECT_EQ(message.index, 0);
        EXPECT_TRUE(v763::VerifyChat(message, signature, publicKey));
        message.seen.push_back(signature);
        EXPECT_FALSE(v763::VerifyChat(message, signature, publicKey)) << "altered history";
        EXPECT_TRUE(signer.Sign(message, signature)) << "chained message";
        EXPECT_EQ(message.index, 1);
        EXPECT_TRUE(v763::VerifyChat(message, signature, publicKey));
        message.text += "!";
        EXPECT_FALSE(v763::VerifyChat(message, signature, publicKey)) << "altered content";
        message.timestamp = expiry;
        EXPECT_FALSE(signer.Sign(message, signature)) << "expiry during play";

        v763::ChatHistory history;
        history.Remember(message.seen, signature);
        const Bytes ids{1, 2};
        Reader cache{ids};
        EXPECT_EQ(history.Unpack(cache), signature) << "signature cache ordering";
        EXPECT_EQ(history.Unpack(cache), message.seen.front());
        history.Track(signature, true);
        Writer offset;
        history.WriteOffset(offset);
        history.CommitOffset();
        history.Ignore(signature);
        EXPECT_TRUE(history.Seen().empty()) << "delete pending signature after standalone acknowledgement";
    }

    std::vector<ActorField> ReadFields(const Bytes& packet, std::string_view type) {
        Reader in{packet};
        std::vector<Metadata> metadata;
        EXPECT_TRUE(v763::ReadMetadata(in, metadata)) << "metadata decode";
        EXPECT_FALSE(in.Remaining());
        return ActorFields(metadata, kMetadata1201, {type, type == "minecraft:player", true});
    }

    TEST(Java1201, EntityMetadata) {
        using Kind = ActorFieldKind;
        const auto player = ReadFields({6, 20, 5, 8, 0, 3, 17, 0, 127, 255}, "minecraft:player");
        ASSERT_EQ(player.size(), 3) << "player pose, active hand and skin layers";
        EXPECT_EQ(player[0].kind, Kind::Pose);
        EXPECT_EQ(player[0].integer, 5);
        EXPECT_EQ(player[1].kind, Kind::ActiveHand);
        EXPECT_EQ(player[2].kind, Kind::SkinParts);
        EXPECT_EQ(player[2].integer, 127);

        const Bytes boat{11, 1, 8, 12, 8, 1, 13, 8, 0, 5, 8, 1, 255};
        const auto raft = ReadFields(boat, "minecraft:chest_boat");
        ASSERT_EQ(raft.size(), 4) << "bamboo chest raft, paddles and disabled gravity";
        EXPECT_EQ(raft[0].kind, Kind::BoatType);
        EXPECT_EQ(raft[0].integer, 8);
        EXPECT_EQ(raft[1].kind, Kind::LeftPaddle);
        EXPECT_EQ(raft[1].integer, 1);
        EXPECT_EQ(raft[2].kind, Kind::RightPaddle);
        EXPECT_EQ(raft[2].integer, 0);
        EXPECT_EQ(raft[3].kind, Kind::NoGravity);
        EXPECT_EQ(raft[3].integer, 1);
        EXPECT_TRUE(ReadFields(boat, "minecraft:minecart").empty())
            << "metadata with the same index on a different entity";

        const auto rocket = ReadFields({9, 19, 43, 255}, "minecraft:firework_rocket");
        ASSERT_EQ(rocket.size(), 1) << "optional firework attachment";
        EXPECT_EQ(rocket[0].kind, Kind::RocketTarget);
        EXPECT_EQ(rocket[0].integer, 42);

        const auto flags = ReadFields({0, 0, 0x90, 255}, "minecraft:zombie");
        ASSERT_EQ(flags.size(), 1) << "bit 4 is swimming, not item use";
        EXPECT_EQ(flags[0].integer, (Swimming | Gliding));
        EXPECT_FALSE(flags[0].sent & UsingItem);
    }

    TEST(Java1201, AttackCooldown) {
        AttackCooldown cooldown;
        Slot held;
        held.id = 276;
        held.count = 1;
        cooldown.Tick(held);
        held.damage = 10;
        held.encoded = {1, 2, 3};
        cooldown.Tick(held);
        EXPECT_EQ(cooldown.ticks, 1) << "durability changes preserve attack charge";

        held.id = 35;
        held.damage = 0;
        cooldown.Tick(held);
        EXPECT_EQ(cooldown.ticks, 0) << "changing item resets attack charge";
        held.count = 2;
        cooldown.Tick(held);
        EXPECT_EQ(cooldown.ticks, 1) << "stack count preserves attack charge";
        held.damage = 1;
        cooldown.Tick(held);
        EXPECT_EQ(cooldown.ticks, 0) << "different wool colours are distinct items";
    }

    TEST(Java1201, RecipeBook) {
        Writer packet;
        packet.Var(1);
        packet.String("minecraft:crafting_shapeless");
        packet.String("test:mix");
        packet.String("");
        packet.Var(0);
        packet.Var(2);
        packet.Var(2);
        packet.Raw(Bytes{1, 1, 1, 0, 1, 2, 1, 0});
        packet.Var(1);
        packet.Raw(Bytes{1, 1, 1, 0});
        packet.Raw(Bytes{1, 1, 3, 0});

        v763::RecipeBook book;
        Reader input{packet.bytes};
        EXPECT_TRUE(book.Replace(input)) << "shapeless recipe";
        ASSERT_EQ(book.recipes.size(), 1);
        const auto& recipe = book.recipes.front();
        EXPECT_TRUE(recipe.Fits(2)) << "recipe grid and output";
        EXPECT_FALSE(recipe.Fits(1));
        EXPECT_EQ(recipe.result.count, 3);
        EXPECT_TRUE(recipe.Craftable(recipe.ingredients.front())) << "reassign flexible ingredient";
        EXPECT_FALSE(recipe.Craftable(recipe.ingredients.back())) << "do not reuse one item twice";

        const auto preview = recipe.Preview(2, 1);
        EXPECT_EQ(preview[0], recipe.result) << "shapeless preview cycles alternatives";
        EXPECT_EQ(preview[1], recipe.ingredients.front().back());
        EXPECT_EQ(preview[2], recipe.ingredients.back().front());
        EXPECT_TRUE(Empty(preview[3]));
        auto shaped = recipe;
        shaped.type = "minecraft:crafting_shaped";
        shaped.width = 1;
        shaped.height = 2;
        const auto table = shaped.Preview(3, 0);
        EXPECT_TRUE(Empty(table[1])) << "narrow recipe centred on workbench";
        EXPECT_FALSE(Empty(table[2]));
        EXPECT_TRUE(Empty(table[3]));
        EXPECT_FALSE(Empty(table[5]));

        packet.bytes.pop_back();
        Reader partial{packet.bytes};
        EXPECT_FALSE(book.Replace(partial)) << "atomic recipe replacement";
        EXPECT_EQ(book.recipes.front().id, "test:mix");

        Writer unlock;
        unlock.Var(0);
        unlock.Raw(Bytes(8));
        unlock.Var(1);
        unlock.String("test:mix");
        unlock.Var(1);
        unlock.String("test:mix");
        Reader init{unlock.bytes};
        EXPECT_TRUE(book.Update(init)) << "recipe book init";
        EXPECT_TRUE(book.highlighted.contains("test:mix"));
        EXPECT_TRUE(book.unlocked.contains("test:mix"));
        unlock.bytes.front() = 2;
        unlock.bytes.resize(19);
        Reader remove{unlock.bytes};
        EXPECT_TRUE(book.Update(remove)) << "recipe removal";
        EXPECT_TRUE(book.unlocked.empty());
        EXPECT_TRUE(book.highlighted.empty());
    }

    TEST(Java1201, PlayData) {
        Writer tree;
        tree.Raw(Bytes{3, 0, 1, 1, 1, 1, 2});
        tree.String("say");
        tree.Raw(Bytes{6, 0});
        tree.String("message");
        tree.Var(18);
        tree.Var(0);
        Reader commands{tree.bytes};
        v763::PlayState play;
        EXPECT_TRUE(play.commands.Read(commands)) << "command graph";
        const auto [name, argument] = play.commands.SignedArgument("say hello world");
        EXPECT_EQ(name, "message") << "sign original message argument";
        EXPECT_EQ(argument, "hello world");
        EXPECT_TRUE(play.commands.SignedArgument("missing arg").first.empty()) << "unknown command";

        Writer tags;
        tags.Var(1);
        tags.String("minecraft:block");
        tags.Var(1);
        tags.String("test:stone");
        tags.Raw(Bytes{1, 1});
        Reader registry{tags.bytes};
        EXPECT_TRUE(play.ReadTags(registry)) << "block tag contents";
        EXPECT_EQ(play.tags.at("minecraft:block").at("test:stone").front(), 1);

        const Bytes stats{1, 0, 1, 7};
        Reader statistics{stats};
        std::map<std::string, int32_t> changes;
        EXPECT_TRUE(v763::ReadStatistics(statistics, changes)) << "mining statistic";
        EXPECT_EQ(changes["mined.stone"], 7);

        Writer packet;
        packet.Raw(Bytes{1, 1});
        packet.String("test:goal");
        packet.Raw(Bytes{0, 0, 1});
        packet.String("stone");
        packet.Raw(Bytes{1, 1});
        packet.String("stone");
        packet.U8(0);  // Telemetry disabled.
        packet.Var(0); // No removed advancements.
        packet.Var(1);
        packet.String("test:goal");
        packet.Raw(Bytes{1});
        packet.String("stone");
        packet.U8(1);
        packet.U64(123);
        Reader advancements{packet.bytes};
        EXPECT_TRUE(play.ReadAdvancements(advancements)) << "advancement criterion";
        EXPECT_TRUE(play.advancements.at("test:goal").Complete());

        Writer tabs;
        EXPECT_FALSE(play.WriteAdvancementTab(tabs, true)) << "skip roots without display";
        EXPECT_TRUE(tabs.bytes.empty());
        auto& root = play.advancements.at("test:goal");
        root.title = "Goal";
        root.requirements.push_back({"apple", "pear"});
        EXPECT_FALSE(root.Complete()) << "partial advancement";
        EXPECT_EQ(root.CompletedGroups(), 1);
        root.progress.emplace("pear", 123);
        EXPECT_TRUE(root.Complete()) << "alternative advancement criterion";
        EXPECT_EQ(root.CompletedGroups(), 2);

        play.advancementTab = "test:removed";
        EXPECT_TRUE(play.WriteAdvancementTab(tabs, true)) << "fallback root tab";
        Reader opened{tabs.bytes};
        EXPECT_EQ(opened.Var(), 0) << "open tab packet";
        EXPECT_EQ(opened.String(), "test:goal");
        EXPECT_FALSE(opened.Remaining());
        Writer closed;
        EXPECT_TRUE(play.WriteAdvancementTab(closed, false)) << "close tab packet";
        EXPECT_EQ(closed.bytes, Bytes{1});

        const Bytes samples{6, 0, 3, 0, 0, 4, 0};
        Reader biomes{samples};
        std::vector<std::array<uint16_t, 64>> sections;
        EXPECT_TRUE(v763::BiomeSections(biomes, 2, sections)) << "biome-only column";
        EXPECT_EQ(sections[0].back(), 3);
        EXPECT_EQ(sections[1].front(), 4);
    }

    TEST(Java1201, Particles) {
        Writer packet;
        packet.Var(14);
        packet.U8(1);
        packet.F64(-1.25);
        packet.F64(70);
        packet.F64(0.5);
        packet.Raw(Bytes(16));
        packet.U32(5);
        const auto header = packet.bytes.size();
        packet.F32(1);
        packet.F32(0.5f);
        packet.F32(0);
        packet.F32(2);
        Reader dust{packet.bytes};
        ParticleBurst burst;
        uint32_t block = 0;
        EXPECT_TRUE(v763::ReadParticle(dust, burst, block)) << "colored dust";
        EXPECT_FALSE(dust.Remaining());
        EXPECT_EQ(burst.id, 30);
        EXPECT_TRUE(burst.longDistance);
        EXPECT_EQ(burst.position[0], -1.25f);
        EXPECT_EQ(burst.count, 5);
        ASSERT_TRUE(burst.tint);
        EXPECT_EQ((*burst.tint)[1], 0.5f);
        EXPECT_EQ(burst.scale, 2);

        packet.bytes[0] = 15;
        packet.F32(0);
        packet.F32(0.25f);
        packet.F32(1);
        Reader transition{packet.bytes};
        EXPECT_TRUE(v763::ReadParticle(transition, burst, block)) << "dust transition";
        EXPECT_FALSE(transition.Remaining());
        ASSERT_TRUE(burst.endTint);
        EXPECT_EQ((*burst.endTint)[1], 0.25f);
        EXPECT_EQ((*burst.endTint)[2], 1);

        packet.bytes.pop_back();
        Reader shortColour{packet.bytes};
        EXPECT_FALSE(v763::ReadParticle(shortColour, burst, block)) << "truncated end colour";

        packet.bytes.resize(header);
        packet.bytes[0] = 2;
        packet.Var(1);
        Reader terrain{packet.bytes};
        EXPECT_TRUE(v763::ReadParticle(terrain, burst, block)) << "block particles";
        EXPECT_TRUE(burst.IsBlock());
        EXPECT_EQ(block, 1);
        EXPECT_FALSE(burst.tint);

        const Bytes fields{8, 17, 2, 1, 0, 0, 32, 255};
        Reader metadata{fields};
        std::vector<Metadata> values;
        EXPECT_TRUE(v763::ReadMetadata(metadata, values)) << "particle followed by entity flags";
        ASSERT_EQ(values.size(), 2);
        EXPECT_EQ(values.back().integer, 32);
        EXPECT_FALSE(metadata.Remaining());

        packet.bytes[0] = 41;
        Reader truncated{packet.bytes};
        EXPECT_FALSE(v763::ReadParticle(truncated, burst, block)) << "truncated vibration target";

        packet.bytes.resize(header);
        packet.String("minecraft:block");
        packet.U64(v763::Position(-1, -60, 38));
        packet.Var(19);
        Reader signal{packet.bytes};
        EXPECT_TRUE(v763::ReadParticle(signal, burst, block)) << "vibration block centre";
        EXPECT_FALSE(signal.Remaining());
        ASSERT_TRUE(burst.vibration);
        EXPECT_EQ(burst.vibration->position, (std::array{-0.5, -59.5, 38.5}));
        EXPECT_EQ(burst.vibration->ticks, 19);

        packet.bytes.resize(header);
        packet.String("minecraft:entity");
        packet.Var(514);
        packet.F32(1.25f);
        packet.Var(9);
        Reader moving{packet.bytes};
        EXPECT_TRUE(v763::ReadParticle(moving, burst, block)) << "vibration entity target";
        EXPECT_FALSE(moving.Remaining());
        ASSERT_TRUE(burst.vibration);
        EXPECT_EQ(burst.vibration->entity, 514);
        EXPECT_EQ(burst.vibration->offset, 1.25f);
        EXPECT_EQ(burst.vibration->ticks, 9);

        packet.bytes.resize(header);
        packet.bytes[0] = 31;
        packet.F32(-0.75f);
        Reader charge{packet.bytes};
        EXPECT_TRUE(v763::ReadParticle(charge, burst, block));
        EXPECT_EQ(burst.sprite, ParticleSprite::SculkCharge);
        EXPECT_EQ(burst.roll, -0.75f);
        EXPECT_FALSE(charge.Remaining());
        EXPECT_FALSE(burst.vibration);
        packet.bytes.resize(header);
        packet.U32(0x7fc00000);
        Reader invalidRoll{packet.bytes};
        EXPECT_FALSE(v763::ReadParticle(invalidRoll, burst, block)) << "reject nonfinite particle roll";

        packet.bytes.resize(header);
        packet.bytes[0] = 93;
        packet.Var(257);
        Reader shriek{packet.bytes};
        EXPECT_TRUE(v763::ReadParticle(shriek, burst, block)) << "shriek delay uses VarInt";
        EXPECT_EQ(burst.sprite, ParticleSprite::Shriek);
        EXPECT_EQ(burst.delay, 257);
        EXPECT_FALSE(shriek.Remaining());
        packet.bytes.pop_back();
        Reader shortDelay{packet.bytes};
        EXPECT_FALSE(v763::ReadParticle(shortDelay, burst, block)) << "incomplete shriek delay";

        packet.bytes.resize(header);
        for (const auto& [id, sprite] :
             {std::pair{24, ParticleSprite::SonicBoom}, std::pair{30, ParticleSprite::SculkSoul},
              std::pair{32, ParticleSprite::SculkPop}, std::pair{55, ParticleSprite::Sweep}}) {
            packet.bytes[0] = id;
            Reader payload{packet.bytes};
            EXPECT_TRUE(v763::ReadParticle(payload, burst, block)) << "dedicated particle with no options";
            EXPECT_EQ(burst.sprite, sprite);
            EXPECT_FALSE(burst.delay);
            EXPECT_FALSE(payload.Remaining());
        }
    }

    TEST(Java1201, BoatPackets) {
        Writer paddles;
        v763::WritePaddles(paddles, {true, false});
        EXPECT_EQ(paddles.bytes, (Bytes{1, 0})) << "independent paddle flags";

        Writer position;
        v763::WriteVehicle(position, {{1.25, -2.5, 10.0}, 12.25f, 0.f});
        const Bytes expected{0x3f, 0xf4, 0, 0, 0, 0, 0, 0, 0xc0, 0x04, 0, 0, 0, 0, 0, 0,
                             0x40, 0x24, 0, 0, 0, 0, 0, 0, 0x41, 0x44, 0, 0, 0, 0, 0, 0};
        EXPECT_EQ(position.bytes, expected) << "vehicle position and rotation from the 1.20.1 serializer";
    }

    TEST(Java1201, Movement) {
        MovementEncoder encoder;
        PositionLook pose;
        Writer packet;

        for (int i = 1; i < 20; ++i)
            EXPECT_FALSE(v763::Movement(encoder, pose, false, false, packet)) << "idle tick";

        EXPECT_EQ(v763::Movement(encoder, pose, false, false, packet), 0x14) << "twentieth tick";
        EXPECT_EQ(packet.bytes, Bytes(25)) << "stationary position bytes";

        packet.bytes.clear();
        pose.position[0] = 0.0002;
        EXPECT_FALSE(v763::Movement(encoder, pose, false, false, packet)) << "threshold equality";

        pose.position[0] = 0.00021;
        pose.yaw = 90;
        EXPECT_EQ(v763::Movement(encoder, pose, true, false, packet), 0x15) << "position and look";

        // Captured from the 1.20.1 client serializer for this exact pose.
        const Bytes expected{0x3f, 0x2b, 0x86, 0x6e, 0x43, 0xaa, 0x79, 0xbc, 0,    0, 0, 0, 0, 0, 0, 0, 0,
                             0,    0,    0,    0,    0,    0,    0,    0x42, 0xb4, 0, 0, 0, 0, 0, 0, 1};
        EXPECT_EQ(packet.bytes, expected) << "position and look bytes";

        Writer beforeUse;
        v763::WritePlayerPose(beforeUse, pose, true);
        EXPECT_EQ(beforeUse.bytes, expected) << "unconditional position and look before item use";

        packet.bytes.clear();
        EXPECT_EQ(v763::Movement(encoder, pose, false, true, packet), 0x17) << "ground transition";
        EXPECT_EQ(packet.bytes, Bytes{0}) << "ground transition bytes";
    }

    TEST(Java1201, Registry) {
        Writer packet;
        auto name = [&](std::string_view text) {
            packet.U16(text.size());
            packet.bytes.insert(packet.bytes.end(), text.begin(), text.end());
        };

        auto registry = [&](std::string_view key, std::string_view entry) {
            packet.U8(10);
            name(key);
            packet.U8(9);
            name("value");
            packet.U8(10);
            packet.U32(1);
            packet.U8(8);
            name("name");
            name(entry);
        };

        packet.Raw(Bytes{10, 0, 0});
        registry("minecraft:dimension_type", "minecraft:overworld");
        packet.U8(10);
        name("element");
        packet.U8(3);
        name("min_y");
        packet.U32(uint32_t(-64));
        packet.U8(3);
        name("height");
        packet.U32(384);
        packet.U8(1);
        name("has_skylight");
        packet.U8(1);
        packet.Raw(Bytes{0, 0, 0});

        registry("minecraft:worldgen/biome", "minecraft:forest");
        packet.U8(3);
        name("id");
        packet.U32(9);
        packet.Raw(Bytes{0, 0});

        registry("minecraft:trim_material", "example:pink");
        packet.U8(10);
        name("element");
        packet.U8(8);
        name("ingredient");
        name("minecraft:redstone");
        packet.Raw(Bytes{0, 0, 0});

        registry("minecraft:trim_pattern", "example:lines");
        packet.U8(10);
        name("element");
        packet.U8(8);
        name("template_item");
        name("minecraft:coast_armor_trim_smithing_template");
        packet.Raw(Bytes{0, 0, 0});

        registry("minecraft:chat_type", "minecraft:msg_command_outgoing");
        packet.U8(3);
        name("id");
        packet.U32(42);
        packet.U8(10);
        name("element");
        packet.U8(10);
        name("chat");
        packet.U8(8);
        name("translation_key");
        name("commands.message.display.outgoing");
        packet.U8(9);
        name("parameters");
        packet.U8(8);
        packet.U32(2);
        name("target");
        name("content");
        packet.U8(10);
        name("style");
        packet.U8(8);
        name("color");
        name("gray");
        packet.U8(1);
        name("italic");
        packet.U8(1);
        packet.Raw(Bytes{0, 0, 0, 0, 0, 0});

        Reader in{packet.bytes};
        v763::Dimensions dimensions;
        v763::Biomes biomes;
        v763::ChatTypes types;
        v763::TrimRegistry trims;
        EXPECT_TRUE(v763::Registry(in, dimensions, biomes, types, &trims)) << "registry payload";
        EXPECT_FALSE(in.Remaining());
        EXPECT_EQ(trims.patterns.at("minecraft:coast_armor_trim_smithing_template"), "example:lines")
            << "server-defined trim entries";
        EXPECT_EQ(trims.materials.at("minecraft:redstone"), "example:pink");

        const auto& overworld = dimensions.at("minecraft:overworld");
        EXPECT_EQ(overworld.bottom, -4) << "dimension limits";
        EXPECT_EQ(overworld.sections, 24);
        EXPECT_TRUE(overworld.sky);
        EXPECT_EQ(biomes.at(9), "minecraft:forest") << "dynamic biome ID";

        Writer whisper;
        whisper.String(R"({"text":"hello"})");
        whisper.Var(42);
        whisper.String(R"({"text":"Alice"})");
        whisper.U8(1);
        whisper.String(R"({"text":"Bob"})");

        Reader chat{whisper.bytes};
        RichChat line;
        bool visible = false;
        EXPECT_TRUE(v763::ReadChatLine(chat, types, std::nullopt, line, visible))
            << "registry selects target name, argument order and style";
        EXPECT_TRUE(visible);
        EXPECT_EQ(line.text, "§7§oYou whisper to Bob: hello");
    }

    void WriteNbtString(Writer& out, std::string_view text) {
        out.U16(text.size());
        out.bytes.insert(out.bytes.end(), text.begin(), text.end());
    }

    void WriteFace(Writer& out, std::string_view face, const std::string& text) {
        out.U8(10);
        WriteNbtString(out, face);
        out.U8(9);
        WriteNbtString(out, "messages");
        out.U8(8);
        out.U32(1);
        WriteNbtString(out, TextComponentJson(text));
        out.U8(0);
    }

    TEST(Java1201, RegistryKeepsWhatItUnderstands) {
        Writer packet;
        const auto text = [&](std::string_view name, std::string_view value) {
            packet.U8(8);
            WriteNbtString(packet, name);
            WriteNbtString(packet, value);
        };
        const auto number = [&](std::string_view name, int value) {
            packet.U8(3);
            WriteNbtString(packet, name);
            packet.U32(static_cast<uint32_t>(value));
        };
        const auto open = [&](std::string_view name) {
            packet.U8(10);
            WriteNbtString(packet, name);
        };
        const auto registry = [&](std::string_view name, uint32_t entries) {
            open(name);
            packet.U8(9);
            WriteNbtString(packet, "value");
            packet.U8(10);
            packet.U32(entries);
        };

        packet.Raw(Bytes{10, 0, 0});
        registry("dimension_type", 3);
        for (const int height : {256, 512}) {
            text("name", "example:hub");
            open("element");
            number("min_y", 0);
            number("height", height);
            packet.Raw(Bytes{0, 0});
        }
        text("name", "the_nether");
        open("element");
        packet.Raw(Bytes{0, 0, 0});

        registry("minecraft:worldgen/biome", 2);
        text("name", "example:without_id");
        packet.U8(0);
        text("name", "plains");
        number("id", 1);
        packet.Raw(Bytes{0, 0});

        registry("minecraft:chat_type", 2);
        number("id", 0);
        open("element");
        open("chat");
        packet.Raw(Bytes{0, 0, 0});
        number("id", 1);
        open("element");
        open("chat");
        text("translation_key", "chat.type.text");
        packet.U8(9);
        WriteNbtString(packet, "parameters");
        packet.U8(8);
        packet.U32(2);
        WriteNbtString(packet, "sender");
        WriteNbtString(packet, "content");
        packet.Raw(Bytes{0, 0, 0, 0, 0});

        Reader in{packet.bytes};
        v763::Dimensions dimensions;
        v763::Biomes biomes;
        v763::ChatTypes types;
        ASSERT_TRUE(v763::Registry(in, dimensions, biomes, types));
        EXPECT_FALSE(in.Remaining());
        EXPECT_EQ(dimensions.at("example:hub").sections, 16) << "the first of two equal names counts";
        EXPECT_EQ(dimensions.at("minecraft:the_nether").sections, 16) << "the size of the original";
        EXPECT_EQ(biomes, (v763::Biomes{{1, "minecraft:plains"}}));
        EXPECT_EQ(types.size(), 1);

        Writer message;
        message.String(R"({"text":"hello"})");
        message.Var(0);
        message.String(R"({"text":"Alice"})");
        message.U8(0);
        Reader chat{message.bytes};
        RichChat line;
        bool visible = false;
        EXPECT_TRUE(v763::ReadChatLine(chat, types, std::nullopt, line, visible))
            << "a type that was left out";
        EXPECT_EQ(line.text, "hello");

        packet.bytes.resize(packet.bytes.size() / 2);
        Reader damaged{packet.bytes};
        EXPECT_FALSE(v763::Registry(damaged, dimensions, biomes, types));
    }

    TEST(Java1201, Sections) {
        Writer data;
        data.U16(1);
        data.U8(5);
        data.Var(2);
        data.Var(0);
        data.Var(1);
        data.Var(342);
        for (int i = 0; i < 342; ++i)
            data.U64(i == 1 ? 1 : 0);

        data.U8(0);
        data.Var(4);
        data.Var(0);

        Writer column;
        column.Raw(Bytes{10, 0, 0, 0});
        column.Array(data.bytes);
        column.Var(0);

        Reader in{column.bytes};
        std::vector<v763::Section> sections;
        std::vector<v763::BlockEntityUpdate> updates;
        EXPECT_TRUE(v763::Sections(in, 1, sections, updates)) << "padded palette";
        EXPECT_EQ(sections[0].cells[12], 1) << "long boundary";
        EXPECT_EQ(sections[0].cells[11], 0);
        EXPECT_EQ(sections[0].biomes[63], 4) << "uniform biome";

        column.bytes.pop_back();
        Reader shortPacket{column.bytes};
        EXPECT_FALSE(v763::Sections(shortPacket, 1, sections, updates)) << "missing block entity count";

        column.Var(1);
        column.U8(0x5c);
        column.U16(uint16_t(-63));
        column.Var(7);
        column.Raw(Bytes{10, 0, 0});
        WriteFace(column, "front_text", "North");
        WriteFace(column, "back_text", "South");
        column.U8(0);

        Reader withSign{column.bytes};
        EXPECT_TRUE(v763::Sections(withSign, 1, sections, updates)) << "sign in chunk";
        ASSERT_EQ(updates.size(), 1);
        const auto& sign = updates.front();
        EXPECT_EQ(sign.x, 5) << "local sign coordinates";
        EXPECT_EQ(sign.z, 12);
        EXPECT_EQ(sign.y, -63);
        EXPECT_EQ(sign.data.Find("FrontText")->Find("Text")->StringOrEmpty(), "North");
        EXPECT_EQ(sign.data.Find("BackText")->Find("Text")->StringOrEmpty(), "South");

        Writer padded;
        padded.Raw(Bytes{10, 0, 0, 0});
        data.Raw(Bytes(15, 0));
        padded.Array(data.bytes);
        padded.Var(0);

        Writer light;
        light.Var(1);
        light.U64(2);
        light.Raw(Bytes{0, 0, 0, 1});
        light.Array(Bytes(2048, 0x3e));
        light.Var(0);

        v763::Light update;
        Reader input{light.bytes};
        EXPECT_TRUE(update.Read(input, 24)) << "sky mask";
        EXPECT_EQ(Nibble(update.data[0][1], 0), 14) << "sky nibbles";
        EXPECT_EQ(Nibble(update.data[0][1], 1), 3);

        padded.Raw(light.bytes);
        Reader paddedColumn{padded.bytes};
        EXPECT_TRUE(v763::Sections(paddedColumn, 1, sections, updates)) << "vanilla section array padding";
        EXPECT_EQ(sections[0].cells[12], 1)
            << "padded sections preserve block, biome and block entity alignment";
        EXPECT_EQ(sections[0].biomes[63], 4);
        EXPECT_TRUE(updates.empty());
        EXPECT_TRUE(update.Read(paddedColumn, 1)) << "light follows the declared section array";
        EXPECT_EQ(Nibble(update.data[0][1], 0), 14);

        padded.bytes.pop_back();
        Reader truncatedLight{padded.bytes};
        EXPECT_TRUE(v763::Sections(truncatedLight, 1, sections, updates))
            << "padding does not hide truncated lighting";
        EXPECT_FALSE(update.Read(truncatedLight, 1));

        constexpr uint16_t lava = 96;
        EXPECT_EQ(v763::BlockName(lava), "minecraft:lava") << "lava state in protocol 763";
        Writer floodedSection;
        floodedSection.U16(8192);
        floodedSection.U8(0);
        floodedSection.Var(lava);
        floodedSection.Var(0);
        floodedSection.U8(0);
        floodedSection.Var(4);
        floodedSection.Var(0);

        Writer floodedColumn;
        floodedColumn.Raw(Bytes{10, 0, 0, 0});
        floodedColumn.Array(floodedSection.bytes);
        floodedColumn.Var(0);

        Reader flooded{floodedColumn.bytes};
        EXPECT_TRUE(v763::Sections(flooded, 1, sections, updates))
            << "non-empty blocks and fluids both contribute to the section count";
        EXPECT_TRUE(std::ranges::all_of(sections[0].cells, [lava](auto state) {
            return state == lava;
        })) << "non-empty blocks and fluids both contribute to the section count";
    }

    TEST(Java1201, SlabPlacement) {
        size_t families = 0;
        for (int id = 1; id < 1255; ++id) {
            const auto name = v763::ItemName(id);
            if (!name.ends_with("_slab"))
                continue;

            ++families;
            const auto item = v763::ItemStack(id, 1);
            const auto placed = v763::PlaceSlab(name, 1, 0, 1, 1.0, false);
            EXPECT_GT(item.id, 0) << "slab placement preserves material";
            ASSERT_TRUE(placed);
            EXPECT_EQ(v763::BlockName(placed->state), name);
            const auto result = v763::PlaceSlab(name, placed->state, 0, 1, 0.5, false);
            ASSERT_TRUE(result) << "each matching pair produces a full slab";
            EXPECT_TRUE(result->atClick);
            EXPECT_EQ(v763::BlockName(result->state), name);
            EXPECT_TRUE(v763::Properties(result->state)->full);
        }
        EXPECT_EQ(families, 57) << "all slab items from the 1.20.1 registry";

        const auto oak = "minecraft:oak_slab";
        const auto side = v763::PlaceSlab(oak, 1, 0, 3, 0.5, false);
        ASSERT_TRUE(side) << "slab midpoint belongs to lower half";
        EXPECT_FALSE(side->atClick);
        EXPECT_EQ(side->state, 11024);

        const auto above = v763::PlaceSlab(oak, 1, 0, 3, 0.500000001, false);
        ASSERT_TRUE(above) << "slab placement retains double hit precision";
        EXPECT_EQ(above->state, 11022);
        const auto submerged = v763::PlaceSlab(oak, 1, 80, 1, 1, false);
        ASSERT_TRUE(submerged) << "bottom slab keeps source water";
        EXPECT_EQ(submerged->state, 11023);
        const auto flowing = v763::PlaceSlab(oak, 1, 81, 0, 0, false);
        ASSERT_TRUE(flowing) << "top slab displaces flowing water";
        EXPECT_EQ(flowing->state, 11022);

        const auto merged = v763::PlaceSlab(oak, 11023, UINT16_MAX, 1, 0.5, false);
        ASSERT_TRUE(merged) << "merge clears water before acknowledgement";
        EXPECT_TRUE(merged->atClick);
        EXPECT_EQ(merged->state, 11026);
        const auto beside = v763::PlaceSlab(oak, 11024, 0, 2, 0.5, false);
        ASSERT_TRUE(beside) << "lower hit beside a lower slab";
        EXPECT_FALSE(beside->atClick);
        EXPECT_EQ(beside->state, 11024);
        const auto sideMerge = v763::PlaceSlab(oak, 11021, 0, 4, 0.5, false);
        ASSERT_TRUE(sideMerge) << "lower side merges top slab";
        EXPECT_TRUE(sideMerge->atClick);
        EXPECT_EQ(sideMerge->state, 11026);

        const auto cherry = v763::PlaceSlab("minecraft:cherry_slab", 1, 11054, 2, 0.3, false);
        ASSERT_TRUE(cherry) << "adjacent modern slab becomes double";
        EXPECT_FALSE(cherry->atClick);
        EXPECT_EQ(cherry->state, 11056);
        EXPECT_FALSE(v763::PlaceSlab(oak, 1, 11054, 2, 0.3, false)) << "different wood cannot merge";
        EXPECT_FALSE(v763::PlaceSlab(oak, 1, UINT16_MAX, 4, 0.1, false)) << "unloaded adjacent state";
        EXPECT_FALSE(v763::PlaceSlab(oak, 1, 11026, 4, 0.1, false)) << "no third slab";
        EXPECT_FALSE(v763::PlaceSlab("minecraft:stone", 1, 0, 0, 0, false)) << "non-slab item";

        const auto* wet = v763::Properties(11023);
        const auto* dry = v763::Properties(11026);
        ASSERT_TRUE(wet) << "prediction changes fluid contact";
        EXPECT_EQ(wet->fluid, 1);
        ASSERT_TRUE(dry);
        EXPECT_EQ(dry->fluid, 0);
        const auto lower = v763::Boxes(wet->collision);
        const auto full = v763::Boxes(dry->collision);
        ASSERT_EQ(lower.size(), 1) << "predicted slab merge changes collision height";
        EXPECT_EQ(lower.front()[4], 0.5);
        ASSERT_EQ(full.size(), 1);
        EXPECT_EQ(full.front()[4], 1);
    }

    TEST(Java1201, Prediction) {
        v763::BlockPredictions pending;
        const v763::BlockLocation first{-1, -64, 1};
        const v763::BlockLocation second{1, 260, 3};
        const std::array<double, 3> origin{-1.75, -63.125, 1.5};
        const std::array<double, 3> later{2.25, 260.5, 3.75};
        pending.Predict(first, 1, {12, 16}, origin);
        pending.Predict(first, 2, {0, 0}, later);
        pending.Predict(second, 3, {0, 0}, later);
        EXPECT_TRUE(pending.Acknowledge(1).empty()) << "newer prediction retained";

        const auto restored = pending.Acknowledge(2);
        ASSERT_EQ(restored.size(), 1) << "restore original state";
        EXPECT_EQ(restored.front().block.local, 12);
        EXPECT_EQ(restored.front().position, first) << "repeated actions keep the initial player position";
        EXPECT_EQ(restored.front().playerPosition, origin);
        EXPECT_FALSE(pending.Update(first, {})) << "released position";
        EXPECT_TRUE(pending.Update(second, {23, 48, 2874})) << "defer server correction";

        const auto corrected = pending.Acknowledge(3);
        ASSERT_EQ(corrected.size(), 1) << "apply server correction";
        EXPECT_EQ(corrected.front().block.raw, 48);

        EXPECT_EQ(corrected.front().block.wireState, 2874)
            << "keep server collision state until acknowledgement";

        EXPECT_EQ(corrected.front().position, second)
            << "server update preserves the second block's own rollback position";
        EXPECT_EQ(corrected.front().playerPosition, later);

        pending.Predict(first, 4, {12, 16}, later);
        pending.Forget(-1, 0);
        EXPECT_TRUE(pending.Acknowledge(4).empty()) << "discard prediction in unloaded chunk";
    }

    TEST(Java1201, MapAndCompletion) {
        EXPECT_EQ(v763::MapPixel(0), 0) << "transparent map colors";
        EXPECT_EQ(v763::MapPixel(248), 0);
        EXPECT_EQ(v763::MapPixel(6), 0xff7fb238) << "ARGB channel order";
        EXPECT_EQ(v763::MapPixel(18), 0xffff0000);
        EXPECT_EQ(v763::MapPixel(144), 0xff937c71) << "extended map palette";
        EXPECT_EQ(v763::MapPixel(246), 0xff7fa796);

        const Bytes map{2, 1, 0, 1, 1, 4, 0xfe, 2, 8, 0, 2, 1, 4, 3, 2, 1, 2};
        Reader data{map};
        MapPatch patch;
        bool icons = false;
        EXPECT_TRUE(v763::ReadMap(data, patch, icons)) << "map with decorations";
        EXPECT_TRUE(icons);
        ASSERT_EQ(patch.icons.size(), 1) << "map signed coordinate";
        EXPECT_EQ(patch.icons.front().x, -2);
        EXPECT_EQ(patch.pixels, (Bytes{1, 2})) << "map patch";
        EXPECT_EQ(patch.x, 4);
        EXPECT_EQ(patch.y, 3);

        Writer suggestions;
        suggestions.Var(1);
        suggestions.Var(2);
        suggestions.Var(1);
        suggestions.String("help");
        suggestions.U8(0);

        std::vector<std::string> values;
        Reader input{suggestions.bytes};
        EXPECT_TRUE(v763::ReadSuggestions(input, "/he", values)) << "command suggestions";
        ASSERT_EQ(values.size(), 1) << "command prefix preserved";
        EXPECT_EQ(values.front(), "/help");
    }

    TEST(Java1201, Screens) {
        Writer packet;
        packet.Var(1);
        EXPECT_TRUE(v763::WriteItem(packet, MakeStack(1, 10, 0))) << "merchant input";
        EXPECT_TRUE(v763::WriteItem(packet, MakeStack(4, 1, 0))) << "merchant output";
        packet.U8(0);
        packet.U8(0);
        packet.U32(1);
        packet.U32(8);
        packet.U32(0);
        packet.U32(uint32_t(-2));
        packet.F32(0.25f);
        packet.U32(2);
        packet.Var(1);
        packet.Var(0);
        packet.U8(1);
        packet.U8(1);

        std::vector<Trade> offers;
        Reader input{packet.bytes};
        EXPECT_TRUE(v763::ReadOffers(input, offers)) << "merchant offers";
        ASSERT_EQ(offers.size(), 1);
        EXPECT_EQ(offers[0].buy.count, 13) << "demand and special price";
        EXPECT_FALSE(offers[0].hasSecond);

        Writer sign;
        EXPECT_TRUE(v763::WriteSign(sign, 1, -64, 3, false, "A\nB")) << "back of sign";
        Reader lines{sign.bytes};
        EXPECT_EQ(lines.U64(), v763::Position(1, -64, 3)) << "back face";
        EXPECT_EQ(lines.U8(), 0);
        EXPECT_EQ(lines.String(), "A") << "sign text";
        EXPECT_EQ(lines.String(), "B");
        EXPECT_TRUE(lines.String().empty()) << "four lines";
        EXPECT_TRUE(lines.String().empty());
        EXPECT_TRUE(lines.ok);
        EXPECT_FALSE(lines.Remaining());
    }

    TEST(Java1201, ItemUse) {
        using v763::UseDuration;
        using v763::UseInAir;
        using v763::UseResult;

        for (int id = 0; id < 1255; ++id) {
            const auto* entry = v763::ItemProperties(id);
            ASSERT_TRUE(entry) << "item registry round trip";
            EXPECT_EQ(v763::ItemId(v763::ItemName(id)), id);
            EXPECT_TRUE(!entry->alwaysEdible || entry->edible) << "food property consistency";
        }

        EXPECT_EQ(UseDuration("minecraft:brush", {}), 200);
        EXPECT_EQ(UseInAir("minecraft:brush", {}, {}), UseResult::Pass) << "brush needs a block";
        for (int tick = 1; tick <= 200; ++tick) {
            const auto sound = v763::BrushSound("minecraft:suspicious_sand", tick - 1);
            EXPECT_TRUE((tick % 10 == 5) ? sound == "item.brush.brushing.sand" : sound.empty())
                << "brush rhythm";
        }

        EXPECT_EQ(v763::BrushSound("minecraft:suspicious_gravel", 4), "item.brush.brushing.gravel");
        EXPECT_EQ(v763::BrushSound("minecraft:stone", 14), "item.brush.brushing.generic");
        EXPECT_EQ(UseDuration("minecraft:goat_horn", {}), 140) << "horn use and cooldown";
        EXPECT_EQ(UseInAir("minecraft:goat_horn", {}, {}), UseResult::Start) << "start playing the horn";
        v763::Tags horns;
        horns["minecraft:instrument"]["minecraft:goat_horns"] = {4, 1, 0};
        EXPECT_EQ(v763::HornInstrument("", horns), 4) << "first instrument from server tag";
        EXPECT_EQ(v763::HornInstrument("sing_goat_horn", horns), 1) << "explicit instrument overrides tag";
        auto horn = Nbt::MakeCompound();
        horn.Set("instrument", Nbt::MakeString("minecraft:dream_goat_horn"));
        const auto hornStack = EncodeSlot(4096 + v763::ItemId("minecraft:goat_horn"), 1, 0, &horn);
        EXPECT_EQ(v763::HornInstrument(v763::DescribeItem(hornStack).instrument, horns), 7) << "horn NBT";
        horns["minecraft:instrument"]["minecraft:goat_horns"].clear();
        EXPECT_LT(v763::HornInstrument("", horns), 0) << "empty horn tag";
        EXPECT_LT(v763::HornInstrument("custom:sing_goat_horn", horns), 0) << "unknown horn instrument";

        EXPECT_EQ(UseDuration("minecraft:dried_kelp", {}), 16) << "fast food duration";
        EXPECT_EQ(UseDuration("minecraft:honey_bottle", {}), 40) << "honey drink duration";
        EXPECT_EQ(UseDuration("minecraft:shield", {}), 72000);
        EXPECT_EQ(UseDuration("minecraft:spyglass", {}), 1200);
        EXPECT_EQ(UseDuration("minecraft:crossbow", {{kDisplayOnlyEnchant + 35, 3}}), 13)
            << "quick charge reduces default duration";
        EXPECT_EQ(UseDuration("minecraft:iron_sword", {}), 0) << "modern sword cannot block";

        EXPECT_EQ(UseInAir("minecraft:apple", {}, {}), UseResult::Pass) << "ordinary food at full hunger";
        EXPECT_EQ(UseInAir("minecraft:glow_berries", {}, {.hunger = 19}), UseResult::Start)
            << "edible berries";
        EXPECT_EQ(UseInAir("minecraft:suspicious_stew", {}, {}), UseResult::Start) << "always edible stew";
        EXPECT_EQ(UseInAir("minecraft:golden_apple", {}, {.invulnerable = true}), UseResult::Pass)
            << "invulnerable player cannot eat";
        EXPECT_EQ(UseInAir("minecraft:honey_bottle", {}, {}), UseResult::Start) << "honey bypasses hunger";
        EXPECT_EQ(UseInAir("minecraft:shield", {}, {}), UseResult::Start) << "raise a shield";
        EXPECT_EQ(UseInAir("minecraft:splash_potion", {}, {}), UseResult::Throw)
            << "throw instead of drinking";
        EXPECT_EQ(UseInAir("minecraft:lingering_potion", {}, {}), UseResult::Throw);
        EXPECT_EQ(UseInAir("minecraft:bow", {}, {}), UseResult::Pass) << "bow needs ammunition";
        EXPECT_EQ(UseInAir("minecraft:bow", {}, {.creative = true}), UseResult::Start);
        EXPECT_EQ(UseInAir("minecraft:crossbow", {}, {.heldRocket = true}), UseResult::Start)
            << "crossbow accepts rockets from the other hand";

        v763::ItemDetails details;
        details.charged = true;
        EXPECT_EQ(UseInAir("minecraft:crossbow", details, {}), UseResult::Consume)
            << "already charged crossbow";

        details = {};
        details.display.enchants.emplace_back(kDisplayOnlyEnchant + 30, 1);
        EXPECT_EQ(UseInAir("minecraft:trident", details, {}), UseResult::Pass) << "dry riptide";
        EXPECT_EQ(UseInAir("minecraft:trident", details, {.wet = true}), UseResult::Start) << "wet riptide";
        details.damage = v763::ItemProperties(1139)->durability - 1;
        EXPECT_EQ(UseInAir("minecraft:trident", details, {.wet = true}), UseResult::Pass)
            << "last durability point";
    }

    TEST(Java1201, Actions) {
        // Serialized by the 1.20.1 client for the same sequence and hand.
        Writer use;
        v763::WriteUseItem(use, true, 301);
        EXPECT_EQ(use.bytes, (Bytes{1, 0xad, 2})) << "offhand use";

        Writer swap;
        v763::WriteAction(swap, 6, 0, 0, 0, 0, 0);
        EXPECT_EQ(swap.bytes, (Bytes{6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})) << "swap hands";

        Writer dig;
        v763::WriteAction(dig, 0, -1, -64, 1, 1, 1);
        EXPECT_EQ(dig.bytes, (Bytes{0, 0xff, 0xff, 0xff, 0xc0, 0, 0, 0x1f, 0xc0, 1, 1})) << "dig below zero";
    }

    TEST(Java1201, ChatHistory) {
        v763::ChatHistory history;
        history.Track(Bytes(256, 1), true);
        history.Track(Bytes(256, 1), true);
        history.Track(Bytes(256, 2), false);
        history.Track(Bytes(256, 3), true);

        Writer update;
        history.WriteUpdate(update);
        EXPECT_EQ(update.bytes, (Bytes{3, 0, 0, 0x0a})) << "reference chat acknowledgement";

        Writer retry;
        history.WriteUpdate(retry);
        EXPECT_EQ(retry.bytes, update.bytes) << "failed send retains pending acknowledgements";
        history.CommitUpdate();

        Writer unchanged;
        history.WriteUpdate(unchanged);
        EXPECT_EQ(unchanged.bytes, (Bytes{0, 0, 0, 0x0a})) << "acknowledgement retained after offset reset";

        for (int i = 0; i < 65; ++i)
            EXPECT_EQ(history.Track(Bytes(256, i), true), (i == 64))
                << "standalone acknowledgement threshold";

        Writer ack;
        history.WriteOffset(ack);
        EXPECT_EQ(ack.bytes, Bytes{0x41}) << "standalone chat acknowledgement";
    }

    TEST(Java1201, RegistryTraits) {
        for (uint32_t state = 0; state < 24135; ++state) {
            const auto* entry = v763::Properties(state);
            ASSERT_TRUE(entry) << "matching state registry";
            EXPECT_FALSE(v763::BlockName(state).empty());
            EXPECT_EQ(v763::Boxes(entry->collision).size(), entry->collision.count) << "collision range";
            EXPECT_EQ(v763::Boxes(entry->outline).size(), entry->outline.count) << "outline range";
            EXPECT_LE(entry->fluid, 2) << "fluid range";
            EXPECT_GE(entry->fluidHeight, 0);
            EXPECT_LE(entry->fluidHeight, 1);
        }

        EXPECT_FALSE(v763::Properties(24135)) << "unregistered state";
        EXPECT_FALSE(v763::ItemProperties(1255)) << "unregistered item";
        EXPECT_FALSE(v763::DimensionsForEntity(124)) << "unregistered entity";
        EXPECT_EQ(v763::DimensionsForEntity(13)->width, 1.375f) << "chest boat width";
        EXPECT_EQ(v763::DimensionsForEntity(49)->height, 1.6f) << "horse height";
        EXPECT_EQ(StackLimit(4096 + 746), 1) << "boat and honey bottle limits";
        EXPECT_EQ(StackLimit(4096 + 1173), 16);
        EXPECT_TRUE(Damageable(4096 + 804)) << "netherite tool";
        EXPECT_EQ(v763::ItemProperties(804)->durability, 2031);
        EXPECT_FALSE(Damageable(4096 + 1152)) << "unstackable item without durability";

        v763::Tags tags;
        const auto id = v763::BlockIdForState(1);
        tags["minecraft:block"]["minecraft:mineable/pickaxe"] = {id};
        perlin::physics::java189::MiningConditions input;
        input.item = "minecraft:netherite_pickaxe";
        EXPECT_EQ(v763::MiningProgress(1, tags, input), 9.f / 1.5f / 30.f) << "modern tool speed";
        input.item = "minecraft:wooden_pickaxe";
        tags["minecraft:block"]["minecraft:needs_stone_tool"] = {id};
        EXPECT_EQ(v763::MiningProgress(1, tags, input), 2.f / 1.5f / 100.f) << "insufficient tool tier";
        EXPECT_EQ(v763::MiningProgress(1, {}, input), 1.f / 1.5f / 100.f) << "removed mining tag";
    }

    TEST(Java1201, PortalAxes) {
        EXPECT_EQ(v763::CollisionState(5865, 16), (90 << 4) + 1);
        EXPECT_EQ(v763::CollisionState(5866, 16), (90 << 4) + 2);
    }

    TEST(Java1201, BlockStates) {
        EXPECT_EQ(v763::CollisionState(95, 9 << 4), (9 << 4) + 15) << "flowing water depth";
        EXPECT_TRUE(v763::CollisionState(96, 11 << 4) == 11 << 4) << "lava source";
        EXPECT_EQ(v763::CollisionState(5779, 16), (78 << 4) + 7) << "eight snow layers";
        EXPECT_EQ(v763::CollisionState(2874, 53 << 4), (53 << 4) + 7) << "north upper stairs";
        EXPECT_TRUE(v763::CollisionState(2953, 53 << 4) == 53 << 4) << "east lower stairs";
        EXPECT_EQ(v763::CollisionState(4661, 65 << 4), (65 << 4) + 5) << "east ladder";
        EXPECT_EQ(v763::CollisionState(11021, 126 << 4), (126 << 4) + 8) << "top slab";
        EXPECT_TRUE(v763::CollisionState(11026, 126 << 4) == 125 << 4) << "double slab";
        EXPECT_EQ(v763::CollisionState(4590, 16), (64 << 4) + 8) << "upper door hinge";
        EXPECT_EQ(v763::CollisionState(4653, 16), (64 << 4)) << "lower closed door facing east";
        EXPECT_EQ(v763::CollisionState(5962, 16), (96 << 4) + 12) << "open top trapdoor";
        EXPECT_EQ(v763::CollisionState(6997, 16), (107 << 4) + 6) << "open fence gate";
        EXPECT_TRUE(v763::CollisionState(12372, 16) == 60 << 4) << "dirt path surface";
        EXPECT_EQ(v763::CollisionState(1, 16), 16) << "ordinary full block";
    }

    TEST(Java1201, Teams) {
        Writer packet;
        packet.String("blue");
        packet.U8(0);
        packet.String(R"({"text":"Blue"})");
        packet.U8(3);
        packet.String("always");
        packet.String("never");
        packet.Var(9);
        packet.String(R"({"text":"["})");
        packet.String(R"({"text":"]"})");
        packet.Var(1);
        packet.String("Perlin");

        TeamUpdate team;
        Reader input{packet.bytes};
        EXPECT_TRUE(v763::ReadTeamUpdate(input, team)) << "team creation";
        EXPECT_EQ(team.display, "Blue");
        EXPECT_EQ(team.color, 9);
        EXPECT_EQ(team.prefix, "[") << "team formatting";
        EXPECT_EQ(team.suffix, "]");
        ASSERT_EQ(team.members.size(), 1) << "team membership";
        EXPECT_EQ(team.members[0], "Perlin");

        packet.bytes.pop_back();
        Reader partial{packet.bytes};
        EXPECT_FALSE(v763::ReadTeamUpdate(partial, team)) << "truncated team";
    }

    TEST(Java1201, ItemDetails) {
        auto tag = Nbt::MakeCompound();
        auto display = Nbt::MakeCompound();
        display.Set("Name", Nbt::MakeString(TextComponentJson("Pick")));
        tag.Set("display", std::move(display));
        tag.Set("Damage", Nbt::MakeShort(19));
        auto enchants = Nbt::MakeList(Nbt::Compound);
        auto enchant = Nbt::MakeCompound();
        enchant.Set("id", Nbt::MakeString("minecraft:efficiency"));
        enchant.Set("lvl", Nbt::MakeShort(4));
        enchants.list.push_back(enchant);
        enchant.Set("id", Nbt::MakeString("custom:efficiency"));
        enchants.list.push_back(enchant);
        tag.Set("Enchantments", enchants);

        const auto pick = EncodeSlot(278, 1, 0, &tag);
        const auto info = v763::DescribeItem(pick);
        EXPECT_EQ(info.damage, 19) << "damage and component name";
        EXPECT_EQ(info.tags, 3);
        EXPECT_EQ(info.display.name, "Pick");
        EXPECT_TRUE(info.enchanted) << "namespaced enchantment";
        ASSERT_EQ(info.display.enchants.size(), 1);
        EXPECT_EQ(info.display.enchants.front(), (std::pair{32, 4}));
        EXPECT_EQ(pick.damage, 0) << "display preserves wire NBT";
        EXPECT_EQ(EncodeSlot(278, 1, 0, &tag), pick);

        auto book = Nbt::MakeCompound();
        book.Set("StoredEnchantments", enchants);
        const auto stored = v763::DescribeItem(EncodeSlot(403, 1, 0, &book));
        EXPECT_TRUE(stored.enchanted) << "stored enchantments";
        EXPECT_EQ(stored.display.enchants, info.display.enchants);
    }

    Slot MenuStack(std::string_view name, int count = 1) {
        int id = 1;
        while (!v763::ItemName(id).empty() && v763::ItemName(id) != name)
            ++id;

        EXPECT_EQ(v763::ItemName(id), name) << "menu item in 1.20.1 registry";
        Writer packet;
        packet.U8(1);
        packet.Var(id);
        packet.U8(count);
        packet.U8(0);

        Reader in{packet.bytes};
        Slot stack;
        EXPECT_TRUE(v763::ReadItem(in, stack)) << "decode menu item";
        return stack;
    }

    Slot Ingredient(std::string_view shortName, const Nbt& tag) {
        const auto stack = MenuStack("minecraft:" + std::string(shortName));
        return EncodeSlot(stack.id, 1, stack.damage, &tag);
    }

    Slot Special(std::string_view type, std::initializer_list<Slot> items, bool expandable = false) {
        std::array<Slot, 9> grid;
        EXPECT_LE(items.size(), grid.size()) << "valid test recipe";
        std::ranges::copy(items, grid.begin());
        v763::RecipeBook book;
        auto& recipe = book.recipes.emplace_back();
        recipe.type = type == "decorated_pot" ? "minecraft:crafting_decorated_pot"
                                              : "minecraft:crafting_special_" + std::string(type);
        return book.SpecialResult(grid, expandable);
    }

    TEST(Java1201, SpecialRecipes) {
        const auto red = MenuStack("minecraft:red_dye");
        const auto blue = MenuStack("minecraft:blue_dye");
        const auto helmet = MenuStack("minecraft:leather_helmet");
        auto result = Special("armordye", {helmet, red, blue});
        EXPECT_EQ(v763::DescribeItem(result).display.color, 11359128) << "dye brightness from client";
        auto tag = Nbt::MakeCompound();
        auto display = Nbt::MakeCompound();
        display.Set("color", Nbt::MakeShort(1000));
        tag.Set("display", display);
        result =
            Special("armordye", {Ingredient("leather_horse_armor", tag), MenuStack("minecraft:white_dye")});
        EXPECT_EQ(v763::DescribeItem(result).display.color, 8159731) << "existing color contributes to mix";
        EXPECT_TRUE(Empty(Special("armordye", {helmet, helmet, red}))) << "reject second leather item";

        tag = Nbt::MakeCompound();
        tag.Set("Custom", Nbt::MakeShort(1));
        result = Special("shulkerboxcoloring", {Ingredient("red_shulker_box", tag), blue});
        EXPECT_EQ(v763::SlotName(result), "minecraft:blue_shulker_box") << "shulker color retains contents";
        EXPECT_EQ(SlotNbt(result), tag);

        tag.Set("generation", Nbt::MakeShort(1));
        const auto blank = MenuStack("minecraft:writable_book", 5);
        result = Special("bookcloning", {Ingredient("written_book", tag), blank, blank});
        EXPECT_EQ(result.count, 2) << "copies count occupied slots";
        EXPECT_EQ(SlotNbt(result)->Find("generation")->i, 2);
        EXPECT_TRUE(Empty(Special("bookcloning", {result, blank}))) << "do not copy second generation";

        Inventory crafting;
        crafting.takeCraftingResult = v763::TakeCraftingResult;
        crafting.Open(1, {WindowKind::Workbench, 10});
        crafting.container[0] = result;
        crafting.container[1] = Ingredient("written_book", tag);
        crafting.container[2] = blank;
        crafting.container[3] = blank;
        crafting.Click(0, 0, 0, false);
        EXPECT_EQ(crafting.cursor, result) << "keep written book and wait for server output";
        EXPECT_EQ(crafting.container[1], Ingredient("written_book", tag));
        EXPECT_EQ(crafting.container[2].count, 4);
        EXPECT_EQ(crafting.container[3].count, 4);
        EXPECT_TRUE(Empty(crafting.container[0]));

        const auto paper = MenuStack("minecraft:paper");
        tag = Nbt::MakeCompound();
        tag.Set("map", Nbt::MakeShort(12));
        const auto filled = Ingredient("filled_map", tag);
        const auto empty = MenuStack("minecraft:map");
        result = Special("mapcloning", {filled, empty, empty});
        EXPECT_EQ(result.count, 3) << "map copies include original";
        EXPECT_EQ(v763::DescribeItem(result).map, 12);
        const auto ring = {paper, paper, paper, paper, filled, paper, paper, paper, paper};
        EXPECT_TRUE(Empty(Special("mapextending", ring))) << "unknown or explorer map cannot expand";
        result = Special("mapextending", ring, true);
        EXPECT_EQ(SlotNbt(result)->Find("map_scale_direction")->i, 1) << "defer new map ID to server";

        auto patterns = Nbt::MakeList(Nbt::Compound);
        auto pattern = Nbt::MakeCompound();
        pattern.Set("Pattern", Nbt::MakeString("cr"));
        patterns.list.push_back(pattern);
        auto block = Nbt::MakeCompound();
        block.Set("Patterns", patterns);
        tag = Nbt::MakeCompound();
        tag.Set("BlockEntityTag", block);
        const auto banner = Ingredient("red_banner", tag);
        EXPECT_EQ(Special("bannerduplicate", {MenuStack("minecraft:red_banner"), banner}), banner)
            << "banner duplication preserves source patterns";
        EXPECT_TRUE(Empty(Special("bannerduplicate", {MenuStack("minecraft:blue_banner"), banner})))
            << "different banner bases";
        result = Special("shielddecoration", {MenuStack("minecraft:shield"), banner});
        const auto shield = SlotNbt(result);
        ASSERT_TRUE(shield) << "red shield base";
        EXPECT_EQ(shield->Find("BlockEntityTag")->Find("Base")->i, 14);
        EXPECT_TRUE(Empty(Special("shielddecoration", {result, banner}))) << "reject decorated shield";

        crafting.Close();
        crafting.hasOffhand = true;
        crafting.player[0] = banner;
        crafting.player[1] = banner;
        crafting.player[2] = MenuStack("minecraft:red_banner", 3);
        EXPECT_TRUE(crafting.SwapOffhand(0)) << "offhand pickup keeps patterned banner";
        EXPECT_EQ(crafting.player[45], banner);
        EXPECT_EQ(crafting.player[1], banner);
        EXPECT_EQ(crafting.player[2].count, 2);
        EXPECT_TRUE(Empty(crafting.player[0]));

        crafting.player[0] = MenuStack("minecraft:cake");
        crafting.player[1] = MenuStack("minecraft:milk_bucket");
        crafting.player[2] = MenuStack("minecraft:sugar");
        crafting.Click(0, 0, 1, false);
        EXPECT_EQ(v763::SlotName(crafting.player[1]), "minecraft:bucket")
            << "shift pickup leaves an empty bucket";
        EXPECT_TRUE(Empty(crafting.player[2]));

        const auto brick = MenuStack("minecraft:brick");
        const auto angler = MenuStack("minecraft:angler_pottery_sherd");
        const auto heart = MenuStack("minecraft:heart_pottery_sherd");
        result = Special("decorated_pot", {{}, angler, {}, brick, {}, heart, {}, brick});
        const auto pot = SlotNbt(result);
        const auto& sherds = pot->Find("BlockEntityTag")->Find("sherds")->list;
        ASSERT_EQ(sherds.size(), 4) << "pot decoration order";
        EXPECT_EQ(sherds[0].s, v763::SlotName(angler));
        EXPECT_EQ(sherds[2].s, v763::SlotName(heart));

        const auto powder = MenuStack("minecraft:gunpowder");
        result =
            Special("firework_star", {powder, red, blue, MenuStack("minecraft:fire_charge"),
                                      MenuStack("minecraft:glowstone_dust"), MenuStack("minecraft:diamond")});
        const auto star = SlotNbt(result);
        const auto* burst = star->Find("Explosion");
        EXPECT_EQ(burst->Find("Type")->i, 1) << "firework star data";
        EXPECT_TRUE(burst->Find("Trail")->i);
        EXPECT_TRUE(burst->Find("Flicker")->i);
        EXPECT_EQ(burst->Find("Colors")->ints, (std::vector<int32_t>{11743532, 2437522}));
        result = Special("firework_star_fade", {result, MenuStack("minecraft:yellow_dye")});
        EXPECT_EQ(SlotNbt(result)->Find("Explosion")->Find("FadeColors")->ints.front(), 14602026)
            << "star fade color";
        result = Special("firework_rocket", {paper, powder, powder, result});
        const auto rocket = SlotNbt(result);
        EXPECT_EQ(result.count, 3) << "rocket payload";
        EXPECT_EQ(rocket->Find("Fireworks")->Find("Flight")->i, 2);
        EXPECT_EQ(rocket->Find("Fireworks")->Find("Explosions")->list.size(), 1);
        EXPECT_TRUE(Empty(Special("firework_rocket", {paper, powder, powder, powder, powder})))
            << "rocket powder limit";

        tag = Nbt::MakeCompound();
        tag.Set("Damage", Nbt::MakeShort(220));
        auto enchants = Nbt::MakeList(Nbt::Compound);
        auto curse = Nbt::MakeCompound();
        curse.Set("id", Nbt::MakeString("minecraft:vanishing_curse"));
        curse.Set("lvl", Nbt::MakeShort(1));
        enchants.list.push_back(curse);
        tag.Set("Enchantments", enchants);
        auto sword = Ingredient("iron_sword", tag);
        tag.Set("Damage", Nbt::MakeShort(210));
        result = Special("repairitem", {sword, Ingredient("iron_sword", tag)});
        EXPECT_EQ(v763::DescribeItem(result).damage, 168) << "repair bonus and curse retention";
        EXPECT_EQ(*SlotNbt(result)->Find("Enchantments"), enchants);

        result = Special("suspiciousstew",
                         {MenuStack("minecraft:bowl"), MenuStack("minecraft:red_mushroom"),
                          MenuStack("minecraft:brown_mushroom"), MenuStack("minecraft:dandelion")});
        const auto stew = SlotNbt(result);
        const auto& effect = stew->Find("Effects")->list.front();
        EXPECT_EQ(effect.Find("EffectId")->i, 23) << "stew effect ticks";
        EXPECT_EQ(effect.Find("EffectDuration")->i, 7);

        tag = Nbt::MakeCompound();
        tag.Set("Potion", Nbt::MakeString("minecraft:poison"));
        const auto potion = Ingredient("lingering_potion", tag);
        const auto arrow = MenuStack("minecraft:arrow");
        result = Special("tippedarrow", {arrow, arrow, arrow, arrow, potion, arrow, arrow, arrow, arrow});
        EXPECT_EQ(result.count, 8) << "tipped arrow potion";
        EXPECT_EQ(v763::SlotName(result), "minecraft:tipped_arrow");
        EXPECT_EQ(SlotNbt(result), tag);
    }

    TEST(Java1201, SmithingResult) {
        auto tag = Nbt::MakeCompound();
        tag.Set("Damage", Nbt::MakeShort(9));
        const auto helm = Ingredient("diamond_helmet", tag);
        const auto upgrade = MenuStack("minecraft:netherite_upgrade_smithing_template");
        const auto ingot = MenuStack("minecraft:netherite_ingot");
        v763::RecipeBook book;
        auto& recipe = book.recipes.emplace_back();
        recipe.type = "minecraft:smithing_transform";
        recipe.ingredients = {{upgrade}, {helm}, {ingot}};
        recipe.result = MenuStack("minecraft:netherite_helmet");
        std::array inputs{upgrade, helm, ingot};
        const auto upgraded = book.SmithingResult(inputs, {}, {});
        EXPECT_EQ(upgraded.id, recipe.result.id) << "smithing preserves base tags";
        EXPECT_EQ(SlotNbt(upgraded), tag);
        std::swap(inputs[0], inputs[2]);
        EXPECT_TRUE(Empty(book.SmithingResult(inputs, {}, {}))) << "smithing order";

        const auto coast = MenuStack("minecraft:coast_armor_trim_smithing_template");
        const auto gem = MenuStack("minecraft:redstone");
        inputs = {coast, helm, gem};
        recipe.type = "minecraft:smithing_trim";
        recipe.ingredients = {{coast}, {helm}, {gem}};
        v763::TrimRegistry trims;
        trims.patterns["minecraft:coast_armor_trim_smithing_template"] = "example:lines";
        trims.materials["minecraft:redstone"] = "example:pink";
        EXPECT_TRUE(Empty(book.SmithingResult(inputs, trims, {}))) << "require trimmable armor tag";
        const std::array trimmable{uint32_t(v763::ItemId("minecraft:diamond_helmet"))};
        auto decorated = book.SmithingResult(inputs, trims, trimmable);
        const auto trim = SlotNbt(decorated);
        ASSERT_TRUE(trim) << "use registry trim and preserve damage";
        EXPECT_EQ(trim->Find("Trim")->Find("material")->s, "example:pink");
        EXPECT_EQ(trim->Find("Trim")->Find("pattern")->s, "example:lines");
        EXPECT_EQ(trim->Find("Damage")->i, 9);
        inputs[1] = decorated;
        EXPECT_TRUE(Empty(book.SmithingResult(inputs, trims, trimmable))) << "duplicate trim has no result";
    }

    TEST(Java1201, Workstations) {
        for (int id = 0; id < 24; ++id)
            EXPECT_TRUE(v763::MenuLayout(id).has_value()) << "all 1.20.1 menu IDs open";

        EXPECT_FALSE(v763::MenuLayout(24)) << "unregistered menu";
        EXPECT_EQ(DescribeWindow("minecraft:loom", 4, true)->kind, WindowKind::Chest)
            << "unknown 1.12.2 menu still opens as a chest";

        Inventory inventory;
        inventory.hasOffhand = true;
        v763::RecipeBook book;
        v763::Tags tags;
        inventory.acceptsInput = [&](int slot, const Slot& stack) {
            return v763::AcceptsMenuItem(inventory.kind, slot, stack, book);
        };

        const auto open = [&](int id, WindowKind kind, int count) {
            const auto layout = v763::MenuLayout(id);
            const auto* station = WorkstationFor(layout->type);
            ASSERT_TRUE(station) << "menu registry and slot count";
            EXPECT_EQ(station->kind, kind);
            EXPECT_EQ(station->slots, count);
            EXPECT_EQ(layout->slots, count);
            inventory.ResetPlayer();
            inventory.Open(7, {kind, count});
        };

        const auto paper = MenuStack("minecraft:paper", 8);
        const auto sword = MenuStack("minecraft:diamond_sword");
        open(14, WindowKind::Grindstone, 3);
        EXPECT_TRUE(inventory.Valid(0, sword)) << "grindstone inputs";
        EXPECT_FALSE(inventory.Valid(1, paper));
        inventory.player[9] = sword;
        inventory.Click(3, 0, 1, false);
        EXPECT_EQ(inventory.container[0], sword) << "grindstone quick move";
        EXPECT_TRUE(Empty(inventory.player[9]));
        inventory.container[1] = sword;
        inventory.container[2] = sword;
        inventory.Click(2, 0, 1, false);
        EXPECT_EQ(inventory.player[44], sword)
            << "grindstone result starts at end of hotbar and consumes both tools";
        EXPECT_TRUE(Empty(inventory.container[0]));
        EXPECT_TRUE(Empty(inventory.container[1]));

        const auto box = *v763::MenuLayout(19);
        inventory.ResetPlayer();
        inventory.Open(7, *DescribeWindow(box.type, box.slots, true));
        EXPECT_EQ(inventory.kind, WindowKind::ShulkerBox);
        EXPECT_EQ(inventory.container.size(), 27);
        EXPECT_TRUE(inventory.Valid(0, sword)) << "a shulker box holds anything but a shulker box";
        EXPECT_FALSE(inventory.Valid(0, MenuStack("minecraft:red_shulker_box")));
        EXPECT_FALSE(inventory.Valid(0, MenuStack("minecraft:shulker_box")));

        open(16, WindowKind::Lectern, 1);
        Nbt data = Nbt::MakeCompound();
        Nbt pages = Nbt::MakeList(Nbt::String);
        pages.list.push_back(Nbt::MakeString(TextComponentJson("First")));
        pages.list.push_back(Nbt::MakeString(TextComponentJson("Last")));
        data.Set("pages", std::move(pages));
        EXPECT_EQ(inventory.Size(), 1) << "lectern has no player slots";
        EXPECT_EQ(inventory.PlayerWire(9), -1);
        EXPECT_FALSE(inventory.At(1));
        EXPECT_TRUE(inventory.SetAll(7, {EncodeSlot(387, 1, 0, &data)}));
        auto controls = v763::ReadMenuControls(inventory, book, tags, false);
        EXPECT_EQ(controls.page, "First") << "lectern component text";
        EXPECT_EQ(controls.pages, 2);
        Writer packet;
        EXPECT_FALSE(v763::WriteMenuButton(packet, inventory, controls, 1, {}))
            << "lectern bounds and permissions";
        EXPECT_FALSE(v763::WriteMenuButton(packet, inventory, controls, 3, {}));
        EXPECT_TRUE(packet.bytes.empty());
        EXPECT_TRUE(v763::WriteMenuButton(packet, inventory, controls, 2, {})) << "lectern next page bytes";
        EXPECT_EQ(packet.bytes, (Bytes{7, 2}));
        inventory.property[0] = 1;
        controls = v763::ReadMenuControls(inventory, book, tags, true);
        EXPECT_EQ(controls.page, "Last") << "lectern last page and book removal";
        EXPECT_TRUE(v763::WriteMenuButton(packet, inventory, controls, 3, {}));
        EXPECT_FALSE(v763::WriteMenuButton(packet, inventory, controls, 2, {}));

        open(17, WindowKind::Loom, 4);
        const auto banner = MenuStack("minecraft:blue_banner", 2);
        const auto dye = MenuStack("minecraft:red_dye");
        const auto pattern = MenuStack("minecraft:flower_banner_pattern");
        EXPECT_TRUE(inventory.Valid(0, banner)) << "loom filter and result";
        EXPECT_TRUE(inventory.Valid(1, dye));
        EXPECT_TRUE(inventory.Valid(2, pattern));
        EXPECT_FALSE(inventory.Valid(1, banner));
        EXPECT_FALSE(inventory.Valid(3, banner));
        inventory.container = {banner, dye, {}, {}};
        auto& patterns = tags["minecraft:banner_pattern"];
        patterns["minecraft:no_item_required"] = {2, 1};
        controls = v763::ReadMenuControls(inventory, book, tags, true);
        ASSERT_EQ(controls.choices.size(), 2) << "preserve server tag order";
        EXPECT_EQ(controls.choices[0].id, v763::BannerPatternName(2));
        patterns["minecraft:pattern_item/flower"] = {38};
        inventory.container[2] = pattern;
        controls = v763::ReadMenuControls(inventory, book, tags, true);
        ASSERT_EQ(controls.choices.size(), 1) << "pattern item selects its own tag";
        EXPECT_EQ(controls.choices[0].id, "minecraft:flower");
        inventory.container[3] = WithCount(banner, 1);
        inventory.Click(3, 0, 0, false);
        EXPECT_EQ(inventory.container[0].count, 1) << "reusable loom pattern";
        EXPECT_TRUE(Empty(inventory.container[1]));
        EXPECT_EQ(inventory.container[2], pattern);

        open(20, WindowKind::Smithing, 4);
        const auto upgrade = MenuStack("minecraft:netherite_upgrade_smithing_template");
        const auto ingot = MenuStack("minecraft:netherite_ingot");
        v763::Recipe smithing;
        smithing.type = "minecraft:smithing_transform";
        smithing.ingredients = {{upgrade}, {sword}, {ingot}};
        book.recipes.push_back(smithing);
        EXPECT_TRUE(inventory.Valid(0, upgrade)) << "smithing order from recipe";
        EXPECT_FALSE(inventory.Valid(0, sword));
        EXPECT_TRUE(inventory.Valid(1, sword));
        EXPECT_TRUE(inventory.Valid(2, ingot));
        EXPECT_FALSE(inventory.Valid(3, ingot));
        inventory.player[36] = ingot;
        inventory.Click(inventory.PlayerWire(36), 0, 1, false);
        EXPECT_EQ(inventory.container[2], ingot) << "smithing addition quick move";
        EXPECT_TRUE(Empty(inventory.player[36]));

        open(22, WindowKind::Cartography, 3);
        const auto map = MenuStack("minecraft:filled_map");
        EXPECT_TRUE(inventory.Valid(0, map)) << "cartography inputs";
        EXPECT_TRUE(inventory.Valid(1, paper));
        EXPECT_TRUE(inventory.Valid(1, MenuStack("minecraft:glass_pane")));
        EXPECT_FALSE(inventory.Valid(1, map));
        inventory.container = {map, MenuStack("minecraft:map"), WithCount(map, 2)};
        inventory.Click(2, 1, 0, false);
        EXPECT_EQ(inventory.cursor.count, 2) << "cartography right click retrieves both copies";
        EXPECT_TRUE(Empty(inventory.container[0]));
        EXPECT_TRUE(Empty(inventory.container[1]));

        open(23, WindowKind::Stonecutter, 2);
        const auto stone = MenuStack("minecraft:stone", 3);
        v763::Recipe cutting;
        cutting.type = "minecraft:stonecutting";
        cutting.id = "server:stairs";
        cutting.ingredients = {{stone}};
        cutting.result = MenuStack("minecraft:stone_stairs");
        book.recipes.push_back(cutting);
        cutting.id = "server:slabs";
        cutting.result = MenuStack("minecraft:stone_slab", 2);
        book.recipes.push_back(cutting);
        inventory.player[9] = stone;
        inventory.Click(2, 0, 1, false);
        EXPECT_EQ(inventory.container[0], stone) << "stonecutter quick move";
        EXPECT_EQ(inventory.property[0], -1);
        controls = v763::ReadMenuControls(inventory, book, tags, true);
        ASSERT_EQ(controls.choices.size(), 2) << "stonecutter sorts matching outputs";
        EXPECT_EQ(controls.choices.front().id, "server:slabs");
        packet = {};
        EXPECT_FALSE(v763::WriteMenuButton(packet, inventory, controls, 0, "server:stairs"))
            << "stonecutter choice and stale screen rejection";
        EXPECT_FALSE(v763::WriteMenuButton(packet, inventory, controls, 2, "server:stairs"));
        EXPECT_TRUE(v763::WriteMenuButton(packet, inventory, controls, 1, "server:stairs"));
        EXPECT_EQ(packet.bytes, (Bytes{7, 1}));

        v763::SelectMenuChoice(inventory, book, 0, "server:slabs");
        EXPECT_EQ(inventory.container[1], cutting.result) << "stonecutter client result";
        auto previous = inventory;
        inventory.Click(1, 0, 1, false);
        inventory.RefreshWorkstation(previous);
        EXPECT_TRUE(Empty(inventory.container[0])) << "stonecutter shift click repeats until input exhausted";
        EXPECT_TRUE(Empty(inventory.container[1]));
        EXPECT_EQ(inventory.property[0], -1);
        EXPECT_EQ(inventory.player[44], WithCount(cutting.result, 6));

        inventory = previous;
        inventory.Click(0, 0, 0, false);
        inventory.RefreshWorkstation(previous);
        EXPECT_EQ(inventory.cursor, stone) << "removing stone clears previous choice and result";
        EXPECT_TRUE(Empty(inventory.container[1]));
        EXPECT_EQ(inventory.property[0], -1);
    }

    TEST(Java1201, Inventory) {
        Inventory inventory;
        EXPECT_EQ(inventory.Size(), 45) << "legacy player inventory";
        EXPECT_FALSE(inventory.At(45));

        inventory.hasOffhand = true;
        std::vector<Slot> slots(46);
        slots[45] = MakeStack(1, 3, 0);
        slots[36] = MakeStack(4, 2, 0);
        EXPECT_TRUE(inventory.SetAll(0, std::move(slots))) << "modern player inventory";
        EXPECT_EQ(inventory.Size(), 46) << "offhand wire slot";
        EXPECT_EQ(inventory.At(45)->count, 3);

        EXPECT_TRUE(inventory.SwapOffhand(36)) << "offhand hotbar swap";
        EXPECT_EQ(inventory.At(45)->id, 4) << "swapped stacks";
        EXPECT_EQ(inventory.At(36)->id, 1);

        inventory.Open(2, {WindowKind::Chest, 27});
        EXPECT_EQ(inventory.Size(), 63) << "chest excludes offhand";
        EXPECT_EQ(inventory.PlayerWire(45), -1);
        EXPECT_TRUE(inventory.Set(-2, 40, MakeStack(2, 1, 0))) << "direct offhand update";
        EXPECT_TRUE(inventory.SwapOffhand(0)) << "offhand container swap";
        EXPECT_EQ(inventory.At(0)->id, 2);

        inventory.ResetPlayer();
        EXPECT_EQ(inventory.Size(), 46) << "respawn retains layout";
        EXPECT_TRUE(Empty(*inventory.At(45)));

        EXPECT_EQ(v763::MenuLayout(5)->slots, 54) << "double chest";
        EXPECT_EQ(v763::MenuLayout(9)->type, "minecraft:furnace") << "blast furnace";
        EXPECT_EQ(v763::MenuLayout(10)->slots, 5) << "brewing stand with fuel";
        EXPECT_EQ(v763::MenuLayout(10)->type, "minecraft:brewing_stand");
        EXPECT_EQ(v763::MenuLayout(15)->slots, 5);
        EXPECT_FALSE(v763::MenuLayout(999)) << "unknown menu";
        EXPECT_EQ(v763::SoundName(1), "minecraft:entity.allay.ambient_without_item") << "sound registry";
    }

}

TEST(Java1201, Targets) {
    std::string host;
    uint16_t port = 0;
    const auto address = Target("java://localhost", TargetProtocol::Java1201);

    EXPECT_EQ(ProtocolForTarget(address), TargetProtocol::Java1201) << "modern target";
    EXPECT_TRUE(ParseTarget(address, host, port));
    EXPECT_EQ(host, "localhost") << "default port";
    EXPECT_EQ(port, 25565);
}

TEST(Java1201, PackedPositionsAndNames) {
    const auto address = Target("java://localhost", TargetProtocol::Java1201);
    EXPECT_EQ(Target(address, TargetProtocol::Java189), "java://localhost") << "legacy target";
    EXPECT_EQ(v763::Position(-1, -64, 1), 0xffffffc000001fc0ull) << "packed position";
    EXPECT_EQ(v763::BlockName(1), "minecraft:stone") << "registry lookup";
}

TEST(Java1201, ItemsRoundTrip) {
    const Bytes item{1, 1, 3, 10, 0, 0, 0};
    Reader in{item};
    Slot slot;
    Writer out;
    EXPECT_TRUE(v763::ReadItem(in, slot)) << "item round trip";
    EXPECT_TRUE(v763::WriteItem(out, slot));
    EXPECT_EQ(out.bytes, item);
}
