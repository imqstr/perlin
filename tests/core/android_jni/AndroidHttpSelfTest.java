package io.perlin.client;

import com.sun.net.httpserver.HttpServer;
import java.net.InetSocketAddress;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;
import java.util.concurrent.CompletableFuture;
import java.util.concurrent.Executors;
import java.util.concurrent.ExecutorService;
import java.util.zip.GZIPOutputStream;
import java.io.ByteArrayOutputStream;
import java.io.OutputStream;

public final class AndroidHttpSelfTest {
    public ClassLoader getClassLoader() { return getClass().getClassLoader(); }
    private native long[] download(String url, String path, boolean cancel);
    private static void check(boolean ok, String msg) {
        if (!ok) throw new AssertionError(msg);
    }
    public static void main(String[] args) throws Exception {
        System.load(args[0]);
        AndroidHttpSelfTest client = new AndroidHttpSelfTest();
        byte[] body = new byte[200003];
        new java.util.Random(123).nextBytes(body);
        ByteArrayOutputStream compressed = new ByteArrayOutputStream();
        try (GZIPOutputStream gzip = new GZIPOutputStream(compressed)) { gzip.write(body); }
        byte[] zipped = compressed.toByteArray();
        HttpServer server = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
        ExecutorService threads = Executors.newCachedThreadPool();
        server.setExecutor(threads);
        server.createContext("/file", exchange -> {
            exchange.sendResponseHeaders(200, body.length);
            try (OutputStream out = exchange.getResponseBody()) { out.write(body); }
        });
        server.createContext("/redirect", exchange -> {
            exchange.getResponseHeaders().set("Location", "/file");
            exchange.sendResponseHeaders(302, -1);
            exchange.close();
        });
        server.createContext("/gzip", exchange -> {
            exchange.getResponseHeaders().set("Content-Encoding", "gzip");
            exchange.sendResponseHeaders(200, zipped.length);
            try (OutputStream out = exchange.getResponseBody()) { out.write(zipped); }
        });
        server.createContext("/unknown", exchange -> {
            exchange.sendResponseHeaders(200, 0);
            try (OutputStream out = exchange.getResponseBody()) { out.write(body); }
        });
        server.start();
        String base = "http://127.0.0.1:" + server.getAddress().getPort();
        Path dir = Files.createTempDirectory("perlin-jni-test");
        try {
            // First use is concurrent: exercise class lookup/registration and thread-local scopes.
            CompletableFuture<Void> one = CompletableFuture.runAsync(() -> {
                Path file = dir.resolve("first");
                check(Arrays.equals(client.download(base+"/file", file.toString(), false), new long[]{1,body.length,body.length,0}), "file");
                try { check(Arrays.equals(Files.readAllBytes(file), body), "first contents"); } catch (Exception e) { throw new RuntimeException(e); }
            }, threads);
            CompletableFuture<Void> two = CompletableFuture.runAsync(() -> {
                Path file = dir.resolve("second");
                check(Arrays.equals(client.download(base+"/redirect", file.toString(), false), new long[]{1,body.length,body.length,0}), "redirect");
                try { check(Arrays.equals(Files.readAllBytes(file), body), "second contents"); } catch (Exception e) { throw new RuntimeException(e); }
            }, threads);
            CompletableFuture.allOf(one,two).get();
            for (String endpoint : new String[]{"gzip", "unknown"}) {
                Path file = dir.resolve(endpoint);
                check(Arrays.equals(client.download(base+"/"+endpoint, file.toString(), false), new long[]{1,body.length,0,0}), endpoint);
                check(Arrays.equals(Files.readAllBytes(file),body), endpoint+" contents");
            }
            Path cancelled = dir.resolve("cancelled");
            check(Arrays.equals(client.download(base+"/file", cancelled.toString(), true), new long[]{0,0,0,1}), "cancel");
            check(!Files.exists(cancelled), "cancel created a file");
            // A Java caller with no native scope cannot start a download.
            check("cancelled".equals(PerlinHttp.download(base+"/file", cancelled.toString(), 5000)), "unscoped download");
            check(!Files.exists(cancelled), "unscoped call created a file");
            System.out.println("JNI download: concurrent first use, direct, redirected, compressed, unknown-length, cancelled and unscoped calls passed");
        } finally {
            server.stop(0);
            threads.shutdownNow();
            try (java.util.stream.Stream<Path> entries = Files.list(dir)) {
                for (Path file : entries.toArray(Path[]::new)) Files.delete(file);
            }
            Files.delete(dir);
        }
    }
}
