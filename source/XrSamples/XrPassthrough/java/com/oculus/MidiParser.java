package com.oculus;

// MIDI 1.0 byte stream. Running status and partial messages survive packet boundaries.
final class MidiParser {
    interface Sink { void send(int note, boolean down); }
    private final Sink sink;
    private int status, first = -1;
    private final int[] channels = new int[128];
    MidiParser(Sink sink) { this.sink = sink; }
    void feed(byte[] data, int start, int count) {
        for (int i = start; i < start + count; ++i) {
            int b = data[i] & 255;
            if (b >= 248) {
                if (b == 255) reset();
                continue;
            }
            if (b >= 128) {
                status = b < 240 ? b : 0;
                first = -1;
                continue;
            }
            int kind = status >> 4;
            if (kind == 0 || kind == 12 || kind == 13) continue;
            if (first < 0) { first = b; continue; }
            int n = first, mask = 1 << (status & 15);
            first = -1;
            if (kind == 8 || kind == 9) {
                change(n, mask, kind == 9 && b > 0);
            } else if (kind == 11 && (n == 120 || n >= 123)) {
                for (int k = 0; k < 128; ++k) change(k, mask, false);
            }
        }
    }
    void reset() {
        java.util.Arrays.fill(channels, 0);
        status = 0; first = -1;
        sink.send(-2, false);
    }
    private void change(int n, int mask, boolean down) {
        int before = channels[n];
        channels[n] = down ? before | mask : before & ~mask;
        if ((before == 0) != (channels[n] == 0)) sink.send(n, channels[n] != 0);
    }
}
