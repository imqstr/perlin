import com.google.common.collect.Queues;
import com.mojang.authlib.GameProfile;
import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import io.netty.util.concurrent.Future;
import io.netty.util.concurrent.GenericFutureListener;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.util.ArrayList;
import java.util.List;
import java.util.UUID;
import net.minecraft.client.Minecraft;
import net.minecraft.client.audio.ISound;
import net.minecraft.client.audio.MusicTicker;
import net.minecraft.client.audio.SoundHandler;
import net.minecraft.client.entity.EntityPlayerSP;
import net.minecraft.client.gui.GuiIngame;
import net.minecraft.client.gui.GuiScreen;
import net.minecraft.client.multiplayer.WorldClient;
import net.minecraft.client.network.NetHandlerPlayClient;
import net.minecraft.client.particle.EffectRenderer;
import net.minecraft.client.renderer.EntityRenderer;
import net.minecraft.client.renderer.ItemRenderer;
import net.minecraft.client.renderer.RenderGlobal;
import net.minecraft.client.renderer.texture.TextureManager;
import net.minecraft.client.settings.GameSettings;
import net.minecraft.client.settings.KeyBinding;
import net.minecraft.entity.Entity;
import net.minecraft.init.Bootstrap;
import net.minecraft.network.EnumConnectionState;
import net.minecraft.network.EnumPacketDirection;
import net.minecraft.network.NetworkManager;
import net.minecraft.network.Packet;
import net.minecraft.network.PacketBuffer;
import net.minecraft.profiler.Profiler;
import net.minecraft.stats.StatFileWriter;
import net.minecraft.util.BlockPos;
import net.minecraft.util.EnumFacing;
import net.minecraft.util.EnumParticleTypes;
import net.minecraft.util.MouseHelper;
import net.minecraft.util.MovementInputFromOptions;
import net.minecraft.util.Session;
import net.minecraft.util.Timer;
import net.minecraft.world.World;
import sun.misc.Unsafe;

/**
 * Runs the unmodified 1.8.9 client logic (Minecraft.runTick and everything it calls) without a
 * window. Only rendering, sound and the socket are replaced. Every packet the client sends is
 * serialized with the client's own encoder and appended to {@link #sent}.
 */
final class Client {
    static Unsafe unsafe;
    static final List<byte[]> sent = new ArrayList<byte[]>();
    static Method runTick;

    static class Game extends Minecraft {
        Game() {
            super(null);
        }

        @Override
        public void loadWorld(WorldClient world, String message) {
            // Minecraft.loadWorld without the renderer, sound and save handling.
            set(this, "renderViewEntity", null);
            set(this, "myNetworkManager", null);
            theWorld = world;
            if (thePlayer == null) {
                thePlayer = playerController.func_178892_a(world, new StatFileWriter());
                playerController.flipPlayer(thePlayer);
            }
            thePlayer.preparePlayerToSpawn();
            world.spawnEntityInWorld(thePlayer);
            thePlayer.movementInput = new MovementInputFromOptions(gameSettings);
            playerController.setPlayerCapabilities(thePlayer);
            set(this, "renderViewEntity", thePlayer);
        }

        @Override
        public boolean isUnicode() {
            return false;
        }

        @Override
        public void loadWorld(WorldClient world) {
            loadWorld(world, "");
        }
    }

    static class Hud extends GuiIngame {
        Hud() {
            super(null);
        }

        @Override
        public void updateTick() {}
    }

    static class Camera extends EntityRenderer {
        Camera() {
            super(null, null);
        }

        @Override
        public void updateRenderer() {}

        @Override
        public void loadEntityShader(Entity entity) {}
    }

    static class HandModel extends ItemRenderer {
        HandModel() {
            super(null);
        }

        @Override
        public void resetEquippedProgress() {}

        @Override
        public void resetEquippedProgress2() {}
    }

    static class Terrain extends RenderGlobal {
        Terrain() {
            super(null);
        }

        @Override
        public void updateClouds() {}
    }

    static class Effects extends EffectRenderer {
        Effects() {
            super(null, null);
        }

        @Override
        public void updateEffects() {}

        @Override
        public void clearEffects(World world) {}

        @Override
        public void addBlockHitEffects(BlockPos pos, EnumFacing side) {}

        @Override
        public void addBlockDestroyEffects(BlockPos pos, net.minecraft.block.state.IBlockState state) {}

        @Override
        public void emitParticleAtEntity(Entity entity, EnumParticleTypes type) {}
    }

    static class Sounds extends SoundHandler {
        Sounds() {
            super(null, null);
        }

        @Override
        public void playSound(ISound sound) {}

        @Override
        public void playDelayedSound(ISound sound, int delay) {}

        @Override
        public void update() {}

        @Override
        public void stopSounds() {}

        @Override
        public void resumeSounds() {}
    }

    static class Music extends MusicTicker {
        Music() {
            super(null);
        }

        @Override
        public void update() {}
    }

    static class Textures extends TextureManager {
        Textures() {
            super(null);
        }

        @Override
        public void tick() {}
    }

    static class Pointer extends MouseHelper {
        @Override
        public void grabMouseCursor() {}

        @Override
        public void ungrabMouseCursor() {}
    }

    static class Wire extends NetworkManager {
        Wire() {
            super(EnumPacketDirection.CLIENTBOUND);
        }

        @Override
        public void sendPacket(Packet packet) {
            try {
                PacketBuffer out = new PacketBuffer(Unpooled.buffer());
                Integer id = EnumConnectionState.PLAY.getPacketId(EnumPacketDirection.SERVERBOUND, packet);
                out.writeVarIntToBuffer(id);
                packet.writePacketData(out);
                byte[] bytes = new byte[out.readableBytes()];
                out.readBytes(bytes);
                sent.add(bytes);
            } catch (Exception e) {
                throw new RuntimeException(e);
            }
        }

        @Override
        public void sendPacket(Packet packet, GenericFutureListener<? extends Future<? super Void>> first,
                               GenericFutureListener<? extends Future<? super Void>>... rest) {
            sendPacket(packet);
        }

        @Override
        public boolean isChannelOpen() {
            return true;
        }

        @Override
        public void processReceivedPackets() {}

        @Override
        public void checkDisconnected() {}
    }

    static Field field(Class<?> type, String name) {
        for (Class<?> c = type; c != null; c = c.getSuperclass()) {
            try {
                Field f = c.getDeclaredField(name);
                f.setAccessible(true);
                return f;
            } catch (NoSuchFieldException e) {
                // Look in the superclass.
            }
        }
        throw new IllegalArgumentException(name);
    }

    static void set(Object target, String name, Object value) {
        Field f = field(target.getClass(), name);
        unsafe.putObject(target, unsafe.objectFieldOffset(f), value);
    }

    static Object get(Object target, String name) {
        try {
            return field(target.getClass(), name).get(target);
        } catch (IllegalAccessException e) {
            throw new RuntimeException(e);
        }
    }

    @SuppressWarnings("unchecked")
    static <T> T blank(Class<T> type) {
        try {
            return (T) unsafe.allocateInstance(type);
        } catch (InstantiationException e) {
            throw new RuntimeException(e);
        }
    }

    static void boot() throws Exception {
        Field f = Unsafe.class.getDeclaredField("theUnsafe");
        f.setAccessible(true);
        unsafe = (Unsafe) f.get(null);
        Bootstrap.register();
        runTick = Minecraft.class.getDeclaredMethod("runTick");
        runTick.setAccessible(true);
    }

    final Game mc;
    final NetHandlerPlayClient net;

    Client() throws Exception {
        sent.clear();
        org.lwjgl.input.Keyboard.QUEUE.clear();
        org.lwjgl.input.Mouse.QUEUE.clear();
        KeyBinding.unPressAllKeys();
        mc = blank(Game.class);
        Field single = Minecraft.class.getDeclaredField("theMinecraft");
        single.setAccessible(true);
        single.set(null, mc);
        set(mc, "timer", new Timer(20.0F));
        set(mc, "mcProfiler", new Profiler());
        set(mc, "scheduledTasks", Queues.newArrayDeque());
        set(mc, "mcThread", Thread.currentThread());
        set(mc, "session", new Session("PerlinTest", new UUID(1, 2).toString(), "0", "legacy"));
        set(mc, "renderEngine", blank(Textures.class));
        set(mc, "mcSoundHandler", blank(Sounds.class));
        set(mc, "mcMusicTicker", blank(Music.class));
        mc.renderGlobal = blank(Terrain.class);
        mc.effectRenderer = blank(Effects.class);
        mc.ingameGUI = blank(Hud.class);
        Camera camera = blank(Camera.class);
        set(camera, "mc", mc);
        set(camera, "itemRenderer", blank(HandModel.class));
        mc.entityRenderer = camera;
        mc.mouseHelper = new Pointer();
        mc.gameSettings = new GameSettings();
        mc.gameSettings.renderDistanceChunks = 8;
        set(mc.gameSettings, "mc", mc);
        mc.displayWidth = 854;
        mc.displayHeight = 480;
        mc.inGameHasFocus = true;
        net = new NetHandlerPlayClient(mc, null, new Wire(), new GameProfile(new UUID(1, 2), "PerlinTest"));
    }

    EntityPlayerSP player() {
        return mc.thePlayer;
    }

    void receive(byte[] raw) throws Exception {
        PacketBuffer in = new PacketBuffer((ByteBuf) Unpooled.wrappedBuffer(raw));
        Packet packet =
            EnumConnectionState.PLAY.getPacket(EnumPacketDirection.CLIENTBOUND, in.readVarIntFromBuffer());
        packet.readPacketData(in);
        if (in.readableBytes() != 0)
            throw new IllegalStateException("trailing bytes in " + packet.getClass());
        packet.processPacket(net);
    }

    void look(int dx, int dy) {
        // EntityRenderer.updateCameraAndRender with the default 0.5 sensitivity.
        float f = mc.gameSettings.mouseSensitivity * 0.6F + 0.2F;
        float f1 = f * f * f * 8.0F;
        player().setAngles((float) dx * f1, (float) dy * f1);
    }

    void tick() throws Exception {
        org.lwjgl.Sys.millis += 50;
        runTick.invoke(mc);
    }
}
