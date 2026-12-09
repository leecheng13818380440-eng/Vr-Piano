package com.oculus;

import android.content.Context;
import android.media.midi.*;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import java.io.Closeable;
import java.io.IOException;

final class MidiInput extends MidiManager.DeviceCallback {
    private static native void event(int note, boolean down);
    private final Handler main = new Handler(Looper.getMainLooper());
    private final MidiManager manager;
    private int generation, selected = -1;
    private boolean running;
    private MidiDevice device;
    private MidiOutputPort port;
    private Receiver receiver;

    private static final class Receiver extends MidiReceiver {
        private final MidiParser parser = new MidiParser(MidiInput::event);
        private boolean active = true;
        @Override public synchronized void onSend(byte[] data, int off, int len, long time) {
            if (active) parser.feed(data, off, len);
        }
        @Override public synchronized void onFlush() { if (active) parser.reset(); }
        synchronized void stop() { active = false; }
    }

    MidiInput(Context context) { manager = (MidiManager)context.getSystemService(Context.MIDI_SERVICE); }
    void start() {
        if (running || manager == null) return;
        running = true;
        manager.registerDeviceCallback(this, main);
        scan();
    }
    void stop() {
        if (!running) return;
        running = false;
        manager.unregisterDeviceCallback(this);
        main.removeCallbacksAndMessages(null);
        disconnect();
    }
    private static void close(Closeable c) {
        try { if (c != null) c.close(); }
        catch (IOException e) { Log.w("piARnoMIDI", "close", e); }
    }
    private void disconnect() {
        ++generation;
        if (receiver != null) receiver.stop();
        close(port); close(device);
        receiver = null; port = null; device = null; selected = -1;
        event(-1, false);
    }
    @Override public void onDeviceAdded(MidiDeviceInfo info) { scan(); }
    @Override public void onDeviceRemoved(MidiDeviceInfo info) {
        if (info.getId() == selected) { disconnect(); scan(); }
    }
    private void scan() {
        if (!running || selected != -1) return;
        for (MidiDeviceInfo info : manager.getDevices()) {
            if (info.getType() != MidiDeviceInfo.TYPE_USB || info.getOutputPortCount() < 1) continue;
            selected = info.getId();
            final int ticket = ++generation;
            try {
                manager.openDevice(info, d -> {
                    if (!running || ticket != generation) { close(d); return; }
                    device = d;
                    if (d != null) port = d.openOutputPort(0);
                    if (port == null) { retry(); return; }
                    receiver = new Receiver();
                    event(-1, true);
                    port.connect(receiver);
                    Log.i("piARnoMIDI", "USB MIDI input connected");
                }, main);
            } catch (SecurityException | IllegalArgumentException e) {
                Log.w("piARnoMIDI", "open", e);
                retry();
            }
            return;
        }
    }
    private void retry() {
        disconnect();
        main.postDelayed(this::scan, 2000);
    }
}
