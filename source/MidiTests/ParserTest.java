package com.oculus;
public class ParserTest {
    public static void main(String[] args) {
        StringBuilder out = new StringBuilder();
        MidiParser p = new MidiParser((n,d) -> out.append(n).append(d ? "+" : "-"));
        byte[] a = {0,(byte)144,60};
        p.feed(a,1,2);
        byte[] b = {(byte)248,100,60,0,61,100,(byte)145,61,100,(byte)128,61,0,
            (byte)177,123,0,(byte)192,55,(byte)240,60,100,(byte)247,60,100,
            (byte)159,127,1,(byte)143,127,0};
        p.feed(b,0,b.length);
        if (!out.toString().equals("60+60-61+61-127+127-")) throw new AssertionError(out);
        p.reset();
        p.feed(new byte[]{60,100},0,2);
        if (!out.toString().endsWith("-2-")) throw new AssertionError(out);
        System.out.println("Parser tests passed");
    }
}
