package com.oculus;

import android.os.SystemClock;
import android.util.Log;
import java.net.*;
import java.nio.*;

import java.io.IOException;

// Private LAN, unicast only. A per-build pair ID prevents accidental cross-talk.
final class WifiKeys extends Thread {
    private static final String TAG = "PianoWiFi";
    private static native void state(long low, long high, boolean online);
    private volatile boolean quit;
    private volatile DatagramSocket socket;
    private long session, seq, lastSeen, low, high;
    private int downs, ups;
    private boolean linked;
    WifiKeys() { super(TAG); }
    void shutdown() {
        quit = true;
        DatagramSocket s = socket;
        if (s != null) s.close();
        try { join(350); } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
    }
    private void drop() {
        if (linked) {
            state(0,0,false);
            Log.i(TAG,"Offline down=" + downs + " up=" + ups);
        }
        linked = false; low = high = 0;
    }
    @Override public void run() {
        byte[] data = new byte[64];
        ByteBuffer buf = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
        DatagramPacket p = new DatagramPacket(data, data.length);
        try (DatagramSocket sock = new DatagramSocket(39421)) {
            socket = sock;
            sock.setSoTimeout(150);
            Log.i(TAG,"Receiver ready");
            while (!quit) {
                p.setLength(data.length);
                boolean received = true;
                try { sock.receive(p); } catch (SocketTimeoutException e) { received = false; }
                long now = SystemClock.elapsedRealtime();
                if (now - lastSeen > 900) { drop(); session = seq = 0; }
                if (!received || quit || p.getLength()!=49 || !p.getAddress().isSiteLocalAddress()) continue;
                if (buf.getLong(0)!=PairId.A || buf.getLong(8)!=PairId.B) continue;
                long id = buf.getLong(16), n = buf.getLong(24);
                if (id == 0 || n <= 0 || (session != 0 && id != session) || n <= seq) continue;
                if (session != id) { downs = ups = 0; }
                session = id; seq = n; lastSeen = now;
                if (data[48] == 0) drop();
                else {
                    long a = buf.getLong(32), b = buf.getLong(40);
                    if (!linked) Log.i(TAG, "WiFi MIDI online");
                    if (!linked || low != a || high != b) {
                        downs += Long.bitCount(a & ~low) + Long.bitCount(b & ~high);
                        ups += Long.bitCount(low & ~a) + Long.bitCount(high & ~b);
                        low = a; high = b;
                        state(a,b,true);
                        linked = true;
                    }
                }
                buf.putInt(32,downs); buf.putInt(36,ups);
                p.setLength(40);
                try { sock.send(p); } catch (IOException ignored) {}
            }
        } catch (IOException e) { if (!quit) Log.e(TAG,"Receive failed",e); }
        finally { drop(); }
    }
}
