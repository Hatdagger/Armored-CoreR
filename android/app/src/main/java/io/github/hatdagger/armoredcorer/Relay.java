package io.github.hatdagger.armoredcorer;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;

/**
 * Requests to the Armored-CoreR relay (relay/worker.js: open online lobbies
 * and shared builds). The game's C side (src/platform/sdl3/net_relay.c) calls
 * request() from a thread of its own, so this may block.
 */
public final class Relay {
    private Relay() {}

    /** Returns "status\nbody"; status 0 when the relay couldn't be reached. */
    public static String request(String method, String url, String key, String body) {
        HttpURLConnection c = null;
        try {
            c = (HttpURLConnection) new URL(url).openConnection();
            c.setConnectTimeout(8000);
            c.setReadTimeout(8000);
            c.setRequestMethod(method);
            c.setRequestProperty("User-Agent", "Armored-CoreR");
            c.setRequestProperty("Content-Type", "text/plain");
            if (key != null && !key.isEmpty()) c.setRequestProperty("X-ACR-Key", key);
            if (body != null && !body.isEmpty()) {
                byte[] b = body.getBytes(StandardCharsets.UTF_8);
                c.setDoOutput(true);
                c.setFixedLengthStreamingMode(b.length);
                try (OutputStream o = c.getOutputStream()) { o.write(b); }
            }
            int status = c.getResponseCode();
            InputStream in = status >= 400 ? c.getErrorStream() : c.getInputStream();
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            if (in != null) {
                byte[] buf = new byte[4096];
                int n;
                while ((n = in.read(buf)) > 0 && out.size() < 262144) out.write(buf, 0, n);
                in.close();
            }
            return status + "\n" + out.toString("UTF-8");
        } catch (Exception e) {
            return "0\n";
        } finally {
            if (c != null) c.disconnect();
        }
    }
}
