import io.netty.buffer.Unpooled;
import java.io.File;
import java.io.PrintWriter;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Random;
import net.minecraft.block.Block;
import net.minecraft.client.entity.EntityPlayerSP;
import net.minecraft.network.PacketBuffer;
import org.lwjgl.input.Keyboard;
import org.lwjgl.input.Mouse;

/**
 * Generates randomized play sessions and records what the 1.8.9 client does with them.
 *
 * Output, one record per line:
 *   S hex            packet from the server (id and body, protocol 47)
 *   L dx dy          mouse counts at the default sensitivity
 *   K mask           movement keys and buttons held from now on
 *   H slot           number key press for a hotbar slot
 *   I open           inventory key press that opens (1) or closes (0) the player's inventory
 *   T                one client tick, followed by the expected results
 *   C hex            packet sent by the client since the previous T, in order
 *   P x y z vx vy vz flags   raw double bits; flags: 1 ground, 2 sprint, 4 sneak, 8 flying
 */
final class Trace {
    static final int FORWARD = 1, BACK = 2, LEFT = 4, RIGHT = 8, JUMP = 16, SNEAK = 32, SPRINT = 64,
                     ATTACK = 128, USE = 256;
    static final int[] KEYS = {17, 31, 30, 32, 57, 42, 29};
    static final int EID = 77;

    final PrintWriter out;
    final Random random;
    final Client client;
    final String profile;
    int held = 0;
    int flushed = 0;
    float yaw = 0, pitch = 0;

    Trace(PrintWriter out, String profile, long seed) throws Exception {
        this.out = out;
        this.profile = profile;
        this.random = new Random(seed * 7919 + profile.hashCode());
        this.client = new Client();
    }

    static PacketBuffer packet(int id) {
        PacketBuffer p = new PacketBuffer(Unpooled.buffer());
        p.writeVarIntToBuffer(id);
        return p;
    }

    static String hex(byte[] bytes) {
        StringBuilder s = new StringBuilder(bytes.length * 2);
        for (byte b : bytes) {
            s.append(Character.forDigit((b >> 4) & 15, 16)).append(Character.forDigit(b & 15, 16));
        }
        return s.toString();
    }

    void server(PacketBuffer p) throws Exception {
        byte[] raw = new byte[p.readableBytes()];
        p.readBytes(raw);
        out.println("S " + hex(raw));
        client.receive(raw);
    }

    static String bits(double v) {
        return Long.toHexString(Double.doubleToRawLongBits(v));
    }

    void tick() throws Exception {
        out.println("T");
        client.tick();
        for (; flushed < Client.sent.size(); ++flushed)
            out.println("C " + hex(Client.sent.get(flushed)));
        EntityPlayerSP p = client.player();
        int flags = (p.onGround ? 1 : 0) | (p.isSprinting() ? 2 : 0) | (p.isSneaking() ? 4 : 0)
            | (p.capabilities.isFlying ? 8 : 0);
        out.println("P " + bits(p.posX) + " " + bits(p.getEntityBoundingBox().minY) + " " + bits(p.posZ) + " "
                    + bits(p.motionX) + " " + bits(p.motionY) + " " + bits(p.motionZ) + " " + flags);
    }

    void keys(int mask) {
        if (mask == held)
            return;
        for (int i = 0; i < KEYS.length; ++i)
            if (((mask ^ held) >> i & 1) != 0)
                Keyboard.push(KEYS[i], (mask >> i & 1) != 0);
        if (((mask ^ held) & ATTACK) != 0)
            Mouse.push(0, (mask & ATTACK) != 0);
        if (((mask ^ held) & USE) != 0)
            Mouse.push(1, (mask & USE) != 0);
        held = mask;
        out.println("K " + mask);
    }

    void look(int dx, int dy) {
        out.println("L " + dx + " " + dy);
        client.look(dx, dy);
    }

    void hotbar(int slot) {
        Keyboard.push(2 + slot, true);
        Keyboard.push(2 + slot, false);
        out.println("H " + slot);
    }

    boolean inventoryOpen = false;

    void toggleInventory() {
        keys(0);
        Keyboard.push(18, true);
        Keyboard.push(18, false);
        inventoryOpen = !inventoryOpen;
        out.println("I " + (inventoryOpen ? 1 : 0));
    }

    static final int TARGETS = 4;
    final int[][] targets = new int[TARGETS][3];

    /** Two players, a zombie and a boat that keep moving near the local player. */
    void spawnTargets() throws Exception {
        for (int i = 0; i < TARGETS; ++i) {
            targets[i] = new int[] {(8 + random.nextInt(5) - 2) * 32 + 16, 64 * 32, (8 + random.nextInt(5) - 2) * 32 + 16};
            if (i < 2) {
                PacketBuffer list = packet(0x38);
                list.writeVarIntToBuffer(0);
                list.writeVarIntToBuffer(1);
                list.writeUuid(new java.util.UUID(9, 100 + i));
                list.writeString("Target" + i);
                list.writeVarIntToBuffer(0);
                list.writeVarIntToBuffer(0);
                list.writeVarIntToBuffer(1);
                list.writeBoolean(false);
                server(list);
                PacketBuffer p = packet(0x0c);
                p.writeVarIntToBuffer(100 + i);
                p.writeUuid(new java.util.UUID(9, 100 + i));
                for (int v : targets[i])
                    p.writeInt(v);
                p.writeByte(0);
                p.writeByte(0);
                p.writeShort(0);
                p.writeByte(0x66); // health, float
                p.writeFloat(20);
                p.writeByte(0x7f);
                server(p);
            } else if (i == 2) {
                PacketBuffer p = packet(0x0f);
                p.writeVarIntToBuffer(100 + i);
                p.writeByte(54);
                for (int v : targets[i])
                    p.writeInt(v);
                for (int a = 0; a < 3; ++a)
                    p.writeByte(0);
                for (int a = 0; a < 3; ++a)
                    p.writeShort(0);
                p.writeByte(0x66);
                p.writeFloat(20);
                p.writeByte(0x7f);
                server(p);
            } else {
                PacketBuffer p = packet(0x0e);
                p.writeVarIntToBuffer(100 + i);
                p.writeByte(1);
                for (int v : targets[i])
                    p.writeInt(v);
                p.writeByte(0);
                p.writeByte(0);
                p.writeInt(0);
                server(p);
            }
        }
    }

    void moveTargets() throws Exception {
        for (int i = 0; i < TARGETS; ++i) {
            if (i == 3 && random.nextInt(20) != 0)
                continue;
            EntityPlayerSP me = client.player();
            int[] at = targets[i];
            boolean far = Math.abs(at[0] / 32.0 - me.posX) > 4 || Math.abs(at[2] / 32.0 - me.posZ) > 4;
            if (far || random.nextInt(30) == 0) {
                at[0] = (int) ((me.posX + random.nextGaussian() * 2) * 32);
                at[2] = (int) ((me.posZ + random.nextGaussian() * 2) * 32);
                at[1] = (int) (me.posY * 32);
                PacketBuffer p = packet(0x18);
                p.writeVarIntToBuffer(100 + i);
                for (int v : at)
                    p.writeInt(v);
                p.writeByte(random.nextInt(256));
                p.writeByte(0);
                p.writeBoolean(true);
                server(p);
            } else if (random.nextInt(3) != 0) {
                int dx = random.nextInt(13) - 6, dz = random.nextInt(13) - 6;
                at[0] += dx;
                at[2] += dz;
                PacketBuffer p = packet(0x15);
                p.writeVarIntToBuffer(100 + i);
                p.writeByte(dx);
                p.writeByte(0);
                p.writeByte(dz);
                p.writeBoolean(true);
                server(p);
            }
        }
    }

    /** Turns towards a target or a nearby block with imperfect mouse counts. */
    void aim(double x, double y, double z, double error) {
        EntityPlayerSP me = client.player();
        double dx = x - me.posX, dy = y - me.posY - me.getEyeHeight(), dz = z - me.posZ;
        double wantYaw = Math.toDegrees(Math.atan2(dz, dx)) - 90;
        double wantPitch = -Math.toDegrees(Math.atan2(dy, Math.sqrt(dx * dx + dz * dz)));
        double turn = net.minecraft.util.MathHelper.wrapAngleTo180_double(wantYaw - me.rotationYaw);
        double part = 0.3 + random.nextDouble() * 0.7;
        look((int) Math.round((turn * part + random.nextGaussian() * error) / 0.15),
             (int) Math.round((me.rotationPitch - wantPitch) * part / 0.15 + random.nextGaussian() * error));
    }

    void inventory(int[] items) throws Exception {
        for (int i = 0; i < 9; ++i)
            slot(0, 36 + i, items[i], Math.max(1, new net.minecraft.item.ItemStack(net.minecraft.item.Item.getItemById(Math.max(1, items[i]))).getMaxStackSize() / 2), 0);
        slot(0, 9, 262, 20, 0);
    }

    void join(int mode) throws Exception {
        PacketBuffer p = packet(0x01);
        p.writeInt(EID);
        p.writeByte(mode);
        p.writeByte(0);
        p.writeByte(2);
        p.writeByte(20);
        p.writeString("default");
        p.writeBoolean(false);
        server(p);
    }

    static final int RADIUS = 2;
    int dimension = 0;
    int spawnDelay = 0;
    int[][][] blocks = new int[RADIUS * 32 + 16][16][RADIUS * 32 + 16]; // y 60..75

    int get(int x, int y, int z) {
        return blocks[x + RADIUS * 16][y - 60][z + RADIUS * 16];
    }

    void put(int x, int y, int z, int state) {
        blocks[x + RADIUS * 16][y - 60][z + RADIUS * 16] = state;
    }

    void column(int cx, int cz) throws Exception {
        PacketBuffer p = packet(0x21);
        p.writeInt(cx);
        p.writeInt(cz);
        p.writeBoolean(true);
        p.writeShort((1 << 3) | (1 << 4));
        // The Nether has no sky light arrays.
        byte[] data = new byte[2 * (8192 + 2048 + (dimension == 0 ? 2048 : 0)) + 256];
        for (int s = 0; s < 2; ++s)
            for (int i = 0; i < 4096; ++i) {
                int y = (s + 3) * 16 + (i >> 8);
                int state = y == 48 ? 7 << 4 : 0;
                if (y >= 60 && y < 76)
                    state = get(cx * 16 + (i & 15), y, cz * 16 + (i >> 4 & 15));
                else if (y > 48 && y < 60)
                    state = 1 << 4;
                data[s * 8192 + i * 2] = (byte) state;
                data[s * 8192 + i * 2 + 1] = (byte) (state >> 8);
            }
        Arrays.fill(data, 2 * 8192, data.length - 256, (byte) 0xff);
        Arrays.fill(data, data.length - 256, data.length, (byte) 1);
        p.writeByteArray(data);
        server(p);
    }

    void unload(int cx, int cz) throws Exception {
        PacketBuffer p = packet(0x21);
        p.writeInt(cx);
        p.writeInt(cz);
        p.writeBoolean(true);
        p.writeShort(0);
        p.writeByteArray(new byte[0]);
        server(p);
    }

    void block(int x, int y, int z, int state) throws Exception {
        PacketBuffer p = packet(0x23);
        p.writeLong(((long) x & 0x3ffffffL) << 38 | ((long) y & 0xfffL) << 26 | ((long) z & 0x3ffffffL));
        p.writeVarIntToBuffer(state);
        server(p);
    }

    void teleport(double x, double y, double z, float yaw, float pitch, int flags) throws Exception {
        PacketBuffer p = packet(0x08);
        p.writeDouble(x);
        p.writeDouble(y);
        p.writeDouble(z);
        p.writeFloat(yaw);
        p.writeFloat(pitch);
        p.writeByte(flags);
        server(p);
    }

    void velocity(int x, int y, int z) throws Exception {
        PacketBuffer p = packet(0x12);
        p.writeVarIntToBuffer(EID);
        p.writeShort(x);
        p.writeShort(y);
        p.writeShort(z);
        server(p);
    }

    void explosion(float x, float y, float z) throws Exception {
        PacketBuffer p = packet(0x27);
        EntityPlayerSP me = client.player();
        p.writeFloat((float) me.posX);
        p.writeFloat((float) me.posY);
        p.writeFloat((float) me.posZ);
        p.writeFloat(3);
        p.writeInt(0);
        p.writeFloat(x);
        p.writeFloat(y);
        p.writeFloat(z);
        server(p);
    }

    void effect(int id, int amplifier, int duration) throws Exception {
        PacketBuffer p = packet(0x1d);
        p.writeVarIntToBuffer(EID);
        p.writeByte(id);
        p.writeByte(amplifier);
        p.writeVarIntToBuffer(duration);
        p.writeBoolean(true);
        server(p);
    }

    void clearEffect(int id) throws Exception {
        PacketBuffer p = packet(0x1e);
        p.writeVarIntToBuffer(EID);
        p.writeByte(id);
        server(p);
    }

    static final long SPRINT_HIGH = 0x662A6B8DDA3E4C1CL, SPRINT_LOW = 0x881396EA6097278DL;

    /** S20 movement speed, optionally carrying the server's copy of the sprint modifier. */
    void speed(double base, double[] multiplied, boolean sprint) throws Exception {
        PacketBuffer p = packet(0x20);
        p.writeVarIntToBuffer(EID);
        p.writeInt(1);
        p.writeString("generic.movementSpeed");
        p.writeDouble(base);
        p.writeVarIntToBuffer(multiplied.length + (sprint ? 1 : 0));
        for (int i = 0; i < multiplied.length; ++i) {
            p.writeLong(0x9107DE5E7CE8L + i);
            p.writeLong(0x8001 + i);
            p.writeDouble(multiplied[i]);
            p.writeByte(2);
        }
        if (sprint) {
            p.writeLong(SPRINT_HIGH);
            p.writeLong(SPRINT_LOW);
            p.writeDouble(0.30000001192092896);
            p.writeByte(2);
        }
        server(p);
    }

    void abilities(boolean invulnerable, boolean flying, boolean mayFly, boolean creative, float fly,
                   float walk) throws Exception {
        PacketBuffer p = packet(0x39);
        p.writeByte((invulnerable ? 1 : 0) | (flying ? 2 : 0) | (mayFly ? 4 : 0) | (creative ? 8 : 0));
        p.writeFloat(fly);
        p.writeFloat(walk);
        server(p);
    }

    void health(float health, int food) throws Exception {
        PacketBuffer p = packet(0x06);
        p.writeFloat(health);
        p.writeVarIntToBuffer(food);
        p.writeFloat(0);
        server(p);
    }

    void transaction(int window, int action) throws Exception {
        PacketBuffer p = packet(0x32);
        p.writeByte(window);
        p.writeShort(action);
        p.writeBoolean(false);
        server(p);
    }

    void slot(int window, int slot, int item, int count, int damage) throws Exception {
        PacketBuffer p = packet(0x2f);
        p.writeByte(window);
        p.writeShort(slot);
        if (item <= 0) {
            p.writeShort(-1);
        } else {
            p.writeShort(item);
            p.writeByte(count);
            p.writeShort(damage);
            p.writeByte(0);
        }
        server(p);
    }

    void heldSlot(int slot) throws Exception {
        PacketBuffer p = packet(0x09);
        p.writeByte(slot);
        server(p);
    }

    void status(int value) throws Exception {
        PacketBuffer p = packet(0x1a);
        p.writeInt(EID);
        p.writeByte(value);
        server(p);
    }

    void metadataFlags(int flags) throws Exception {
        PacketBuffer p = packet(0x1c);
        p.writeVarIntToBuffer(EID);
        p.writeByte(0);
        p.writeByte(flags);
        p.writeByte(0x7f);
        server(p);
    }

    void respawn(int dimension, int mode) throws Exception {
        PacketBuffer p = packet(0x07);
        p.writeInt(dimension);
        p.writeByte(2);
        p.writeByte(mode);
        p.writeString("default");
        server(p);
    }

    static List<Integer> states(int... ids) {
        List<Integer> all = new ArrayList<Integer>();
        for (int id : ids)
            for (int meta = 0; meta < 16; ++meta)
                valid(all, id, meta);
        return all;
    }

    static void valid(List<Integer> all, int id, int meta) {
        Block b = Block.getBlockById(id);
        if (id == 0 || b == null || Block.getIdFromBlock(b) != id)
            return;
        try {
            if (b.getMetaFromState(b.getStateFromMeta(meta)) == meta && Block.BLOCK_STATE_IDS.getByValue(id << 4 | meta) != null)
                all.add(id << 4 | meta);
        } catch (RuntimeException e) {
            // Metadata the block does not define.
        }
    }

    static List<Integer> everyState() {
        List<Integer> all = new ArrayList<Integer>();
        for (int id = 1; id < 198; ++id) {
            // Moving pistons and nether portals depend on tile entities or open a screen.
            if (id == 36 || id == 90 || id == 119)
                continue;
            for (int meta = 0; meta < 16; ++meta)
                valid(all, id, meta);
        }
        return all;
    }

    int pick(List<Integer> from) {
        return from.get(random.nextInt(from.size()));
    }

    void terrain(List<Integer> palette, double density, List<Integer> floor) {
        int size = blocks.length;
        for (int x = 0; x < size; ++x)
            for (int z = 0; z < size; ++z) {
                for (int y = 0; y < 16; ++y)
                    blocks[x][y][z] = y < 3 ? 1 << 4 : 0;
                blocks[x][3][z] = pick(floor);
                for (int y = 4; y < 7; ++y)
                    if (random.nextDouble() < density / (y - 3))
                        blocks[x][y][z] = pick(palette);
            }
    }

    static final List<Integer> STONE = Arrays.asList(16);
    boolean keepInside = true;

    /** Key presses with human-like persistence; weights are per profile. */
    int wander(double forward, double jump, double sneak, double sprint) {
        int mask = held & (ATTACK | USE);
        mask |= hold(FORWARD, forward, 25);
        mask |= hold(BACK, 0.1, 10);
        mask |= hold(LEFT, 0.25, 12);
        mask |= hold(RIGHT, 0.25, 12);
        mask |= hold(JUMP, jump, 8);
        mask |= hold(SNEAK, sneak, 15);
        mask |= hold(SPRINT, sprint, 20);
        return mask;
    }

    int hold(int key, double probability, int persistence) {
        if (random.nextInt(persistence) != 0)
            return held & key;
        return random.nextDouble() < probability ? key : 0;
    }

    void mouse() {
        if (random.nextInt(3) == 0)
            look((int) (random.nextGaussian() * (random.nextInt(12) == 0 ? 400 : 40)),
                 (int) (random.nextGaussian() * 25));
    }

    void run(int ticks) throws Exception {
        List<Integer> floor = STONE, palette = STONE;
        double density = 0;
        double forward = 0.85, jump = 0.3, sneak = 0.1, sprint = 0.6;
        int mode = 0;
        if (profile.equals("ground")) {
            floor = states(1, 79, 88, 165, 174, 1, 1, 1);
        } else if (profile.equals("shapes")) {
            palette = everyState();
            density = 0.22;
        } else if (profile.equals("steps")) {
            palette = states(44, 53, 67, 78, 171, 85, 107, 139, 182, 126, 60, 88, 165, 30, 65, 106);
            floor = states(1, 44, 43, 53, 78, 88);
            density = 0.35;
        } else if (profile.equals("liquids")) {
            palette = states(8, 9, 9, 10, 11, 1, 44, 65, 111, 79, 88);
            floor = states(9, 1, 11, 88, 8);
            density = 0.5;
            jump = 0.5;
        } else if (profile.equals("ladders")) {
            palette = states(65, 106, 1, 30, 65);
            density = 0.6;
            jump = 0.4;
            sneak = 0.35;
        } else if (profile.equals("edges")) {
            floor = states(1, 0x1000, 85, 139, 44);
            floor.add(0);
            floor.add(0);
            floor.add(0);
            sneak = 0.7;
        } else if (profile.equals("effects") || profile.equals("server") || profile.equals("flight")
                   || profile.equals("hunger") || profile.equals("respawn") || profile.equals("chunks")
                   || profile.equals("items")) {
            palette = states(1, 44, 53, 9, 88, 165, 30, 65);
            density = 0.12;
        }
        if (profile.equals("flight") || profile.equals("creative"))
            mode = 1;
        boolean acts = profile.equals("inventory") || profile.equals("combat") || profile.equals("mining") || profile.equals("building")
            || profile.equals("creative") || profile.equals("items");
        if (profile.equals("mining") || profile.equals("inventory")) {
            palette = states(1, 2, 3, 5, 12, 13, 17, 18, 20, 31, 35, 45, 50, 54, 58, 80, 82, 89, 98, 103);
            density = 0.4;
        } else if (profile.equals("building") || profile.equals("creative")) {
            palette = states(1, 5, 44, 53, 31, 78, 96, 107, 54, 58, 64, 69, 77);
            density = 0.15;
        }
        terrain(palette, density, floor);
        join(mode);
        if (mode == 1)
            abilities(true, false, true, true, 0.05f, 0.1f);
        else
            abilities(false, false, false, false, 0.05f, 0.1f);
        health(20, 20);
        for (int cx = -RADIUS; cx <= RADIUS; ++cx)
            for (int cz = -RADIUS; cz <= RADIUS; ++cz)
                column(cx, cz);
        teleport(8.5, 68, 8.5, random.nextFloat() * 720 - 360, 10, 0);
        if (profile.equals("items")) {
            inventory(new int[] {267, 364, 261, 332, 276, 373, 346, 368, 0});
        } else if (profile.equals("combat")) {
            inventory(new int[] {276, 267, 346, 261, 0, 35, 364, 280, 322});
            spawnTargets();
        } else if (profile.equals("mining")) {
            inventory(new int[] {278, 277, 279, 359, 267, 0, 257, 270, 1});
        } else if (profile.equals("inventory")) {
            inventory(new int[] {278, 267, 364, 261, 1, 0, 257, 276, 3});
        } else if (acts) {
            inventory(new int[] {1, 5, 44, 53, 50, 65, 35, 20, 54});
        }
        for (int t = 0; t < ticks; ++t) {
            events(t);
            int mask = wander(forward, jump, sneak, sprint);
            if (inventoryOpen || spawnDelay > 0) {
                mask = 0;
            } else if (acts) {
                act();
                mask &= ~(ATTACK | USE);
                if (profile.equals("mining"))
                    mask |= hold(ATTACK, 0.8, 20) | hold(USE, 0.1, 6);
                else if (profile.equals("combat"))
                    mask |= hold(ATTACK, 0.5, 2) | hold(USE, 0.3, 4);
                else if (profile.equals("inventory"))
                    mask |= hold(ATTACK, 0.6, 15) | hold(USE, 0.4, 15);
                else if (profile.equals("items"))
                    mask |= hold(ATTACK, 0.15, 6) | hold(USE, 0.6, 12);
                else
                    mask |= hold(ATTACK, 0.2, 8) | hold(USE, 0.6, 5);
            } else {
                mouse();
            }
            if (profile.equals("inventory") && random.nextInt(inventoryOpen ? 6 : 30) == 0)
                toggleInventory();
            else
                keys(mask);
            EntityPlayerSP p = client.player();
            double limit = profile.equals("chunks") ? 60 : RADIUS * 16 - 3;
            if (spawnDelay == 0 && (Math.abs(p.posX - 8) > limit || Math.abs(p.posZ - 8) > limit || p.posY < 40 || p.posY > 90))
                teleport(8.5 + random.nextInt(9) - 4, 68, 8.5 + random.nextInt(9) - 4, 0, 0, 0);
            tick();
        }
    }

    void act() {
        EntityPlayerSP me = client.player();
        if (random.nextInt(profile.equals("mining") ? 60 : 25) == 0)
            hotbar(random.nextInt(9));
        if (profile.equals("combat") && random.nextInt(4) != 0) {
            int[] at = targets[random.nextInt(8) == 0 ? random.nextInt(TARGETS) : (int) (me.ticksExisted / 60 % TARGETS)];
            aim(at[0] / 32.0, at[1] / 32.0 + 1, at[2] / 32.0, 3);
        } else if (!profile.equals("items") && random.nextInt(profile.equals("mining") ? 12 : 4) == 0) {
            aim(Math.floor(me.posX) + random.nextInt(5) - 1.5, 63.5 + random.nextInt(3),
                Math.floor(me.posZ) + random.nextInt(5) - 1.5, 1);
        } else {
            mouse();
        }
    }

    void events(int t) throws Exception {
        if (profile.equals("combat"))
            moveTargets();
        if ((profile.equals("items") || profile.equals("combat")) && random.nextInt(40) == 0)
            status(9);
        if (profile.equals("items") && random.nextInt(50) == 0) {
            // The server refreshes a slot, which may be the one in use.
            int slot = random.nextInt(9);
            net.minecraft.item.ItemStack stack = client.player().inventory.mainInventory[slot];
            if (stack != null)
                slot(0, 36 + slot, net.minecraft.item.Item.getIdFromItem(stack.getItem()), stack.stackSize, stack.getItemDamage());
        }
        if (profile.equals("items") && random.nextInt(80) == 0)
            health(20, random.nextInt(21));
        if ((profile.equals("items") || profile.equals("combat")) && random.nextInt(120) == 0)
            heldSlot(random.nextInt(9));
        if (profile.equals("combat") && random.nextInt(25) == 0)
            velocity(random.nextInt(6000) - 3000, 2880, random.nextInt(6000) - 3000);
        if (random.nextInt(20) == 0)
            transaction(0, -random.nextInt(30000));
        if (profile.equals("server") || profile.equals("respawn")) {
            switch (random.nextInt(24)) {
            case 0:
                velocity(random.nextInt(16000) - 8000, random.nextInt(6000), random.nextInt(16000) - 8000);
                transaction(0, -t);
                break;
            case 1:
                explosion(random.nextFloat() - 0.5f, random.nextFloat(), random.nextFloat() - 0.5f);
                break;
            case 2: {
                int flags = random.nextInt(32);
                EntityPlayerSP p = client.player();
                teleport((flags & 1) != 0 ? random.nextGaussian() : p.posX,
                         (flags & 2) != 0 ? random.nextDouble() : p.posY + random.nextInt(2),
                         (flags & 4) != 0 ? random.nextGaussian() : p.posZ,
                         (flags & 8) != 0 ? random.nextFloat() * 20 - 10 : random.nextFloat() * 1000 - 500,
                         (flags & 16) != 0 ? random.nextFloat() * 4 - 2 : random.nextFloat() * 90 - 45, flags);
                break;
            }
            case 3:
                velocity(0, 0, 0);
                break;
            case 4:
                metadataFlags(random.nextInt(4) << 2 & 0x0a);
                break;
            default:
            }
        }
        if (profile.equals("effects")) {
            int id = new int[] {1, 2, 8, 15, 9, 14}[random.nextInt(6)];
            switch (random.nextInt(40)) {
            case 0:
                effect(id, random.nextInt(8) == 0 ? 128 + random.nextInt(128) : random.nextInt(6),
                       random.nextInt(4) == 0 ? 10 : 400);
                break;
            case 1:
                clearEffect(id);
                break;
            case 2: {
                double[] modifiers = new double[random.nextInt(3)];
                for (int i = 0; i < modifiers.length; ++i)
                    modifiers[i] = random.nextInt(3) == 0 ? -0.15000000596046448 * (1 + random.nextInt(4))
                                                          : 0.20000000298023224 * (1 + random.nextInt(5));
                speed(random.nextInt(4) == 0 ? 0.2 : 0.10000000149011612, modifiers, random.nextBoolean());
                break;
            }
            default:
            }
        }
        if (profile.equals("flight")) {
            switch (random.nextInt(60)) {
            case 0:
                abilities(true, random.nextBoolean(), true, true, random.nextInt(3) == 0 ? 0.1f : 0.05f, 0.1f);
                break;
            case 1:
                abilities(false, false, false, false, 0.05f, 0.1f);
                break;
            case 2:
                abilities(false, random.nextBoolean(), true, false, 0.05f, 0.2f);
                break;
            default:
            }
        }
        if (profile.equals("hunger") && random.nextInt(25) == 0)
            health(20, random.nextInt(14));
        if (profile.equals("respawn")) {
            if (spawnDelay > 0) {
                if (--spawnDelay == 0)
                    teleport(8.5, 68, 8.5, 90, 0, 0);
            } else if (random.nextInt(90) == 0) {
                boolean change = random.nextBoolean();
                if (change) {
                    keys(0);
                    dimension = dimension == 0 ? -1 : 0;
                }
                respawn(dimension, 0);
                abilities(false, false, false, false, 0.05f, 0.1f);
                if (change)
                    for (int cx = -RADIUS; cx <= RADIUS; ++cx)
                        for (int cz = -RADIUS; cz <= RADIUS; ++cz)
                            column(cx, cz);
                // Proxies can take several ticks to place the player after a server switch.
                spawnDelay = random.nextInt(3) == 0 ? 1 : 1 + random.nextInt(8);
            }
        }
        if (profile.equals("chunks") && random.nextInt(12) == 0) {
            int cx = random.nextInt(3) - 1, cz = random.nextInt(3) - 1;
            if (random.nextInt(3) == 0)
                unload(cx, cz);
            else
                column(cx, cz);
        }
        if ((profile.equals("steps") || profile.equals("server")) && random.nextInt(10) == 0) {
            EntityPlayerSP p = client.player();
            int x = (int) Math.floor(p.posX) + random.nextInt(5) - 2, z = (int) Math.floor(p.posZ) + random.nextInt(5) - 2;
            if (Math.abs(x) < 30 && Math.abs(z) < 30)
                block(x, 63 + random.nextInt(4), z, random.nextInt(3) == 0 ? 0 : 16);
        }
    }

    public static void main(String[] args) throws Exception {
        Client.boot();
        File dir = new File(args[0]);
        dir.mkdirs();
        int seeds = Integer.parseInt(args[1]), ticks = Integer.parseInt(args[2]);
        for (int i = 3; i < args.length; ++i)
            for (int seed = 0; seed < seeds; ++seed) {
                PrintWriter out = new PrintWriter(new File(dir, args[i] + "-" + seed + ".trace"), "UTF-8");
                new Trace(out, args[i], seed).run(ticks);
                out.close();
            }
        System.exit(0);
    }
}
