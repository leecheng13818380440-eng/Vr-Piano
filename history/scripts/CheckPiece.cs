using System;
using System.Linq;
class CheckPiece {
 static void Main(string[] a){
 var p=Practice.Load(a[0]);
 Console.WriteLine("notes={0} skipped={1} range={2}-{3} durationMs={4}",p.notes.Count,p.skipped,p.notes.Min(h=>h.key),p.notes.Max(h=>h.key),p.notes.Max(h=>h.end));
 }
}
