package com.oculus;
import android.util.Log;
import java.io.*;
import java.net.*;
import java.nio.*;
import java.nio.charset.StandardCharsets;

// One small, bounded request at a time. A reply is produced by the XR update loop.
final class PracticeServer extends Thread {
    private static native String request(int command, int[] notes);
    private volatile boolean done;
    private volatile ServerSocket listener;
    private volatile Socket active;
    PracticeServer(){ super("PracticeServer"); }
    void shutdown(){
        done=true;
        try { if(listener!=null)listener.close(); } catch(IOException ignored){}
        try { if(active!=null)active.close(); } catch(IOException ignored){}
    }
    @Override public void run(){
        try(ServerSocket server=new ServerSocket()){
            listener=server;
            server.setReuseAddress(true);
            server.bind(new InetSocketAddress(39422),3);
            Log.i("PianoImport","Ready");
            while(!done){
                try(Socket s=server.accept()){
                    active=s;
                    if(done || !s.getInetAddress().isSiteLocalAddress())continue;
                    s.setSoTimeout(3500);
                    DataInputStream in=new DataInputStream(new BufferedInputStream(s.getInputStream()));
                    if(Long.reverseBytes(in.readLong())!=PairId.A || Long.reverseBytes(in.readLong())!=PairId.B)continue;
                    int op=in.readUnsignedByte(),n=in.readInt();
                    if(op<1 || op>6 || (op==1 ? n<=0 || n>12000 : n!=0))continue;
                    int[] notes=new int[n*4];
                    int prev=0;
                    for(int i=0;i<n;i++){
                        int start=in.readInt(),end=in.readInt(),key=in.readUnsignedByte(),part=in.readUnsignedByte();
                        if(start<prev || end<=start || end>7200000 || key<28 || key>100)throw new IOException("Invalid event");
                        prev=start;
                        notes[i*4]=start; notes[i*4+1]=end; notes[i*4+2]=key; notes[i*4+3]=part;
                    }
                    if(done)break;
                    String result=request(op,notes);
                    s.getOutputStream().write((result+"\n").getBytes(StandardCharsets.US_ASCII));
                    if(op!=5)Log.i("PianoImport",result);
                }catch(IOException e){if(!done)Log.w("PianoImport","Transfer interrupted");}
                finally {active=null;}
            }
        }catch(IOException e){if(!done)Log.e("PianoImport","Receiver unavailable",e);}
    }
}
